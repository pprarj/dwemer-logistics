// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra

// SKSE Menu Framework panel, Settings and hotkey handling.
// Only render callbacks use ImGui; input consumes an atomic context snapshot.

#include "UIModule.h"
#include "WorkshopUI.h"

#include "AppConfig.h"
#include "AutomatonModule.h"
#include "CraftingModule.h"
#include "Log.h"
#include "LogisticsModule.h"

#include "EngineBound/AlchemyKnowledgeBuilder.h"
#include "EngineBound/ContainerTargeting.h"
#include "EngineBound/ContainerPresets.h"
#include "Engine/ContainerPreset.h"
#include "EngineBound/CraftExecutor.h"
#include "EngineBound/DepositAction.h"
#include "EngineBound/CraftingMenuSwap.h"
#include "EngineBound/HotkeyContext.h"
#include "EngineBound/ItemRefFactory.h"
#include "EngineBound/RecipeCatalog.h"
#include "EngineBound/StationDetector.h"

#include "Engine/AlchemyKnowledge.h"
#include "Engine/Craftability.h"
#include "Engine/ContainerName.h"
#include "Engine/NameFilter.h"

#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/E/EffectSetting.h"
#include "RE/I/IngredientItem.h"
#include "RE/I/InputEvent.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "SKSEMenuFramework.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <mutex>
#include <cctype>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace DwemerLogistics::Core::UIModule
{
	namespace
	{
		SKSEMenuFramework::Model::WindowInterface* g_window = nullptr;
		SKSEMenuFramework::Model::InputEvent* g_hotkeyListener = nullptr;

		// The panel no longer lets the player manually pick Crafting vs
		// Alchemy (player feedback): it shows whichever
		// one matches the station the player is actually occupying right
		// now, or neither. Settings is the only tab still manually
		// reachable, since it has no station of its own.
		// kContainerConfig is the third
		// exception: aiming at a container and pressing hotkey_configure_container
		// switches into it regardless of what station (if any) the player is
		// standing at, same as Settings.
		// kAutomaton : opened by activating a
		// summoned Dwemer Logistic automaton (EngineBound::
		// AutomatonActivation), never by a hotkey - same "reachable
		// regardless of station" exception as Settings/kContainerConfig.
		enum class PanelMode
		{
			kStationView,
			kSettings,
			kContainerConfig,
			kAutomaton
		};
		PanelMode g_mode = PanelMode::kStationView;

		EngineBound::AutomatonTier g_automatonTier = EngineBound::AutomatonTier::kTier1;
		std::string g_automatonActionMessage;
		SKSEMenuFramework::Model::Event* g_automatonActivationListener = nullptr;

		enum class StationView
		{
			kNone,
			kCrafting,
			kAlchemy
		};

		struct StationSnapshot
		{
			StationView kind = StationView::kNone;
			RE::BGSKeyword* craftingKeyword = nullptr;  // valid only when kind == kCrafting
		};

		// Closing vanilla Crafting Menu can end furniture occupancy at an Alchemy Lab.
		// Capture the occupied station and player position before closing the menu.
		// Trust that snapshot only while the player stays within station_radius.
		StationSnapshot g_cachedStation;
		RE::NiPoint3 g_cachedStationPosition;

		// Which hotkey field (if any) is waiting for the player's next
		// keypress to rebind it (player feedback: raw
		// DirectInput scan codes in hex were not decipherable without
		// external documentation, even with the "Key: X" label added). While
		// capturing, OnInput intercepts the next key-down event instead of
		// treating it as a normal hotkey press.
		enum class HotkeyCaptureTarget
		{
			kNone,
			kOpenPanel,
			kConfigureContainer,
			kDeposit
		};
		std::atomic<HotkeyCaptureTarget> g_capturingHotkey{ HotkeyCaptureTarget::kNone };
		enum class SettingsSurface { kNone, kPanel, kFramework };
		std::atomic<SettingsSurface> g_captureSurface{ SettingsSurface::kNone };
		SettingsSurface g_renderingSettings = SettingsSurface::kNone;
		bool g_panelFocusedThisFrame = false;
		SettingsSurface g_settingsFocusedThisFrame = SettingsSurface::kNone;
		// Only render callbacks touch ImGui. Input reads one published snapshot.
		constexpr unsigned kPanelFocused = 1;
		constexpr unsigned kPanelSettingsFocused = 2;
		constexpr unsigned kFrameworkSettingsFocused = 4;
		constexpr unsigned kTextInput = 8;
		std::atomic<std::uint64_t> g_inputSnapshot{ 0 };

		std::int64_t InputClockMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		void CancelHotkeyCapture()
		{
			g_capturingHotkey = HotkeyCaptureTarget::kNone;
			g_captureSurface = SettingsSurface::kNone;
		}

		Engine::HotkeyContext ReadInputContext()
		{
			Engine::HotkeyContext context;
			const auto snapshot = g_inputSnapshot.load();
			const auto stamp = static_cast<std::int64_t>(snapshot >> 8);
			const auto age = InputClockMs() - stamp;
			context.available = g_window && stamp != 0 && age >= 0 && age <= 250;
			context.panelOpen = g_window && g_window->IsOpen.load();
			context.panelFocused = context.panelOpen && (snapshot & kPanelFocused) != 0;
			auto* main = SKSEMenuFramework::GetMainWindow();
			context.frameworkMainOpen = main && main->IsOpen.load();
			context.frameworkBlocking = SKSEMenuFramework::IsAnyBlockingWindowOpened();
			context.imguiText = (snapshot & kTextInput) != 0;
			const auto surface = g_captureSurface.load();
			context.settingsFocused =
				(surface == SettingsSurface::kPanel && context.panelOpen && !context.frameworkMainOpen &&
					(snapshot & kPanelSettingsFocused) != 0) ||
				(surface == SettingsSurface::kFramework && context.frameworkMainOpen &&
					(snapshot & kFrameworkSettingsFocused) != 0);
			EngineBound::ReadHotkeyContext(context);
			return context;
		}

		bool AllowHotkey(Engine::HotkeyAction a_action, const Engine::HotkeyContext& a_context)
		{
			const auto reason = Engine::DecideHotkey(a_action, a_context);
			if (reason != Engine::HotkeyReason::kAllowed && spdlog::should_log(spdlog::level::debug)) {
				static std::int64_t lastLog = 0;
				const auto now = InputClockMs();
				if (now - lastLog >= 250) {
					lastLog = now;
					spdlog::debug("UIModule: hotkey action {} refused: {}", static_cast<int>(a_action),
						Engine::HotkeyReasonName(reason));
				}
			}
			return reason == Engine::HotkeyReason::kAllowed;
		}

		// Keep the latest operation result available in the panel as well as the log.
		std::string g_lastDepositResult;

		// + : state for the container config
		// form. g_configuringContainerFormID is 0 whenever the form is not
		// open - g_editingConfig is a working COPY loaded from the registry
		// the moment the form opens (RenderWindow), edited freely by the
		// player, and only written back via ContainerRegistry::SetConfig
		// when "Apply" is pressed. This mirrors the Settings tab's
		// "unsaved changes" model rather than writing on every keystroke,
		// so a router-fallback cycle rejection never has to
		// undo partial edits mid-frame.
		std::uint32_t g_configuringContainerFormID = 0;
		Engine::ContainerConfig g_editingConfig;
		std::string g_configFormMessage;
		std::string g_defaultContainerName;
		std::vector<char> g_containerNameBuffer;

		enum class NewRuleKind
		{
			kKeyword,
			kFormType,
			kItem,
			kFormList,
			kAll,
			kAny
		};
		enum class NewRuleTarget
		{
			kWhitelist,
			kBlacklist
		};
		NewRuleKind g_newRuleKind = NewRuleKind::kKeyword;
		NewRuleTarget g_newRuleTarget = NewRuleTarget::kWhitelist;
		char g_newRuleKeywordBuffer[64] = {};
		char g_itemSearchBuffer[64] = {};
		char g_listEditorBuffer[256] = {}, g_listPluginBuffer[256] = {}, g_listIDBuffer[16] = {};
		std::vector<std::size_t> g_ruleGroupPath;
		std::mutex g_depositResultMutex;
		struct DepositResult { std::string message; bool automaton; };
		std::optional<DepositResult> g_depositResult;
		std::atomic<bool> g_depositBusy{false};
		std::atomic<std::uint64_t> g_depositEpoch{0};

		// name filter of the crafting recipe list and of the alchemy
		// ingredient list. Cleared whenever the panel is closed
		// (ClearSearchFields, called from OnFrameTick and on open).
		std::uint32_t g_selectedRecipeFormID = 0;
		char g_recipeSearchBuffer[64] = {};
		char g_ingredientSearchBuffer[64] = {};

		void ClearSearchFields()
		{
			g_recipeSearchBuffer[0] = '\0';
			g_selectedRecipeFormID = 0;
			g_ingredientSearchBuffer[0] = '\0';
			g_itemSearchBuffer[0] = '\0';
		}

		// "seletor de form type" - a curated subset of
		// Readable names are kept in saved rules. InventoryTypeSignature maps them
		// to the native signatures returned by CommonLib FormTypeToString.
		constexpr const char* kFormTypeOptions[] = {
			"Armor", "Weapon", "Ammo", "Ingredient", "AlchemyItem",
			"Book", "Misc", "SoulGem", "KeyMaster", "Scroll", "Light", "Apparatus"
		};
		int g_newRuleFormTypeIndex = 0;

		StationSnapshot ResolveCurrentStation()
		{
			auto* benchKeyword = EngineBound::StationDetector::CurrentBenchKeyword(
				CraftingModule::GetRecipeCatalog(), CraftingModule::GetStationKeywords());
			if (benchKeyword) {
				return StationSnapshot{ StationView::kCrafting, benchKeyword };
			}
			if (EngineBound::StationDetector::IsAtAlchemyLab(LogisticsModule::GetAlchemyStationKeyword().Get())) {
				return StationSnapshot{ StationView::kAlchemy, nullptr };
			}
			return StationSnapshot{};
		}

		// Selection state for the alchemy ingredient picker, keyed by
		// resolved formID - persists across frames while the window is open.
		std::unordered_set<std::uint32_t> g_selectedIngredientFormIDs;

		// The default listing shows all available ingredients; the alternate mode
		// groups ingredients by a shared effect known to the player.
		std::uint32_t g_selectedAlchemyEffectFilter = 0;

		// Quantity field for the alchemy queue's "Add to queue" button
		// - unlike Module A's g_recipeQuantities above,
		// alchemy combinations are ad-hoc (no stable COBJ/sourceFormID to
		// key a map by), so a single shared field is enough; it is clamped
		// every frame against whatever is currently selected.
		std::uint32_t g_alchemyQuantity = 1;

		// The virtual inventory starts empty (nothing rebuilds it until
		// something asks) - auto-refresh once on the first visit to either
		// station tab so the list isn't empty by default, matching what a
		// player would expect without needing to know "Refresh" exists.
		// Shared between Crafting and Alchemy since both read the same
		// underlying Engine::VirtualInventory (- Smithing
		// stations are covered by Module C's virtual inventory too, same as
		// Alchemy,).
		bool g_virtualInventoryEverRefreshed = false;

		// Desired quantity per recipe (keyed by COBJ sourceFormID), keyboard-
		// editable next to each "Craft" button - CraftQueue itself already
		// processes N units one at a time over seconds_per_unit each (Engine
		// layer, tested since pure logic), this was just never exposed in the
		// panel (player feedback, see).
		std::unordered_map<std::uint32_t, std::uint32_t> g_recipeQuantities;

		// Reported CTD (Nexus, post-release, user "ftwranger", 1.6.640,
		// several extra alchemy mods installed): crash signature pointed
		// inside the widget-rendering library itself (STB_Widgets.dll),
		// several frames deep in this file's render path, not in any engine
		// call - i.e. it happened while THIS panel was drawing, not while
		// resolving game data. RenderAddRuleForm below already caps its own
		// item-search loop at 20 with the comment "KnownItems can be
		// large, this is a picker, not a browser" - RenderCraftingSection's
		// recipe list and RenderAlchemySection's ingredient list never got
		// the same treatment, and both iterate every recipe/known item with
		// no upper bound, rebuilding that many ImGui widgets (with
		// std::format-built labels) EVERY frame the panel is open. With
		// enough extra crafting-overhaul/alchemy mods and registered
		// containers in range, that list count is unbounded - a real,
		// code-confirmed stability/perf risk, and the most concrete lead
		// the partial stack trace supports (not a confirmed root cause -
		// the reporter's full log/plugin list was never obtained, see
		//). Capped here as defensive hardening
		// regardless of whether it turns out to be the exact cause.
		constexpr std::size_t kMaxRenderedListRows = 200;

		// a_benchKeyword comes from the caller's StationSnapshot (RenderWindow)
		// rather than being re-derived here - see g_cachedStation for why a
		// second independent GetOccupiedFurniture read is not safe to rely
		// on right after a CraftingMenuSwap-triggered open.
		void RenderCraftingSection(RE::BGSKeyword* a_benchKeyword, bool a_refreshRequested)
		{
			auto& recipeCatalog = CraftingModule::GetRecipeCatalog();
			auto& craftExecutor = CraftingModule::GetCraftExecutor();
			auto& virtualInventory = LogisticsModule::GetVirtualInventory();

			if (!a_benchKeyword) {
				craftExecutor.Pause();
				ImGuiMCP::Text("Not at a crafting station.");
				return;
			}
			auto* benchKeyword = a_benchKeyword;
			craftExecutor.Resume();

			// retry relocating any
			// previously-registered container the co-save restore could not
			// resolve at load time, independent of the g_virtualInventoryEverRefreshed
			// gate below. That flag exists only to avoid paying for a FULL
			// virtual inventory rebuild every frame - it is a
			// single one-shot fired the first time EITHER this section or
			// RenderAlchemySection renders after a cold boot, which may not
			// be anywhere near the specific container still waiting to be
			// relocated by 's proximity scan. Left as the
			// only trigger, that one-shot could be permanently spent at a
			// station nowhere near the container, silently disabling the
			// "should just work by getting close to it" retry was
			// supposed to provide. TryRelocatePendingContainers is a no-op
			// engine-call-wise once nothing is pending, so calling it every
			// frame this section renders is safe.
			const auto depositRadius = AppConfig::Get().containerRouting.depositRadius;
			// Retry every frame; coalesce relocation, first visit and the header click.
			if (LogisticsModule::TryRelocatePendingContainers(depositRadius) ||
				!g_virtualInventoryEverRefreshed || a_refreshRequested) {
				LogisticsModule::RebuildVirtualInventory(depositRadius);
				g_virtualInventoryEverRefreshed = true;
			}

			std::optional<Engine::Recipe> selectedRecipe, firstRecipe;
			std::string selectedName, firstName;
			{
			WorkshopUI::Columns columns("crafting-columns"); columns.Next();
			WorkshopUI::Section("Recipes", "Choose an available recipe, then set its quantity.");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			ImGuiMCP::InputTextWithHint("##recipesearch", "Search recipes by name...", g_recipeSearchBuffer,
				sizeof(g_recipeSearchBuffer));
			const std::string_view recipeNeedle(g_recipeSearchBuffer);
			ImGuiMCP::Separator();

			// ("comportamento") +  : only
			// recipes the virtual inventory can actually back are shown -
			// listing every recipe regardless of stock invites a player to
			// click "Craft" and see nothing happen, which reads as a broken
			// mod rather than an empty stock.
			//
			// Regression report : a recipe with plenty of
			// material in registered containers still would not show unless
			// the player ALSO personally carried at least one unit - a
			// pattern the ingredient-math diagnostic below cannot explain,
			// since conditionsPassed==false skips it before maxCraftable is
			// ever computed. Dumps the raw CTDA chain of any HIDDEN recipe at
			// this station so a condition unrelated to the virtual inventory
			// (e.g. GetItemCount checked against the player specifically) is
			// visible instead of the recipe just silently not being listed.
			if (spdlog::default_logger()->should_log(spdlog::level::debug)) {
				recipeCatalog.LogConditionDetail(benchKeyword);
			}

			bool anyCraftable = false;
			std::size_t rowsRendered = 0;
			std::size_t rowsMatchingSearch = 0;
			bool rowsTruncated = false;
			{
			WorkshopUI::Region recipeList("recipe-list", WorkshopUI::ListHeight(12));
			for (const auto& recipe : recipeCatalog.RecipesForBench(benchKeyword)) {
				if (!recipe.conditionsPassed) {
					continue;  // Recipe.h: never offered when conditions fail
				}

				const auto maxCraftable = Engine::MaxCraftable(recipe, virtualInventory);

				// Diagnostic for cases like a modified/overhauled COBJ record
				// (e.g. CCOR,) requiring more than the
				// "obvious" raw material: without this, "up to 1" gives no
				// way to tell WHICH ingredient is the bottleneck without
				// SSEEdit. Logged for every evaluated recipe, not just the
				// ones actually shown, so a recipe hidden by maxCraftable==0
				// is just as diagnosable.
				if (spdlog::default_logger()->should_log(spdlog::level::debug)) {
					std::string ingredientDetail;
					for (const auto& ingredient : recipe.ingredients) {
						const auto have = virtualInventory.Available(ingredient.item);
						if (!ingredientDetail.empty()) {
							ingredientDetail += ", ";
						}
						ingredientDetail += std::format("{} (need {}, have {})",
							!ingredient.item.editorID.empty() ? ingredient.item.editorID
															   : std::format("formID {:#010x}", ingredient.item.formID),
							ingredient.count, have);
					}
					spdlog::debug(
						"CraftingQueue: recipe formID {:#010x} (from {}) -> {} x{} : max craftable {} [{}]",
						recipe.sourceFormID, !recipe.sourcePluginName.empty() ? recipe.sourcePluginName : "?",
						!recipe.resultItem.editorID.empty() ? recipe.resultItem.editorID
															 : std::format("formID {:#010x}", recipe.resultItem.formID),
						recipe.resultCount, maxCraftable, ingredientDetail);
				}

				if (maxCraftable == 0) {
					continue;
				}
				anyCraftable = true;

				// GetName (the real display name), not editorID - many
				// shipped mods strip EditorIDs from their released plugins,
				// which left every row blank in testing (player feedback,
				// see).
				auto* resultForm = RE::TESForm::LookupByID(recipe.resultItem.formID);
				const char* displayName = resultForm && resultForm->GetName()[0] != '\0'
					? resultForm->GetName()
					: recipe.resultItem.editorID.c_str();

				// search field. Filtered before the row cap so the cap
				// counts only rows that would actually be drawn.
				if (!Engine::NameMatchesFilter(displayName, recipeNeedle)) {
					continue;
				}
				++rowsMatchingSearch;

				// bounded so a heavily-modded load
				// order (many extra COBJ recipes at the same bench) cannot
				// rebuild an unbounded number of ImGui widgets every frame.
				if (rowsRendered >= kMaxRenderedListRows) {
					rowsTruncated = true;
					continue;
				}
				++rowsRendered;

				if (!firstRecipe) { firstRecipe = recipe; firstName = displayName; }
				const auto caption = std::format("{} x{} (up to {})", displayName, recipe.resultCount, maxCraftable);
				if (WorkshopUI::SelectRow(std::format("##recipe{}", recipe.sourceFormID).c_str(), caption.c_str(),
					g_selectedRecipeFormID == recipe.sourceFormID)) g_selectedRecipeFormID = recipe.sourceFormID;
				if (g_selectedRecipeFormID == recipe.sourceFormID) { selectedRecipe = recipe; selectedName = displayName; }

			}

			}
			if (!anyCraftable) {
				ImGuiMCP::Text("No recipe at this station has enough material in your inventory or nearby "
							 "registered containers.");
			} else if (rowsMatchingSearch == 0) {
				ImGuiMCP::Text("No craftable recipe matches \"%s\".", g_recipeSearchBuffer);
			} else if (rowsTruncated) {
				ImGuiMCP::TextWrapped(
					"Showing the first %zu craftable recipes only (too many to list safely) - reduce the "
					"deposit/virtual inventory radius in Settings or unregister a nearby container to narrow "
					"this down.",
					rowsRendered);
			}

			columns.Next();
			WorkshopUI::Section("Recipe details");
			if (!selectedRecipe && firstRecipe) {
				selectedRecipe = firstRecipe; selectedName = firstName;
				g_selectedRecipeFormID = selectedRecipe->sourceFormID;
			}
			if (selectedRecipe) {
				const auto& recipe = *selectedRecipe;
				ImGuiMCP::TextWrapped("%s", selectedName.c_str());
				ImGuiMCP::Text("Produces %u per unit", recipe.resultCount);
				{
					WorkshopUI::Region materials("recipe-materials", WorkshopUI::ListHeight(6));
					for (const auto& ingredient : recipe.ingredients) {
						auto* form = RE::TESForm::LookupByID(ingredient.item.formID);
						const char* name = form && form->GetName()[0] ? form->GetName() : ingredient.item.editorID.c_str();
						ImGuiMCP::TextWrapped("%s: need %u / available %u", name,
							ingredient.count, virtualInventory.Available(ingredient.item));
					}
				}
				const auto maxCraftable = Engine::MaxCraftable(recipe, virtualInventory);
				auto& quantity = g_recipeQuantities[recipe.sourceFormID];
				if (quantity == 0) quantity = 1;
				ImGuiMCP::Text("Quantity (up to %u)", maxCraftable);
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::InputScalar(std::format("##qty{}", recipe.sourceFormID).c_str(),
					ImGuiMCP::ImGuiDataType_U32, &quantity);
				const auto configuredMax = AppConfig::Get().safety.maxItemsPerOperation;
				const auto maxAllowed = configuredMax < maxCraftable ? configuredMax : maxCraftable;
				if (quantity < 1) quantity = 1;
				else if (quantity > maxAllowed) quantity = maxAllowed;
				if (WorkshopUI::PrimaryButton(std::format("Craft##{}", recipe.sourceFormID).c_str())) {
					craftExecutor.Enqueue(recipe, quantity, benchKeyword);
				}
			} else ImGuiMCP::TextWrapped("No recipe selected. Refresh materials or change the search.");
			}
			WorkshopUI::Section("Crafting queue");
			{
			WorkshopUI::Region queueList("craft-queue", WorkshopUI::ListHeight(6));
			if (craftExecutor.Queue().Orders().empty()) ImGuiMCP::TextWrapped("Your queue is empty.");
			std::optional<std::size_t> cancelOrder;
			for (const auto& order : craftExecutor.Queue().Orders()) {
				auto* orderForm = RE::TESForm::LookupByID(order.recipe.resultItem.formID);
				const char* orderDisplayName = orderForm && orderForm->GetName()[0] != '\0'
					? orderForm->GetName()
					: order.recipe.resultItem.editorID.c_str();

				if (ImGuiMCP::Button(std::format("Cancel##{}", order.id).c_str())) {
					cancelOrder = order.id;
				}
				ImGuiMCP::SameLine();
				ImGuiMCP::AlignTextToFramePadding();
				ImGuiMCP::TextWrapped("%s %u/%u", orderDisplayName, order.quantityCompleted, order.quantityRequested);
			}
			// Cancel erases the order; defer it until no iterator/reference is in use.
			if (cancelOrder) craftExecutor.Cancel(*cancelOrder);

			}
			// "sem producao offline" - only ticks while
			// the panel (and therefore the station) is actually being used,
			// using the same real frame time the framework already tracks.
			craftExecutor.Tick(static_cast<double>(ImGuiMCP::GetIO()->DeltaTime), virtualInventory);
		}

		// Renders one checkbox row for an already-resolved a_ingredient and
		// appends it to a_outSelected if checked. Shared by both listing
		// modes below so the checkbox/label format
		// stays identical regardless of which mode picked the item.
		const char* IngredientDisplayName(const Engine::ItemRef& a_item, RE::IngredientItem* a_ingredient)
		{
			return a_ingredient->GetName()[0] != '\0' ? a_ingredient->GetName() : a_item.editorID.c_str();
		}

		// Returns true if the row was drawn, false if the search field hid it
		//.
		bool RenderIngredientCheckbox(const Engine::VirtualInventory& a_virtualInventory, const Engine::ItemRef& a_item,
			RE::IngredientItem* a_ingredient, std::vector<RE::TESForm*>& a_outSelected, std::string_view a_needle)
		{
			bool selected = g_selectedIngredientFormIDs.contains(a_item.formID);
			if (!Engine::NameMatchesFilter(IngredientDisplayName(a_item, a_ingredient), a_needle)) {
				// hidden by the search field, but a selection made
				// before typing the filter must still count toward the craft.
				if (selected) {
					a_outSelected.push_back(a_ingredient);
				}
				return false;
			}
			const char* displayName = IngredientDisplayName(a_item, a_ingredient);

			const auto count = a_virtualInventory.Available(a_item);
			if (WorkshopUI::Checkbox(std::format("##ingredient{}", a_item.formID).c_str(),
				std::format("{} ({})", displayName, count).c_str(), &selected)) {
				if (selected) {
					g_selectedIngredientFormIDs.insert(a_item.formID);
				} else {
					g_selectedIngredientFormIDs.erase(a_item.formID);
				}
			}
			if (selected) {
				a_outSelected.push_back(a_ingredient);
			}
			return true;
		}

		// (reversal of): alchemy now has a FIFO
		// queue (same pattern as RenderCraftingSection) and two listing
		// modes, replicating the vanilla Alchemy Lab - free selection
		// (every available ingredient, the behavior that already existed)
		// and "known recipes" (ingredients grouped by an effect 2+ of them
		// currently share, Engine::GroupIngredientsByEffect).
		void RenderAlchemySection(bool a_refreshRequested)
		{
			auto& virtualInventory = LogisticsModule::GetVirtualInventory();
			auto& alchemyExecutor = LogisticsModule::GetAlchemyCraftExecutor();

			// - see the matching comment in
			// RenderCraftingSection for the full explanation: this retry is
			// independent of g_virtualInventoryEverRefreshed on purpose, since
			// that flag is shared with RenderCraftingSection and may already
			// have been spent at a station nowhere near the container this
			// player is now standing next to.
			const auto depositRadius = AppConfig::Get().containerRouting.depositRadius;
			// Retry every frame; coalesce relocation, first visit and the header click.
			if (LogisticsModule::TryRelocatePendingContainers(depositRadius) ||
				!g_virtualInventoryEverRefreshed || a_refreshRequested) {
				LogisticsModule::RebuildVirtualInventory(depositRadius);
				g_virtualInventoryEverRefreshed = true;
			}

			ImGuiMCP::Text("(includes your inventory + any registered container within %.0f units)",
				depositRadius);
			ImGuiMCP::Separator();

			// Mode selector. Computed every frame - the
			// virtual inventory can change (Refresh button, hotkey_deposit,
			// consumption from a previous queue unit), so a stale group list
			// would show recipes that are no longer actually available.
			const auto knowledge = EngineBound::BuildAlchemyIngredientKnowledge(virtualInventory);
			const auto effectGroups = Engine::GroupIngredientsByEffect(knowledge, virtualInventory);

			std::vector<RE::TESForm*> selectedForms;
			{
			WorkshopUI::Columns columns("alchemy-columns"); columns.Next();
			WorkshopUI::Section("Ingredients", "Choose 2 to 4 ingredients. Known effects can narrow the list.");
			{
			WorkshopUI::Region effects("known-effects", WorkshopUI::ListHeight(5));
			ImGuiMCP::Text("Known recipes:");
			if (ImGuiMCP::RadioButton(
					"All ingredients (free selection)", g_selectedAlchemyEffectFilter == 0)) {
				g_selectedAlchemyEffectFilter = 0;
				g_selectedIngredientFormIDs.clear();
			}
			for (const auto& group : effectGroups) {
				auto* effectForm = RE::TESForm::LookupByID<RE::EffectSetting>(group.effectFormID);
				const char* effectName =
					effectForm && effectForm->GetName()[0] != '\0' ? effectForm->GetName() : "(unknown effect)";
				if (ImGuiMCP::RadioButton(
						std::format("{} ({} ingredient(s))##effect{}", effectName, group.ingredients.size(),
							group.effectFormID)
							.c_str(),
						g_selectedAlchemyEffectFilter == group.effectFormID)) {
					g_selectedAlchemyEffectFilter = group.effectFormID;
					g_selectedIngredientFormIDs.clear();
				}
			}
			ImGuiMCP::Separator();

			}
			// Ingredient picker, filtered by the mode chosen above.
			// both branches below are capped at
			// kMaxRenderedListRows - same reasoning as the analogous cap in
			// RenderCraftingSection (a heavily-modded install can make
			// KnownItems far larger than anything seen in testing here).
			ImGuiMCP::SetNextItemWidth(-1.0f);
			ImGuiMCP::InputTextWithHint("##ingredientsearch", "Search ingredients by name...",
				g_ingredientSearchBuffer, sizeof(g_ingredientSearchBuffer));
			const std::string_view ingredientNeedle(g_ingredientSearchBuffer);
			std::size_t ingredientsShown = 0;
			bool ingredientsTruncated = false;
			{
			WorkshopUI::Region ingredients("ingredient-list", WorkshopUI::ListHeight(12));
			if (g_selectedAlchemyEffectFilter == 0) {
				for (const auto& item : virtualInventory.KnownItems()) {
					if (item.formID == 0) {
						continue;
					}
					auto* form = RE::TESForm::LookupByID(item.formID);
					auto* ingredient = form ? form->As<RE::IngredientItem>() : nullptr;
					if (!ingredient) {
						continue;
					}
					if (ingredientsShown >= kMaxRenderedListRows) {
						ingredientsTruncated = true;
						break;
					}
					if (RenderIngredientCheckbox(virtualInventory, item, ingredient, selectedForms, ingredientNeedle)) {
						++ingredientsShown;
					}
				}
				if (ingredientsShown == 0 && !ingredientNeedle.empty()) {
					ImGuiMCP::Text("No ingredient matches \"%s\".", g_ingredientSearchBuffer);
				} else if (ingredientsShown == 0) {
					ImGuiMCP::Text("No ingredients found in your inventory or nearby registered containers.");
				} else if (ingredientsTruncated) {
					ImGuiMCP::TextWrapped(
						"Showing the first %zu ingredients only (too many to list safely) - use a \"known "
						"recipe\" filter above, or reduce the deposit radius/unregister a nearby container, to "
						"narrow this down.",
						ingredientsShown);
				}
			} else {
				const auto groupIt = std::find_if(effectGroups.begin(), effectGroups.end(),
					[](const Engine::AlchemyEffectGroup& a_group) {
						return a_group.effectFormID == g_selectedAlchemyEffectFilter;
					});
				if (groupIt == effectGroups.end()) {
					// The previously-selected effect is no longer backed by
					// 2+ available ingredients (consumed, moved out of
					// range, etc.) - fall back to free selection instead of
					// showing a confusing empty list under a stale label.
					g_selectedAlchemyEffectFilter = 0;
					ImGuiMCP::Text("That recipe is no longer available - showing free selection.");
				} else {
					for (const auto& item : groupIt->ingredients) {
						auto* form = RE::TESForm::LookupByID(item.formID);
						auto* ingredient = form ? form->As<RE::IngredientItem>() : nullptr;
						if (!ingredient) {
							continue;
						}
						if (ingredientsShown >= kMaxRenderedListRows) {
							ingredientsTruncated = true;
							break;
						}
						if (RenderIngredientCheckbox(virtualInventory, item, ingredient, selectedForms, ingredientNeedle)) {
							++ingredientsShown;
						}
					}
					if (ingredientsTruncated) {
						ImGuiMCP::TextWrapped(
							"Showing the first %zu ingredients only (too many to list safely).", ingredientsShown);
					}
				}
			}

			ImGuiMCP::Separator();
			}
			columns.Next();
			WorkshopUI::Section("Mixture", "Selection stays visible while searching.");
			for (auto* form : selectedForms) ImGuiMCP::TextWrapped("%s", form->GetName());
			const bool canEnqueue = selectedForms.size() >= 2 && selectedForms.size() <= 4;
			ImGuiMCP::Text("%zu / 4 ingredient(s) selected.", selectedForms.size());
			if (!canEnqueue) ImGuiMCP::TextWrapped("Select 2 to 4 ingredients to add a mixture.");

			if (canEnqueue) {
				// Quantity clamp reuses Engine::MaxCraftable the same way
				// RenderCraftingSection does - alchemy
				// has no COBJ/fixed Recipe to look this up from, so a
				// throwaway Recipe is built from the selected forms x1 each
				// purely for this calculation (never enqueued as-is).
				Engine::Recipe adHocRecipe;
				for (auto* form : selectedForms) {
					adHocRecipe.ingredients.push_back({ EngineBound::ToItemRef(form), 1 });
				}
				const auto maxCraftable = Engine::MaxCraftable(adHocRecipe, virtualInventory);

				ImGuiMCP::Text("Quantity");
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::InputScalar("##alchemyQty", ImGuiMCP::ImGuiDataType_U32, &g_alchemyQuantity);
				// Not std::min: <windows.h> (pulled in by SKSEMenuFramework.h
				// without NOMINMAX) redefines min/max as macros in this
				// translation unit (see RenderCraftingSection's identical
				// comment).
				const auto configuredMax = AppConfig::Get().safety.maxItemsPerOperation;
				const auto maxAllowed = configuredMax < maxCraftable ? configuredMax : maxCraftable;
				if (g_alchemyQuantity < 1) {
					g_alchemyQuantity = 1;
				} else if (maxAllowed > 0 && g_alchemyQuantity > maxAllowed) {
					g_alchemyQuantity = maxAllowed;
				}
				ImGuiMCP::Text("Available: up to %u", maxCraftable);

				if (maxCraftable > 0 && WorkshopUI::PrimaryButton("Add to queue")) {
					if (alchemyExecutor.EnqueueCraft(selectedForms, g_alchemyQuantity)) {
						g_selectedIngredientFormIDs.clear();
					}
				}
			}

			}
			WorkshopUI::Section("Alchemy queue");
			{
			WorkshopUI::Region queueList("alchemy-queue", WorkshopUI::ListHeight(6));
			if (alchemyExecutor.Queue().Orders().empty()) ImGuiMCP::TextWrapped("Your queue is empty.");
			std::optional<std::size_t> cancelOrder;
			for (const auto& order : alchemyExecutor.Queue().Orders()) {
				if (ImGuiMCP::Button(std::format("Cancel##alchemy{}", order.id).c_str())) {
					cancelOrder = order.id;
				}
				ImGuiMCP::SameLine();
				ImGuiMCP::AlignTextToFramePadding();
				ImGuiMCP::TextWrapped("%s %u/%u", order.recipe.resultItem.editorID.c_str(), order.quantityCompleted,
					order.quantityRequested);
			}
			// Cancel erases the order; defer it until no iterator/reference is in use.
			if (cancelOrder) alchemyExecutor.Cancel(*cancelOrder);

			}
			// ("sem producao offline"), same rule Module A
			// follows: only ticks while this tab is actually being viewed.
			alchemyExecutor.Tick(static_cast<double>(ImGuiMCP::GetIO()->DeltaTime), virtualInventory);
			if (alchemyExecutor.ConsumeRebuildRequest()) {
				LogisticsModule::RebuildVirtualInventory(depositRadius);  //
			}
		}

		// human-readable label for one
		// MatchRule, for the whitelist/blacklist listing below. Never shows
		// raw FormIDs to the player when a real name is resolvable - same
		// GetName-over-editorID preference RenderCraftingSection already
		// uses (many shipped mods strip EditorIDs from released plugins).
		std::string DescribeRule(const Engine::MatchRule& a_rule)
		{
			switch (a_rule.kind) {
			case Engine::MatchRule::Kind::FormIdentity: {
				auto* form = a_rule.formIdentity.formID != 0 ? RE::TESForm::LookupByID(a_rule.formIdentity.formID) : nullptr;
				const char* name = form ? form->GetName() : nullptr;
				if (name && name[0] != '\0') {
					return std::format("Item: {}", name);
				}
				return std::format(
					"Item: {}", a_rule.formIdentity.editorID.empty() ? "(unresolved)" : a_rule.formIdentity.editorID);
			}
			case Engine::MatchRule::Kind::Keyword:
				return std::format("Keyword: {}", a_rule.keyword);
			case Engine::MatchRule::Kind::FormType:
				return std::format("Form type: {}", a_rule.formType);
			case Engine::MatchRule::Kind::FormList:
				return std::format("FormList: {} ({})", Engine::StableFormKey(a_rule.formIdentity), a_rule.formIdentity.editorID);
			case Engine::MatchRule::Kind::All: return "ALL (AND): every child must match";
			case Engine::MatchRule::Kind::Any: return "ANY (OR): at least one child must match";
			}
			return "(unknown rule)";
		}

		// a_idPrefix keeps ImGui IDs unique between the whitelist and
		// blacklist lists, which otherwise render identical "Remove##N"
		// labels for the same index N.
		void RenderRuleList(std::vector<Engine::MatchRule>& rules, const char* prefix, std::vector<std::size_t> path = {})
		{
			if (rules.empty()) ImGuiMCP::TextWrapped("(none)");
			std::optional<std::size_t> remove;
			for (std::size_t i = 0; i < rules.size(); ++i) {
				auto childPath = path; childPath.push_back(i);
				std::string id = prefix; for (const auto index : childPath) id += "/" + std::to_string(index);
				auto& rule = rules[i];
				const bool row = ImGuiMCP::BeginTable(("row" + id).c_str(), 2, ImGuiMCP::ImGuiTableFlags_NoSavedSettings);
				if (row) {
					ImGuiMCP::TableSetupColumn("Rule", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
					ImGuiMCP::TableSetupColumn("Action", ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, ImGuiMCP::CalcTextSize("Remove").x + 1.3f * WorkshopUI::Em());
					ImGuiMCP::TableNextColumn();
					ImGuiMCP::AlignTextToFramePadding();
					ImGuiMCP::TextWrapped("%s", DescribeRule(rule).c_str());
					ImGuiMCP::TableNextColumn();
					if (ImGuiMCP::Button(("Remove##remove" + id).c_str())) remove = i;
					ImGuiMCP::EndTable();
				}
				if (rule.kind == Engine::MatchRule::Kind::All || rule.kind == Engine::MatchRule::Kind::Any) {
					if (ImGuiMCP::RadioButton(("ALL##all" + id).c_str(), rule.kind == Engine::MatchRule::Kind::All)) rule.kind = Engine::MatchRule::Kind::All;
					WorkshopUI::ContinueLine(5.0f * WorkshopUI::Em());
					if (ImGuiMCP::RadioButton(("ANY##any" + id).c_str(), rule.kind == Engine::MatchRule::Kind::Any)) rule.kind = Engine::MatchRule::Kind::Any;
					if (ImGuiMCP::Button(("Add here##target" + id).c_str())) {
						g_newRuleTarget = prefix[0] == 'w' ? NewRuleTarget::kWhitelist : NewRuleTarget::kBlacklist;
						g_ruleGroupPath = childPath;
					}
					if (path.size() < 8) {
						ImGuiMCP::TextWrapped("Children (%zu)", rule.children.size());
						ImGuiMCP::Indent(0.6f * WorkshopUI::Em());
						RenderRuleList(rule.children, prefix, childPath);
						ImGuiMCP::Unindent(0.6f * WorkshopUI::Em());
					}
				}
				ImGuiMCP::Separator();
			}
			if (remove) { rules.erase(rules.begin() + static_cast<std::ptrdiff_t>(*remove)); g_ruleGroupPath.clear(); }
		}

		// "mira apontada para o container + hotkey abre o
		// formulario, com seletor de form type, seletor de keywords e busca
		// de forms concretos por nome (a busca e so ferramenta de selecao;
		// o que persiste e FormID + EditorID + plugin de origem, nunca a
		// string)." a_virtualInventory is the search pool for the "specific
		// item" picker : the full set of forms loaded
		// by TESDataHandler is unbounded and mostly irrelevant to a
		// container whitelist, so the picker searches the SAME known-items
		// set the Alchemy tab already lists (player inventory + registered
		// containers nearby) - a player realistically only whitelists items
		// they actually have.
		void RenderAddRuleForm(Engine::VirtualInventory& a_virtualInventory)
		{
			int scope = g_newRuleTarget == NewRuleTarget::kWhitelist ? 0 : 1;
			constexpr const char* scopes[] = { "Allowed", "Excluded" };
			ImGuiMCP::SetNextItemWidth(-1.0f);
			if (ImGuiMCP::Combo("##ruletarget", &scope, scopes, 2)) {
				g_newRuleTarget = scope == 0 ? NewRuleTarget::kWhitelist : NewRuleTarget::kBlacklist;
				g_ruleGroupPath.clear();
			}
			int kind = static_cast<int>(g_newRuleKind);
			constexpr const char* kinds[] = { "Keyword", "Form type", "Specific item", "FormList", "ALL group (AND)", "ANY group (OR)" };
			ImGuiMCP::SetNextItemWidth(-1.0f);
			if (ImGuiMCP::Combo("##ruletype", &kind, kinds, 6)) g_newRuleKind = static_cast<NewRuleKind>(kind);
			if (!g_ruleGroupPath.empty() && ImGuiMCP::Button("Add to root instead")) g_ruleGroupPath.clear();
			std::string breadcrumb = g_newRuleTarget == NewRuleTarget::kWhitelist ? "Allowed" : "Excluded";
			auto* target = g_newRuleTarget == NewRuleTarget::kWhitelist ? &g_editingConfig.rules : &g_editingConfig.blacklist;
			for (const auto index : g_ruleGroupPath) {
				if (index >= target->size() || ((*target)[index].kind != Engine::MatchRule::Kind::All && (*target)[index].kind != Engine::MatchRule::Kind::Any)) {
					g_ruleGroupPath.clear(); target = g_newRuleTarget == NewRuleTarget::kWhitelist ? &g_editingConfig.rules : &g_editingConfig.blacklist; break;
				}
				breadcrumb += std::format(" > {} group {}", (*target)[index].kind == Engine::MatchRule::Kind::All ? "ALL" : "ANY", index + 1);
				target = &(*target)[index].children;
			}
			auto& targetList = *target;
			ImGuiMCP::TextWrapped("Target: %s%s", breadcrumb.c_str(), g_ruleGroupPath.empty() ? " / root ANY" : "");

			if (g_newRuleKind == NewRuleKind::kAll || g_newRuleKind == NewRuleKind::kAny) {
				ImGuiMCP::TextWrapped("Create a group, select Add here, then add its children. Empty groups cannot be applied.");
				if (ImGuiMCP::Button("Add group")) {
					Engine::MatchRule rule; rule.kind = g_newRuleKind == NewRuleKind::kAll ? Engine::MatchRule::Kind::All : Engine::MatchRule::Kind::Any;
					if (g_ruleGroupPath.size() < 8) targetList.push_back(std::move(rule));
					else g_configFormMessage = "Maximum group depth reached.";
				}
			} else if (g_newRuleKind == NewRuleKind::kFormList) {
				ImGuiMCP::TextWrapped("Matches item/base forms in this list, including nested lists. A list of keywords does not match items carrying those keywords.");
				ImGuiMCP::SetNextItemWidth(-1.0f); ImGuiMCP::InputTextWithHint("##listeditor", "FormList EditorID (when available)", g_listEditorBuffer, sizeof(g_listEditorBuffer));
				ImGuiMCP::TextWrapped("Or leave EditorID empty and use plugin + local FormID (hex, without load-order prefix):");
				ImGuiMCP::SetNextItemWidth(-1.0f); ImGuiMCP::InputTextWithHint("##listplugin", "Plugin filename", g_listPluginBuffer, sizeof(g_listPluginBuffer));
				ImGuiMCP::SetNextItemWidth(-1.0f); ImGuiMCP::InputTextWithHint("##listid", "Local FormID, e.g. 812", g_listIDBuffer, sizeof(g_listIDBuffer));
				if (ImGuiMCP::Button("Add FormList")) {
					RE::BGSListForm* list = nullptr;
					if (g_listEditorBuffer[0]) list = RE::TESForm::LookupByEditorID<RE::BGSListForm>(g_listEditorBuffer);
					else {
						std::string_view input(g_listIDBuffer); if (input.starts_with("0x") || input.starts_with("0X")) input.remove_prefix(2);
						Engine::ItemRef key; key.pluginName = g_listPluginBuffer;
						const auto parsed = std::from_chars(input.data(), input.data() + input.size(), key.localFormID, 16);
						if (parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size()) {
							const auto resolved = EngineBound::ContainerPresets::Resolve(key, Engine::PresetFormKind::FormList);
							if (resolved.formID) list = RE::TESForm::LookupByID<RE::BGSListForm>(resolved.formID);
						}
					}
					if (list) {
						Engine::MatchRule rule; rule.kind = Engine::MatchRule::Kind::FormList; rule.formIdentity = EngineBound::ToItemRef(list);
						targetList.push_back(std::move(rule)); g_configFormMessage.clear();
					} else g_configFormMessage = "FormList not found. Check the EditorID or plugin/local FormID.";
				}
			} else if (g_newRuleKind == NewRuleKind::kKeyword) {
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::InputTextWithHint(
					"##keywordinput", "Keyword EditorID, e.g. VendorItemPotion", g_newRuleKeywordBuffer, sizeof(g_newRuleKeywordBuffer));
					if (ImGuiMCP::Button("Add##addkeywordrule") && g_newRuleKeywordBuffer[0] != '\0') {
					// Resolved before persisting (: keyword rules
					// persist as a stable symbolic criterion, never free
					// text) - same TESForm::LookupByEditorID<T> pattern
					// used throughout the project.
					auto* keyword = RE::TESForm::LookupByEditorID<RE::BGSKeyword>(g_newRuleKeywordBuffer);
					if (keyword) {
						Engine::MatchRule rule;
						rule.kind = Engine::MatchRule::Kind::Keyword;
						rule.keyword = g_newRuleKeywordBuffer;
						targetList.push_back(std::move(rule));
						g_newRuleKeywordBuffer[0] = '\0';
						g_configFormMessage.clear();
					} else {
						g_configFormMessage =
							std::format("No keyword with EditorID '{}' found - not added.", g_newRuleKeywordBuffer);
					}
				}
			} else if (g_newRuleKind == NewRuleKind::kFormType) {
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::Combo("##formtypeinput", &g_newRuleFormTypeIndex, kFormTypeOptions,
					static_cast<int>(std::size(kFormTypeOptions)));
					if (ImGuiMCP::Button("Add##addformtyperule")) {
					Engine::MatchRule rule;
					rule.kind = Engine::MatchRule::Kind::FormType;
					rule.formType = kFormTypeOptions[g_newRuleFormTypeIndex];
					targetList.push_back(std::move(rule));
				}
			} else {
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::InputTextWithHint(
					"##itemsearch", "Search known items by name...", g_itemSearchBuffer, sizeof(g_itemSearchBuffer));
				const std::string needle(g_itemSearchBuffer);
				if (!needle.empty()) {
					std::size_t shown = 0;
					for (const auto& item : a_virtualInventory.KnownItems()) {
						if (shown >= 20) {
							break;  // bounded - KnownItems can be large, this is a picker, not a browser
						}
						if (item.formID == 0) {
							continue;
						}
						auto* form = RE::TESForm::LookupByID(item.formID);
						const char* rawName = form ? form->GetName() : nullptr;
						const std::string displayName = rawName && rawName[0] != '\0' ? rawName : item.editorID;
						if (displayName.empty()) {
							continue;
						}
						const auto match = std::search(displayName.begin(), displayName.end(), needle.begin(), needle.end(),
							[](unsigned char a_lhs, unsigned char a_rhs) { return std::tolower(a_lhs) == std::tolower(a_rhs); });
						if (match == displayName.end()) {
							continue;
						}
						++shown;
						if (WorkshopUI::SelectRow(std::format("##itemresult{}", item.formID).c_str(), displayName.c_str(), false)) {
							Engine::MatchRule rule;
							rule.kind = Engine::MatchRule::Kind::FormIdentity;
							rule.formIdentity = item;
							targetList.push_back(std::move(rule));
							g_itemSearchBuffer[0] = '\0';
						}
					}
				}
			}
		}

		void SetContainerNameBuffer(const std::string& a_name)
		{
			g_containerNameBuffer.assign((std::max)(std::size_t{ 256 }, a_name.size() + 1), '\0');
			std::copy(a_name.begin(), a_name.end(), g_containerNameBuffer.begin());
		}

		std::string DefaultContainerName(std::uint32_t a_formID)
		{
			if (const auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_formID)) {
				if (const auto* name = ref->GetName(); name && name[0] != '\0') return name;
			}
			return std::format("Container {:#010x}", a_formID);
		}

		void DiscardContainerEdits()
		{
			g_configuringContainerFormID = 0;
			g_editingConfig = Engine::ContainerConfig{};
			g_ruleGroupPath.clear();
			g_configFormMessage.clear();
			g_defaultContainerName.clear();
			g_containerNameBuffer.clear();
			g_newRuleKeywordBuffer[0] = '\0';
			g_itemSearchBuffer[0] = '\0';
			g_mode = PanelMode::kStationView;
			CancelHotkeyCapture();
		}

		// a_registry.All lists every OTHER registered container as a
		// possible fallback target ('s "container designado como
		// nao classificado") - the container being edited is excluded, a
		// self-fallback is always the trivial cycle RouterGraph rejects
		// anyway.
		void RenderFallbackPicker(EngineBound::ContainerRegistry& a_registry)
		{
			std::vector<std::pair<std::uint32_t, std::string>> candidates;
			candidates.emplace_back(0u, "(none - unmatched items stay in the router)");
			for (const auto& container : a_registry.All()) {
				if (container.formID == g_configuringContainerFormID) {
					continue;
				}
				candidates.emplace_back(container.formID,
					container.config.displayName.empty() ? std::format("formID {:#010x}", container.formID)
														  : container.config.displayName);
			}

			std::size_t currentIndex = 0;
			for (std::size_t i = 0; i < candidates.size(); ++i) {
				if (candidates[i].first == g_editingConfig.routerFallbackFormID) {
					currentIndex = i;
					break;
				}
			}

			// Name text is rendered separately: user ##/### must never become an ImGui ID or hide its suffix.
			ImGuiMCP::TextWrapped("Selected fallback: %s", candidates[currentIndex].second.c_str());
			if (!g_editingConfig.routerFallbackFormID && g_editingConfig.routerFallbackIdentity.localFormID)
				ImGuiMCP::TextWrapped("Saved fallback is pending: %s. Select none to clear it.", Engine::StableFormKey(g_editingConfig.routerFallbackIdentity).c_str());
			ImGuiMCP::TextWrapped("Unmatched items destination");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			if (ImGuiMCP::BeginCombo("##fallbackpicker", "Choose a container")) {
				for (std::size_t i = 0; i < candidates.size(); ++i) {
					const auto text = candidates[i].first == 0 ? candidates[i].second :
						std::format("{} ({:#010x})", candidates[i].second, candidates[i].first);
					if (WorkshopUI::SelectRow(std::format("##fallback{}", candidates[i].first).c_str(),
						text.c_str(), i == currentIndex)) {
						g_editingConfig.routerFallbackFormID = candidates[i].first;
						g_editingConfig.routerFallbackIdentity = {};
					}
				}
				ImGuiMCP::EndCombo();
			}
		}

		// - the one piece Module B was missing: mode/priority/
		// whitelist/blacklist/isRouter/fallback, editable per registered
		// container. Entered by aiming at a container and pressing
		// hotkey_configure_container (OnInput below), which also registers
		// the container first if this is the first time (reusing
		// EngineBound::ContainerTargeting - - rather than
		// duplicating that resolution here). g_editingConfig is a working
		// copy (see its declaration) - nothing here touches the registry
		// until "Apply" is pressed.
		void RenderContainerConfigSection()
		{
			auto& registry = LogisticsModule::GetContainerRegistry();
			WorkshopUI::Section("Container name");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			ImGuiMCP::InputText("##containername", g_containerNameBuffer.data(), g_containerNameBuffer.size());
			if (ImGuiMCP::Button("Restore default name")) SetContainerNameBuffer(g_defaultContainerName);
			if (!g_editingConfig.presetOrigin.empty()) ImGuiMCP::TextWrapped("Origin: %s (%s)", g_editingConfig.presetOrigin.c_str(), g_editingConfig.manualOverride ? "player edits" : "preset");
			{
				WorkshopUI::Columns summary("container-summary"); summary.Next();
				WorkshopUI::Section("Receiving");
				int mode = static_cast<int>(g_editingConfig.mode);
				constexpr const char* modes[] = { "Content match", "Rule based", "Both (rule OR contents)" };
				ImGuiMCP::SetNextItemWidth(-1.0f);
				if (ImGuiMCP::Combo("##receiving", &mode, modes, 3)) g_editingConfig.mode = static_cast<Engine::ContainerMode>(mode);
				ImGuiMCP::TextWrapped("Flat rules: ANY (OR). Exclusions win. Both: rule OR existing contents.");
				summary.Next();
				WorkshopUI::Section("Distribution");
				WorkshopUI::Checkbox("##router", "Router: forward direct deposits", &g_editingConfig.isRouter);
				WorkshopUI::Checkbox("##global", "Global destination (Tier 3)", &g_editingConfig.globallyAvailable);
			}
			if (g_editingConfig.isRouter) RenderFallbackPicker(registry);
			else { g_editingConfig.routerFallbackFormID = 0; g_editingConfig.routerFallbackIdentity = {}; }
			if (ImGuiMCP::CollapsingHeader("Details / priority")) {
				ImGuiMCP::TextWrapped("Name is local to DL; Apply saves it. Blank uses the default. Content match accepts existing items only; Rule based uses Allowed. ALL requires every child; ANY requires one. Router uses OTHER destinations' rules; the select is FALLBACK only. Global extends Tier 3, never the local hotkey.");
				ImGuiMCP::Text("Reference: %#010x", g_configuringContainerFormID);
				ImGuiMCP::TextWrapped("Priority: higher wins destination ties.");
				ImGuiMCP::SetNextItemWidth(-1.0f);
				ImGuiMCP::InputScalar("##priority", ImGuiMCP::ImGuiDataType_S32, &g_editingConfig.priority);
			}
			WorkshopUI::Section("Rules");
			if (ImGuiMCP::Button(std::format("Allowed ({})##scope", g_editingConfig.rules.size()).c_str())) {
				g_newRuleTarget = NewRuleTarget::kWhitelist; g_ruleGroupPath.clear();
			}
			if (WorkshopUI::HeaderButton(std::format("Excluded ({})##scope", g_editingConfig.blacklist.size()).c_str())) {
				g_newRuleTarget = NewRuleTarget::kBlacklist; g_ruleGroupPath.clear();
			}
			const float height = (std::max)(WorkshopUI::RowsHeight(5), (std::min)(WorkshopUI::RowsHeight(9), ImGuiMCP::GetWindowHeight() * 0.52f));
			WorkshopUI::Columns rules("rule-workspace"); rules.Next();
			{
				WorkshopUI::Region tree("rule-tree", height);
				ImGuiMCP::TextColored(WorkshopUI::kBrass, "%s / root ANY", g_newRuleTarget == NewRuleTarget::kWhitelist ? "Allowed" : "Excluded");
				if (g_newRuleTarget == NewRuleTarget::kWhitelist) RenderRuleList(g_editingConfig.rules, "wl");
				else RenderRuleList(g_editingConfig.blacklist, "bl");
			}
			rules.Next();
			{
				WorkshopUI::Region add("rule-add", height);
				ImGuiMCP::TextColored(WorkshopUI::kBrass, "Add rule");
				RenderAddRuleForm(LogisticsModule::GetVirtualInventory());
			}
		}

		void ApplyContainerEdits()
		{
			auto& registry = LogisticsModule::GetContainerRegistry();
			auto candidate = g_editingConfig;
			candidate.displayName = Engine::ResolveContainerName(g_containerNameBuffer.data(), g_defaultContainerName);
			candidate.manualOverride = true;
			std::string ruleError;
			if (!Engine::ValidRuleTree(candidate.rules, ruleError) || !Engine::ValidRuleTree(candidate.blacklist, ruleError)) {
				g_configFormMessage = "Rejected: " + ruleError; return;
			}
			if (registry.SetConfig(g_configuringContainerFormID, candidate)) {
				g_editingConfig = std::move(candidate);
				SetContainerNameBuffer(g_editingConfig.displayName);
				g_configFormMessage = "Saved.";
			} else {
				g_configFormMessage = "Rejected: router fallback cycle. Choose another unmatched destination or turn Router off.";
			}
		}

		// (Nexus feedback, follow-up to):
		// Shift/Ctrl/Alt modifier support for hotkeys. Scan codes confirmed
		// against extern/commonlibsse-ng/include/REX/W32/DINPUT.h (DIK_*),
		// same source already used for -.
		//
		// RE::BSWin32KeyboardDevice::IsPressed looked like the obvious way
		// to query "is Shift held right now", and is declared in the
		// vendored header - but this vendored CommonLibSSE-NG copy has no
		//.cpp providing the vtable/relocation glue for the whole
		// BSIInputDevice/BSInputDevice/BSKeyboardDevice/BSWin32KeyboardDevice
		// family (confirmed: linking against it fails with 14 unresolved
		// externals, including the destructors). The header being present
		// is not the same as the function being usable -
		// used instead: track Shift/Ctrl/Alt held state ourselves from the
		// same keyboard InputEvent stream OnInput already receives for
		// every other key, which is proven to link and work in this binary.
		std::uint32_t g_heldModifiers = Engine::HotkeyModifier::kNone;

		std::uint32_t ModifierBitForScanCode(std::uint32_t a_code)
		{
			if (a_code == 0x1D || a_code == 0x9D) {
				return Engine::HotkeyModifier::kCtrl;  // Left/Right Ctrl
			}
			if (a_code == 0x2A || a_code == 0x36) {
				return Engine::HotkeyModifier::kShift;  // Left/Right Shift
			}
			if (a_code == 0x38 || a_code == 0xB8) {
				return Engine::HotkeyModifier::kAlt;  // Left/Right Alt
			}
			return Engine::HotkeyModifier::kNone;
		}

		bool IsModifierScanCode(std::uint32_t a_code)
		{
			return ModifierBitForScanCode(a_code) != Engine::HotkeyModifier::kNone;
		}

		// a_requiredMask == 0 (no modifier configured, the pre- default
		// for every hotkey) always matches regardless of what else is held -
		// preserves the exact pre- behavior for anyone who never
		// touches this, which matters because Shift/Ctrl are also common
		// vanilla movement binds (sprint/crouch) a player could easily be
		// holding by coincidence when pressing an unrelated single-key
		// hotkey. When a modifier IS configured, only those specific bit(s)
		// must be held - a modifier NOT in the mask is not checked either
		// way (so Ctrl+H configured still fires if Shift also happens to be
		// held), same permissive spirit.
		bool ModifiersSatisfied(std::uint32_t a_requiredMask)
		{
			if (a_requiredMask == Engine::HotkeyModifier::kNone) {
				return true;
			}
			return (g_heldModifiers & a_requiredMask) == a_requiredMask;
		}

		// Display prefix for RenderHotkeyRow, e.g. "Ctrl+Shift+" - fixed
		// Ctrl/Alt/Shift order regardless of capture order, so the same
		// combo always displays identically.
		std::string ModifierPrefix(std::uint32_t a_mask)
		{
			std::string prefix;
			if (a_mask & Engine::HotkeyModifier::kCtrl) {
				prefix += "Ctrl+";
			}
			if (a_mask & Engine::HotkeyModifier::kAlt) {
				prefix += "Alt+";
			}
			if (a_mask & Engine::HotkeyModifier::kShift) {
				prefix += "Shift+";
			}
			return prefix;
		}

		// Display readable PC DirectInput key names instead of requiring hexadecimal scan codes.
		const char* ScanCodeName(std::uint32_t a_code)
		{
			switch (a_code) {
			case 0x01: return "Esc";
			case 0x0E: return "Backspace";
			case 0x0F: return "Tab";
			case 0x1C: return "Enter";
			case 0x1D: return "Left Ctrl";
			case 0x2A: return "Left Shift";
			case 0x36: return "Right Shift";
			case 0x38: return "Left Alt";
			case 0x39: return "Space";
			case 0x3A: return "Caps Lock";
			case 0x02: return "1";
			case 0x03: return "2";
			case 0x04: return "3";
			case 0x05: return "4";
			case 0x06: return "5";
			case 0x07: return "6";
			case 0x08: return "7";
			case 0x09: return "8";
			case 0x0A: return "9";
			case 0x0B: return "0";
			case 0x10: return "Q";
			case 0x11: return "W";
			case 0x12: return "E";
			case 0x13: return "R";
			case 0x14: return "T";
			case 0x15: return "Y";
			case 0x16: return "U";
			case 0x17: return "I";
			case 0x18: return "O";
			case 0x19: return "P";
			case 0x1E: return "A";
			case 0x1F: return "S";
			case 0x20: return "D";
			case 0x21: return "F";
			case 0x22: return "G";
			case 0x23: return "H";
			case 0x24: return "J";
			case 0x25: return "K";
			case 0x26: return "L";
			case 0x2C: return "Z";
			case 0x2D: return "X";
			case 0x2E: return "C";
			case 0x2F: return "V";
			case 0x30: return "B";
			case 0x31: return "N";
			case 0x32: return "M";
			case 0x3B: return "F1";
			case 0x3C: return "F2";
			case 0x3D: return "F3";
			case 0x3E: return "F4";
			case 0x3F: return "F5";
			case 0x40: return "F6";
			case 0x41: return "F7";
			case 0x42: return "F8";
			case 0x43: return "F9";
			case 0x44: return "F10";
			case 0x57: return "F11";
			case 0x58: return "F12";
			// (Nexus feedback, user "a player" -
			// wanted hotkeys bindable off the alphanumeric row, already
			// occupied by another mod): the rebind capture in OnInput never
			// filtered which key it accepts - it already stored ANY
			// DirectInput scan code the engine reported. The only real gap
			// was this table only naming digits/letters/F1-F12/a few
			// specials, so anything else displayed as "(unrecognized key)"
			// even though the bind worked - reading as "not supported" when
			// it was really just an unlabeled hex value. Codes below
			// confirmed against the real vendored header
			// (extern/commonlibsse-ng/include/REX/W32/DINPUT.h DIK_* enum,
			//), not recalled from memory.
			case 0x0C: return "-";
			case 0x0D: return "=";
			case 0x1A: return "[";
			case 0x1B: return "]";
			case 0x27: return ";";
			case 0x28: return "'";
			case 0x29: return "`";
			case 0x2B: return "\\";
			case 0x33: return ",";
			case 0x34: return ".";
			case 0x35: return "/";
			case 0x9D: return "Right Ctrl";
			case 0xB8: return "Right Alt";
			case 0x45: return "Num Lock";
			case 0x46: return "Scroll Lock";
			case 0x37: return "Numpad *";
			case 0x4A: return "Numpad -";
			case 0x4E: return "Numpad +";
			case 0x53: return "Numpad .";
			case 0x9C: return "Numpad Enter";
			case 0xB5: return "Numpad /";
			case 0x47: return "Numpad 7";
			case 0x48: return "Numpad 8";
			case 0x49: return "Numpad 9";
			case 0x4B: return "Numpad 4";
			case 0x4C: return "Numpad 5";
			case 0x4D: return "Numpad 6";
			case 0x4F: return "Numpad 1";
			case 0x50: return "Numpad 2";
			case 0x51: return "Numpad 3";
			case 0x52: return "Numpad 0";
			case 0xC7: return "Home";
			case 0xC8: return "Up";
			case 0xC9: return "Page Up";
			case 0xCB: return "Left";
			case 0xCD: return "Right";
			case 0xCF: return "End";
			case 0xD0: return "Down";
			case 0xD1: return "Page Down";
			case 0xD2: return "Insert";
			case 0xD3: return "Delete";
			case 0xDB: return "Left Windows";
			case 0xDC: return "Right Windows";
			case 0xDD: return "Apps";
			default: return nullptr;
			}
		}

		// Renders "<label>: <modifier prefix><key name> [Rebind]" and,
		// while a_target is being captured, a capture prompt + [Cancel]
		// instead. Does not touch a_hotkey/a_modifiers itself -
		// Core::UIModule::OnInput is what actually assigns the captured
		// scan code and modifier mask, once the next non-modifier key-down
		// event arrives.
		void RenderHotkeyRow(
			const char* a_label, std::uint32_t a_hotkey, std::uint32_t a_modifiers, HotkeyCaptureTarget a_target)
		{
			if (g_capturingHotkey == a_target) {
				ImGuiMCP::TextWrapped("%s: hold Shift/Ctrl/Alt (optional), then press the key...", a_label);
				if (ImGuiMCP::Button(std::format("Cancel##{}", a_label).c_str())) {
					CancelHotkeyCapture();
				}
			} else {
				const char* name = ScanCodeName(a_hotkey);
				ImGuiMCP::TextWrapped("%s: %s%s", a_label, ModifierPrefix(a_modifiers).c_str(),
					name ? name : "(unrecognized key)");
				if (ImGuiMCP::Button(std::format("Rebind##{}", a_label).c_str())) {
					g_captureSurface = g_renderingSettings;
					g_capturingHotkey = a_target;
				}
			}
		}

		// Settings are provided by the panel and the framework entry. Changes apply live;
		// secondsPerUnit and log level also need explicit pushes to their consumers.
		// Save to file persists values. The framework callback requires __stdcall.
		void RenderPresetSettings(bool a_presets)
		{
			if (!a_presets) {
			WorkshopUI::Section("Registered destinations");
			static char search[256]{};
			ImGuiMCP::SetNextItemWidth(-1.0f);
			ImGuiMCP::InputTextWithHint("##destination-search", "Search destinations by name or reference...", search, sizeof(search));
			if (ImGuiMCP::Button("Clear search")) search[0] = '\0';
			auto entries = LogisticsModule::GetContainerRegistry().All();
			const auto label = [](const auto& entry) { return entry.config.displayName.empty() ? std::format("Container {:#010x}", entry.formID) : entry.config.displayName; };
			std::sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
				const auto left = label(a), right = label(b);
				const auto order = std::lexicographical_compare_three_way(left.begin(), left.end(), right.begin(), right.end(),
					[](unsigned char x, unsigned char y) { return std::tolower(x) <=> std::tolower(y); });
				return order == 0 ? a.formID < b.formID : order < 0;
			});
			const auto total = entries.size();
			std::erase_if(entries, [&](const auto& entry) { return !Engine::NameMatchesFilter(std::format("{} {:#010x}", label(entry), entry.formID), search); });
			ImGuiMCP::Text("%zu / %zu destinations", entries.size(), total);
			{
				const float destinationHeight = entries.empty() ? WorkshopUI::RowsHeight(1) : (std::min)(WorkshopUI::RowsHeight(6), (std::max)(WorkshopUI::RowsHeight(2), ImGuiMCP::GetWindowHeight() * 0.5f));
				WorkshopUI::Region list("destinations", destinationHeight);
				if (entries.empty()) ImGuiMCP::TextWrapped("No matching destinations.");
				if (ImGuiMCP::BeginTable("destination-table", 2, ImGuiMCP::ImGuiTableFlags_NoSavedSettings)) {
					ImGuiMCP::TableSetupColumn("Name", ImGuiMCP::ImGuiTableColumnFlags_WidthStretch);
					ImGuiMCP::TableSetupColumn("Action", ImGuiMCP::ImGuiTableColumnFlags_WidthFixed, ImGuiMCP::CalcTextSize("Configure").x + 1.3f * WorkshopUI::Em());
					for (const auto& entry : entries) {
						ImGuiMCP::TableNextColumn();
						ImGuiMCP::AlignTextToFramePadding();
						const auto name = label(entry);
						const bool duplicate = std::count_if(entries.begin(), entries.end(), [&](const auto& other) { return label(other) == name; }) > 1;
						const auto caption = duplicate ? std::format("{} ({:#010x})", name, entry.formID) : name;
						ImGuiMCP::TextWrapped("%s", caption.c_str());
						ImGuiMCP::TableNextColumn();
						if (ImGuiMCP::Button(std::format("Configure##preset-container{}", entry.formID).c_str())) {
					CancelHotkeyCapture();
					g_configuringContainerFormID = entry.formID; g_editingConfig = entry.config;
					g_defaultContainerName = DefaultContainerName(entry.formID); SetContainerNameBuffer(g_editingConfig.displayName);
					g_configFormMessage.clear(); g_ruleGroupPath.clear(); g_itemSearchBuffer[0] = '\0'; g_newRuleKeywordBuffer[0] = '\0';
					g_mode = PanelMode::kContainerConfig; if (g_window) g_window->IsOpen = true;
						}
					}
					ImGuiMCP::EndTable();
				}
			}
			const auto pending = LogisticsModule::GetContainerRegistry().Unresolved();
			if (!pending.empty()) {
				ImGuiMCP::Text("Pending saved destinations: %zu", pending.size());
				WorkshopUI::Region list("pending-destinations", WorkshopUI::RowsHeight(3));
				for (const auto& item : pending) ImGuiMCP::TextWrapped("%s:%06X. Origin: %s. %s", item.pluginName.c_str(), item.localFormID, item.config.presetOrigin.empty() ? "manual / legacy" : item.config.presetOrigin.c_str(), item.reason.c_str());
			}
			return;
			}
			WorkshopUI::Section("Container presets", "External defaults never replace saved settings automatically.");
			const auto view = EngineBound::ContainerPresets::Snapshot();
			if (view.busy) ImGuiMCP::TextWrapped("Working...");
			else {
				if (ImGuiMCP::Button("Retry pending presets")) EngineBound::ContainerPresets::Retry();
				if (WorkshopUI::HeaderButton("Reload preset files")) EngineBound::ContainerPresets::Retry(true);
			}
			if (ImGuiMCP::CollapsingHeader("Preset help / location")) ImGuiMCP::TextWrapped("Files: SKSE/Plugins/DwemerLogistics/Presets/. Retry resolves pending targets without loading cells. Reload rereads files; removing a file does not delete saved containers. Configure above edits a saved destination without aiming at its activator.");
			ImGuiMCP::Text("%zu preset files", view.files.size());
			{
				WorkshopUI::Region files("preset-files", WorkshopUI::RowsHeight(view.files.empty() ? 1 : 3));
				if (view.files.empty()) ImGuiMCP::TextWrapped("No preset files found.");
				for (std::size_t i = 0; i < view.files.size(); ++i) {
					const auto& file = view.files[i];
					ImGuiMCP::TextWrapped("%s: %s", file.origin.c_str(), file.status.c_str());
					if (!view.busy && ImGuiMCP::Button(std::format("Preview reapply##preset{}", i).c_str())) EngineBound::ContainerPresets::Preview(file.origin);
				}
			}
			if (!view.preview.empty()) {
				{ WorkshopUI::Region preview("preset-preview", WorkshopUI::RowsHeight(6)); ImGuiMCP::TextWrapped("%s", view.preview.c_str()); }
				ImGuiMCP::TextWrapped("Reapply replaces displayed saved settings, including player edits. It does not move items.");
				if (!view.busy) {
					if (view.token && WorkshopUI::PrimaryButton("Confirm reapply")) EngineBound::ContainerPresets::Confirm(view.token);
					const bool cancel = view.token ? WorkshopUI::HeaderButton("Cancel preview") : ImGuiMCP::Button("Cancel preview");
					if (cancel) EngineBound::ContainerPresets::CancelPreview();
				}
			}
		}

		void RenderGeneralSettings()
		{
			auto& config = AppConfig::GetMutable();
			bool changed = false;

			ImGuiMCP::TextWrapped("Changes apply immediately. Save keeps them after restart.");
			WorkshopUI::Section("Controls");
			RenderHotkeyRow("Panel hotkey", config.craftingQueue.hotkeyOpenPanel,
				config.craftingQueue.hotkeyOpenPanelModifiers, HotkeyCaptureTarget::kOpenPanel);
			RenderHotkeyRow("Configure-container hotkey", config.containerRouting.hotkeyConfigureContainer,
				config.containerRouting.hotkeyConfigureContainerModifiers, HotkeyCaptureTarget::kConfigureContainer);
			RenderHotkeyRow("Deposit hotkey", config.containerRouting.hotkeyDeposit,
				config.containerRouting.hotkeyDepositModifiers, HotkeyCaptureTarget::kDeposit);
			{
			WorkshopUI::Columns columns("settings-columns"); columns.Next();
			WorkshopUI::Section("Crafting queue");
			ImGuiMCP::TextWrapped("Seconds per produced unit");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			changed |= ImGuiMCP::InputScalar("##Seconds per produced unit", ImGuiMCP::ImGuiDataType_Double,
				&config.craftingQueue.secondsPerUnit);
			changed |= WorkshopUI::Checkbox("##advance-time", "Advance game time while producing",
				&config.craftingQueue.advanceGameTime);
			ImGuiMCP::TextWrapped("Station detection radius");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			changed |= ImGuiMCP::SliderFloat("##Station detection radius", &config.craftingQueue.stationRadius,
				50.0f, 1000.0f, "%.0f");

			ImGuiMCP::Separator();
			columns.Next();
			WorkshopUI::Section("Logistics");
			ImGuiMCP::TextWrapped("Deposit/virtual inventory radius");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			changed |= ImGuiMCP::SliderFloat("##Deposit/virtual inventory radius",
				&config.containerRouting.depositRadius, 100.0f, 8192.0f, "%.0f");
			changed |= WorkshopUI::Checkbox("##move-gold", "Move gold during proximity deposit", &config.containerRouting.moveGold);
			// Keep the latest operation result available in the panel as well as the log.
			if (!g_lastDepositResult.empty()) {
				ImGuiMCP::TextWrapped("Last deposit: %s", g_lastDepositResult.c_str());
			}

			ImGuiMCP::Separator();
			// 3 tiers now - player feedback
			// already established that internal doc references never
			// belong in player-visible text, so this stays a comment only.
			}
			if (ImGuiMCP::CollapsingHeader("Diagnostics and safety")) {
			ImGuiMCP::Text("Automaton");
			const auto& summonWatcher = AutomatonModule::GetSummonWatcher();
			ImGuiMCP::Text("Tier 1 resolved: %s", summonWatcher.IsResolved(EngineBound::AutomatonTier::kTier1) ? "yes" : "NO");
			ImGuiMCP::Text("Tier 2 resolved: %s", summonWatcher.IsResolved(EngineBound::AutomatonTier::kTier2) ? "yes" : "NO");
			ImGuiMCP::Text("Tier 3 resolved: %s", summonWatcher.IsResolved(EngineBound::AutomatonTier::kTier3) ? "yes" : "NO");
			if (!summonWatcher.IsAnyResolved()) {
				ImGuiMCP::TextWrapped("(esl not installed/loaded?)");
			}
			if (!summonWatcher.LastResult().empty()) {
				ImGuiMCP::TextWrapped("Last automaton cast: %s", summonWatcher.LastResult().c_str());
			}
			ImGuiMCP::Text("Compartment: %s", AutomatonModule::GetStash().IsBaseObjectResolved() ? "available" : "NOT available");
			ImGuiMCP::Separator();

			// /+: aim at a container and press this
			// hotkey to register it (CONTENT_MATCH default the first time)
			// and open its config form (mode/priority/whitelist/blacklist/
			// isRouter/fallback,) - only a container registered
			// this way is ever seen by the virtual inventory (Module C).
			ImGuiMCP::TextWrapped("Registered containers: %zu (aim at a container and press the hotkey above to add/configure one).",
				LogisticsModule::GetContainerRegistry().All().size());
			// Expose current registry state to diagnose save/restore and unresolved references.
			if (const auto lastSave = LogisticsModule::GetContainerRegistry().LastSaveCount()) {
				const auto wroteRecord = LogisticsModule::GetContainerRegistry().LastSaveWroteToRecord();
				if (wroteRecord && !*wroteRecord) {
					// OpenRecord itself failed - the count
					// above was seen in memory but NEVER reached the co-save
					// file, a distinction LastSaveCount alone could not
					// make (see log for the OpenRecord error, if reachable).
					WorkshopUI::Warning(ImGuiMCP::ImVec4(1.0f, 0.55f, 0.5f, 1.0f),
						"Last save SAW %zu registered container(s) but FAILED to write the co-save record "
						"(OpenRecord failed) - none of them will survive a reload. See log.",
						*lastSave);
				} else {
					ImGuiMCP::TextWrapped("Last save wrote %zu registered container(s) to co-save (this session only - "
								 "check this right after pressing F5, before closing the game).",
						*lastSave);
				}
			}
			// Show unresolved registration diagnostics in Settings as well as the log.
			if (const auto lastLoad = LogisticsModule::GetContainerRegistry().LastLoadResult()) {
				const auto [restored, total] = *lastLoad;
				if (restored < total) {
					// Unresolved references can recover when their cells load. The proximity retry
					// avoids requiring manual registration for a temporarily unloaded cell.
					WorkshopUI::Warning(ImGuiMCP::ImVec4(1.0f, 0.6f, 0.2f, 1.0f),
						"Last save load: restored %zu of %zu previously-registered container(s) - "
						"%zu not found yet (its cell may not be loaded this session). Walk near it and "
						"use Refresh in a Crafting/Alchemy header - only re-register manually if that never resolves it.",
						restored, total, total - restored);
				} else {
					ImGuiMCP::TextWrapped("Last save load: restored %zu of %zu previously-registered container(s).",
						restored, total);
				}
			}
			// Retry unresolved references from nearby loaded cells before rebuilding the view.
			if (const auto unresolved = LogisticsModule::GetContainerRegistry().UnresolvedCount(); unresolved > 0) {
				WorkshopUI::Warning(ImGuiMCP::ImVec4(1.0f, 0.6f, 0.2f, 1.0f),
					"%zu previously-registered container(s) not found nearby yet - get within the deposit "
					"radius and press Refresh (Crafting/Alchemy tab) to retry, or aim and press the hotkey "
					"above to register again.",
					unresolved);
			}

			ImGuiMCP::Separator();
			ImGuiMCP::Text("Safety");
			ImGuiMCP::TextWrapped("Max items per batch operation");
			ImGuiMCP::SetNextItemWidth(-1.0f);
			changed |= ImGuiMCP::InputScalar("##Max items per batch operation", ImGuiMCP::ImGuiDataType_U32,
				&config.safety.maxItemsPerOperation);

			ImGuiMCP::Separator();
			ImGuiMCP::Text("Logging: %s", config.logLevel.c_str());
			ImGuiMCP::SameLine();
			if (ImGuiMCP::Button("trace##loglevel")) {
				config.logLevel = "trace";
				changed = true;
			}
			ImGuiMCP::SameLine();
			if (ImGuiMCP::Button("debug##loglevel")) {
				config.logLevel = "debug";
				changed = true;
			}
			ImGuiMCP::SameLine();
			if (ImGuiMCP::Button("info##loglevel")) {
				config.logLevel = "info";
				changed = true;
			}

			}
			if (changed) {
				Engine::ClampToSafeRanges(config);
				CraftingModule::GetCraftExecutor().SetSecondsPerUnit(config.craftingQueue.secondsPerUnit);
				// alchemy's queue shares this same
				// interval (no separate config knob) - keep both live-apply
				// paths in sync.
				LogisticsModule::GetAlchemyCraftExecutor().SetSecondsPerUnit(config.craftingQueue.secondsPerUnit);
				Log::ApplyConfiguredLevel(config.logLevel);
			}
			ImGuiMCP::Separator();
			if (WorkshopUI::PrimaryButton("Save")) {
				if (AppConfig::SaveToFile()) {
					spdlog::info("UIModule: settings saved to config/DwemerLogistics.toml.");
				} else {
					spdlog::error("UIModule: failed to save settings - see previous log line for the reason.");
				}
			}

		}

		// Fixed compartment capacities are 500 and 1000 weight units; tiers differ deliberately.
		constexpr float kTier1CompartmentMaxWeight = 500.0f;
		constexpr float kTier2CompartmentMaxWeight = 1000.0f;

		const char* AutomatonTierLabel(EngineBound::AutomatonTier a_tier)
		{
			switch (a_tier) {
			case EngineBound::AutomatonTier::kTier1: return "Tier 1";
			case EngineBound::AutomatonTier::kTier2: return "Tier 2";
			case EngineBound::AutomatonTier::kTier3: return "Tier 3";
			default: return "?";
			}
		}

		// Activated automaton's interaction menu : "Show me your
		// compartment" (Tier 1/2 only) and "Organize my inventory" (all
		// tiers - Tier 1/2 fills the compartment up to its weight cap,
		// Tier 3 runs the mod's core global distribution instead). Reached
		// ONLY by activating the summoned automaton - never opens on its
		// own just from casting the summon spell, so summoning it mid-
		// combat never interrupts the player.
		void QueueDeposit(bool global, bool automaton = true)
		{
			if (g_depositBusy.exchange(true)) return;
			const auto epoch = g_depositEpoch.load();
			const auto config = AppConfig::Get();
			if (automaton) g_automatonActionMessage = "Organizing inventory...";
			else g_lastDepositResult = "Organizing inventory...";
			auto* tasks = SKSE::GetTaskInterface();
			if (!tasks) { g_depositBusy = false; if (automaton) g_automatonActionMessage = "Task interface unavailable."; else g_lastDepositResult = "Task interface unavailable."; return; }
			tasks->AddTask([global, automaton, config, epoch]() {
				if (epoch != g_depositEpoch.load()) return;
				std::string result;
				try {
					result = global ? EngineBound::DepositAction::RunGlobalDeposit(LogisticsModule::GetContainerRegistry(),
						config.containerRouting.moveGold, config.safety.maxItemsPerOperation) :
						EngineBound::DepositAction::RunProximityDeposit(LogisticsModule::GetContainerRegistry(), config.containerRouting.depositRadius,
							config.containerRouting.moveGold, config.safety.maxItemsPerOperation);
				} catch (const std::exception& e) { result = std::string("Deposit failed: ") + e.what(); }
				std::scoped_lock lock(g_depositResultMutex);
				if (epoch == g_depositEpoch.load()) { g_depositResult = DepositResult{std::move(result), automaton}; g_depositBusy = false; }
			});
		}

		void RenderAutomatonSection()
		{
			WorkshopUI::Section("Summoned companion");
			ImGuiMCP::Text("Dwemer Logistic (%s)", AutomatonTierLabel(g_automatonTier));
			ImGuiMCP::Separator();

			auto& stash = AutomatonModule::GetStash();
			auto* player = RE::PlayerCharacter::GetSingleton();
			const auto& config = AppConfig::Get();

			if (g_automatonTier != EngineBound::AutomatonTier::kTier3) {
				WorkshopUI::Columns columns("automaton-columns"); columns.Next();
				WorkshopUI::Section("Nearby containers", "Organize into registered destinations within local range.");
				const float maxWeight = g_automatonTier == EngineBound::AutomatonTier::kTier1
					? kTier1CompartmentMaxWeight
					: kTier2CompartmentMaxWeight;

				// Tier 1/2 have two separate actions: organize nearby inventory or open the
				// personal compartment. Tier 3 alone distributes to global destinations.
				const bool hasContainerNearby = EngineBound::DepositAction::AnyContainerInRange(
					LogisticsModule::GetContainerRegistry(), config.containerRouting.depositRadius);
				if (hasContainerNearby) {
					if (WorkshopUI::PrimaryButton("Organize my inventory")) {
						QueueDeposit(false);
					}
				} else {
					// Requested : no point offering a button
					// that can never do anything here - hidden in favor of
					// an explicit reason, same spirit as every other
					// "nothing to do, here's why" message in this project.
					ImGuiMCP::TextDisabled("No containers configured nearby.");
				}
				columns.Next();
				WorkshopUI::Section("Personal compartment", "Open the vanilla container menu to deposit or withdraw items.");
				// + re-fix : opens the real vanilla container swap
				// menu (AutomatonStash::OpenCompartmentMenu) instead of a
				// custom take-only list - the player moves items in BOTH
				// directions themselves, same as any other chest.
				if (ImGuiMCP::Button("Show me your compartment")) {
					g_window->IsOpen = false;
					if (!stash.OpenCompartmentMenu(player)) {
						g_automatonActionMessage = "the compartment is not available right now.";
					}
				}
				ImGuiMCP::Text("Compartment: %.0f / %.0f weight", stash.CurrentWeight(), maxWeight);
			} else {
				WorkshopUI::Section("Global distribution");
				ImGuiMCP::TextWrapped(
					"Distributes your eligible inventory across every container you have marked "
					"\"Available globally\", wherever you are.");
				ImGuiMCP::TextWrapped("Global destinations must still accept each item through their rules or contents. "
					"Router forwarding is a separate action for direct deposits.");
				if (WorkshopUI::PrimaryButton("Organize my inventory")) {
					QueueDeposit(true);
				}
			}

			if (!g_automatonActionMessage.empty()) {
				ImGuiMCP::Separator();
				ImGuiMCP::TextWrapped("%s", g_automatonActionMessage.c_str());
			}
		}

		enum class SettingsPage { kGeneral, kContainers, kPresets };

		void RenderSettingsPage(SettingsPage a_page, SettingsSurface a_surface)
		{
			static SettingsSurface lastSurface = SettingsSurface::kNone;
			static SettingsPage lastPage = SettingsPage::kGeneral;
			const bool focused = ImGuiMCP::IsWindowFocused(ImGuiMCP::ImGuiFocusedFlags_RootAndChildWindows);
			if (focused) {
				if (lastSurface != a_surface || lastPage != a_page) CancelHotkeyCapture();
				lastSurface = a_surface; lastPage = a_page;
				if (a_page == SettingsPage::kGeneral) g_settingsFocusedThisFrame = a_surface;
			}
			// A hidden/unfocused manager must not cancel capture in the other surface.
			if (a_page != SettingsPage::kGeneral && g_captureSurface == a_surface) CancelHotkeyCapture();
			g_renderingSettings = a_surface;
			if (a_page == SettingsPage::kGeneral) RenderGeneralSettings();
			else RenderPresetSettings(a_page == SettingsPage::kPresets);
			g_renderingSettings = SettingsSurface::kNone;
		}

		void RenderPanelSettings()
		{
			if (ImGuiMCP::BeginTabBar("settings-tabs", ImGuiMCP::ImGuiTabBarFlags_FittingPolicyScroll)) {
				constexpr const char* names[] = { "General", "Containers", "Presets" };
				for (int page = 0; page < 3; ++page) {
					if (ImGuiMCP::BeginTabItem(names[page])) {
						{
							WorkshopUI::Region content(names[page], ImGuiMCP::GetContentRegionAvail().y, false);
							RenderSettingsPage(static_cast<SettingsPage>(page), SettingsSurface::kPanel);
						}
						ImGuiMCP::EndTabItem();
					}
				}
				ImGuiMCP::EndTabBar();
			}
		}

		void __stdcall RenderWindow()
		{
			WorkshopUI::Theme theme;
			auto* viewport = ImGuiMCP::GetMainViewport();
			if (!viewport) return;
			const auto work = viewport->WorkSize.x > 0 && viewport->WorkSize.y > 0 ? viewport->WorkSize : viewport->Size;
			const auto bounds = Engine::WorkshopBounds(work.x, work.y, WorkshopUI::Em());
			ImGuiMCP::SetNextWindowSizeConstraints(ImGuiMCP::ImVec2(bounds.minWidth, bounds.minHeight),
				ImGuiMCP::ImVec2(bounds.maxWidth, bounds.maxHeight));
			ImGuiMCP::SetNextWindowSize(ImGuiMCP::ImVec2(bounds.width, bounds.height), ImGuiMCP::ImGuiCond_FirstUseEver);
			ImGuiMCP::SetNextWindowPos(ImGuiMCP::ImVec2(viewport->WorkPos.x + work.x * 0.5f,
				viewport->WorkPos.y + work.y * 0.5f), ImGuiMCP::ImGuiCond_FirstUseEver, ImGuiMCP::ImVec2(0.5f, 0.5f));
			ImGuiMCP::SetNextWindowBgAlpha(1.0f);
			WorkshopUI::Window window("Dwemer Logistics##DwemerLogisticsWorkshopWindow");
			if (!window.Visible()) return;
			g_panelFocusedThisFrame = ImGuiMCP::IsWindowFocused(ImGuiMCP::ImGuiFocusedFlags_RootAndChildWindows);
			const bool stationHeader = g_mode == PanelMode::kStationView;
			bool applyRequested = false;
			if (ImGuiMCP::Button("Close")) {
				g_window->IsOpen = false;
				if (g_mode == PanelMode::kContainerConfig) DiscardContainerEdits();
				CancelHotkeyCapture();
				return;
			}
			if (g_mode == PanelMode::kContainerConfig) {
				applyRequested = WorkshopUI::HeaderButton("Apply", true);
			} else if (g_mode == PanelMode::kStationView) {
				if (WorkshopUI::HeaderButton("Settings")) {
					g_mode = PanelMode::kSettings;
				}
			}
			StationSnapshot station;
			if (g_mode == PanelMode::kStationView) {
				// See g_cachedStation for why distance invalidates the occupied-station cache.
				const auto live = ResolveCurrentStation();
				auto* player = RE::PlayerCharacter::GetSingleton();
				if (live.kind != StationView::kNone) {
					g_cachedStation = live;
					if (player) {
						g_cachedStationPosition = player->GetPosition();
					}
				} else if (g_cachedStation.kind != StationView::kNone && player &&
						   player->GetPosition().GetDistance(g_cachedStationPosition) >
							   AppConfig::Get().craftingQueue.stationRadius) {
					// The player walked away for real - the cache no longer
					// applies (reported regression: without this, the
					// tab kept showing forever, see g_cachedStation comment).
					g_cachedStation = StationSnapshot{};
				}
				station = live.kind != StationView::kNone ? live : g_cachedStation;
			}
			// A header click lives only in this frame and the active station section.
			const bool refreshRequested = stationHeader && g_mode == PanelMode::kStationView &&
				(station.kind == StationView::kAlchemy ||
					(station.kind == StationView::kCrafting && station.craftingKeyword)) &&
				WorkshopUI::HeaderButton("Refresh");
			const char* context = g_mode == PanelMode::kSettings ? "Settings" :
				g_mode == PanelMode::kContainerConfig ? "Container configuration" :
				g_mode == PanelMode::kAutomaton ? "Automaton" :
				station.kind == StationView::kCrafting ? "Crafting" : station.kind == StationView::kAlchemy ? "Alchemy" : "Workshop";
			if (g_mode == PanelMode::kStationView && station.kind == StationView::kCrafting && station.craftingKeyword) {
				ImGuiMCP::TextWrapped("Crafting Station: %s", station.craftingKeyword->GetFormEditorID());
			} else ImGuiMCP::TextWrapped("%s", context);
			const bool containerView = g_mode == PanelMode::kContainerConfig;
			// Post-field Apply updates this header feedback on the next frame.
			if (containerView && !g_configFormMessage.empty()) ImGuiMCP::TextWrapped("%s", g_configFormMessage.c_str());
			ImGuiMCP::Separator();
			{
				const float footer = containerView ? 0.0f : WorkshopUI::Em() * 1.8f;
				WorkshopUI::Region body("workshop-content", ImGuiMCP::GetContentRegionAvail().y - footer, false);
			if (g_mode == PanelMode::kSettings) {
				RenderPanelSettings();
			} else if (g_mode == PanelMode::kContainerConfig) {
				RenderContainerConfigSection();
			} else if (g_mode == PanelMode::kAutomaton) {
				RenderAutomatonSection();
			} else {

				switch (station.kind) {
				case StationView::kCrafting:
					RenderCraftingSection(station.craftingKeyword, refreshRequested);
					break;
				case StationView::kAlchemy:
					RenderAlchemySection(refreshRequested);
					break;
				case StationView::kNone:
				default:
					ImGuiMCP::Text("Not at a crafting or alchemy station.");
					break;
				}
			}

			}
			// InputText/InputScalar must commit the last edit before copying the candidate.
			if (applyRequested && g_mode == PanelMode::kContainerConfig) ApplyContainerEdits();
			if (!containerView) {
				ImGuiMCP::Separator();
				ImGuiMCP::TextDisabled("Dwemer Logistics - Workshop");
			}
		}

		// polls for a pending automaton activation
		// every frame, regardless of whether this panel is currently open -
		// SKSEMenuFramework::Model::EventType::kBeforeRender is the closest
		// confirmed "runs every frame" hook this framework exposes (ASSUMPTION,
		// - never seen firing in the development environment). Opens the
		// panel itself on activation (same as the hotkey does), since the
		// player may not have had it open at all.
		void __stdcall OnFrameTick(SKSEMenuFramework::Model::EventType a_type)
		{
			if (a_type == SKSEMenuFramework::Model::EventType::kCloseMenu &&
				g_captureSurface == SettingsSurface::kFramework) {
				CancelHotkeyCapture();
			}
			if (a_type == SKSEMenuFramework::Model::EventType::kAfterRender) {
				unsigned snapshot = g_panelFocusedThisFrame ? kPanelFocused : 0;
				if (g_settingsFocusedThisFrame == SettingsSurface::kPanel) snapshot |= kPanelSettingsFocused;
				if (g_settingsFocusedThisFrame == SettingsSurface::kFramework) snapshot |= kFrameworkSettingsFocused;
				if (const auto* io = ImGuiMCP::GetIO(); io && io->WantTextInput) snapshot |= kTextInput;
				g_inputSnapshot = (static_cast<std::uint64_t>(InputClockMs()) << 8) | snapshot;
				if (g_capturingHotkey != HotkeyCaptureTarget::kNone &&
					Engine::DecideHotkey(Engine::HotkeyAction::kCapture, ReadInputContext()) != Engine::HotkeyReason::kAllowed) {
					CancelHotkeyCapture();
				}
				return;
			}
			if (a_type != SKSEMenuFramework::Model::EventType::kBeforeRender) {
				return;
			}
			{ std::scoped_lock lock(g_depositResultMutex); if (g_depositResult) {
				if (g_depositResult->automaton) g_automatonActionMessage = std::move(g_depositResult->message);
				else { g_lastDepositResult = std::move(g_depositResult->message); spdlog::info("UIModule: hotkey_deposit - {}", g_lastDepositResult); }
				g_virtualInventoryEverRefreshed = false;
				g_depositResult.reset();
			} }
			g_panelFocusedThisFrame = false;
			g_settingsFocusedThisFrame = SettingsSurface::kNone;
			if (g_window && !g_window->IsOpen) {
				if (g_mode == PanelMode::kContainerConfig) {
					DiscardContainerEdits();
				}
				ClearSearchFields();  // search text does not outlive the panel
			}
			if (const auto tier = AutomatonModule::GetActivation().TakeActivation()) {
				g_automatonTier = *tier;
				g_automatonActionMessage.clear();
				g_mode = PanelMode::kAutomaton;
				if (g_window) {
					g_window->IsOpen = true;
				}
			}
		}

		void RenderFrameworkPage(SettingsPage a_page)
		{
			WorkshopUI::Theme theme;
			WorkshopUI::Region body("workshop-framework-settings",
				(std::max)(WorkshopUI::Em() * 12.0f, ImGuiMCP::GetContentRegionAvail().y), false);
			RenderSettingsPage(a_page, SettingsSurface::kFramework);
		}

		void __stdcall RenderFrameworkSettings() { RenderFrameworkPage(SettingsPage::kGeneral); }
		void __stdcall RenderFrameworkContainers() { RenderFrameworkPage(SettingsPage::kContainers); }
		void __stdcall RenderFrameworkPresets() { RenderFrameworkPage(SettingsPage::kPresets); }

		bool __stdcall OnInput(RE::InputEvent* a_event)
		{
			if (!a_event || !g_window) {
				return false;
			}
			if (a_event->device != RE::INPUT_DEVICE::kKeyboard) {
				return false;
			}
			auto* button = a_event->AsButtonEvent();
			if (!button) {
				return false;
			}

			// update the self-tracked modifier state
			// from EVERY keyboard transition seen here, before the context
			// gate below - if this ran after that gate, releasing a
			// modifier while the console happens to be open would never be
			// observed, leaving g_heldModifiers stuck "held" until the next
			// unrelated press/release resyncs it. IsPressed (Value >
			// 0.0F) covers both the initial IsDown edge and the repeating
			// IsHeld frames; IsUp is the release edge.
			if (const auto modBit = ModifierBitForScanCode(button->GetIDCode()); modBit != Engine::HotkeyModifier::kNone) {
				if (button->IsUp()) {
					g_heldModifiers &= ~modBit;
				} else if (button->IsPressed()) {
					g_heldModifiers |= modBit;
				}
			}

			const auto context = ReadInputContext();
			if (g_capturingHotkey != HotkeyCaptureTarget::kNone &&
				Engine::DecideHotkey(Engine::HotkeyAction::kCapture, context) != Engine::HotkeyReason::kAllowed) {
				if (button->IsDown()) AllowHotkey(Engine::HotkeyAction::kCapture, context);
				CancelHotkeyCapture();
				return false;
			}
			if (!button->IsDown()) {
				return false;
			}

			// Rebind capture (player feedback): the next
			// non-modifier key-down event while capturing becomes the new
			// hotkey instead of being interpreted normally. Esc cancels
			// instead of binding, since it already has an obvious meaning
			// to a player. : a modifier key-down
			// (Shift/Ctrl/Alt) by itself no longer finalizes the capture -
			// it is consumed and capture keeps waiting, so the player can
			// hold Shift/Ctrl/Alt and THEN press the real key as one
			// gesture; whatever modifier(s) are still held at the moment
			// the non-modifier key arrives (g_heldModifiers, tracked above)
			// get saved alongside it. This also means a modifier can no
			// longer be bound BY ITSELF (it was technically possible
			// before, since capture used to accept any key-down
			// unconditionally) - a deliberate trade-off, modifiers are
			// meant to combine with a key, not stand alone.
			if (g_capturingHotkey != HotkeyCaptureTarget::kNone) {
				if (!AllowHotkey(Engine::HotkeyAction::kCapture, context)) return false;
				const auto code = button->GetIDCode();
				if (code == 0x01) {
					spdlog::info("UIModule: hotkey rebind cancelled (Esc pressed).");
					CancelHotkeyCapture();
				} else if (IsModifierScanCode(code)) {
					// Still waiting for the real key - do not finalize yet.
				} else {
					const auto modifiers = g_heldModifiers;
					auto& config = AppConfig::GetMutable();
					if (g_capturingHotkey == HotkeyCaptureTarget::kOpenPanel) {
						config.craftingQueue.hotkeyOpenPanel = code;
						config.craftingQueue.hotkeyOpenPanelModifiers = modifiers;
						spdlog::info("UIModule: panel hotkey rebound to scan code {:#04x} (modifiers {:#03x}).",
							code, modifiers);
					} else if (g_capturingHotkey == HotkeyCaptureTarget::kConfigureContainer) {
						config.containerRouting.hotkeyConfigureContainer = code;
						config.containerRouting.hotkeyConfigureContainerModifiers = modifiers;
						spdlog::info(
							"UIModule: configure-container hotkey rebound to scan code {:#04x} (modifiers {:#03x}).",
							code, modifiers);
					} else {
						config.containerRouting.hotkeyDeposit = code;
						config.containerRouting.hotkeyDepositModifiers = modifiers;
						spdlog::info("UIModule: deposit hotkey rebound to scan code {:#04x} (modifiers {:#03x}).",
							code, modifiers);
					}
					CancelHotkeyCapture();
				}
				return true;  // consume - this keypress was for the rebind UI, not gameplay
			}

			// config/DwemerLogistics.toml already
			// reserved this scan code (containerRouting.hotkeyConfigureContainer)
			// for exactly this - registering the container under the
			// crosshair is the minimum slice of needed to make
			// the virtual inventory see anything beyond the player's own
			// inventory at all (there was previously NO way to reach a
			// non-empty ContainerRegistry in-game).
			if (button->GetIDCode() == AppConfig::Get().containerRouting.hotkeyConfigureContainer &&
				ModifiersSatisfied(AppConfig::Get().containerRouting.hotkeyConfigureContainerModifiers)) {
				if (!AllowHotkey(Engine::HotkeyAction::kConfigureContainer, context)) return false;
				auto& registry = LogisticsModule::GetContainerRegistry();
				const auto result = EngineBound::ContainerTargeting::RegisterCrosshairTarget(registry);
				spdlog::info("UIModule: hotkey_configure_container - {}", result.message);
				// (player feedback): registering a
				// container used to silently require the player to know to
				// click "Refresh" afterward - rebuild
				// right away instead, same radius the panel's own Refresh
				// button already uses.
				LogisticsModule::RebuildVirtualInventory(AppConfig::Get().containerRouting.depositRadius);

				// "mira + hotkey abre o
				// formulario" - the config panel, not just registration.
				// containerFormID is 0 only when nothing under the
				// crosshair resolved to a real container at all (see
				// ContainerTargeting::RegisterCrosshairTarget), in which
				// case there is nothing to configure and the panel stays
				// closed/unchanged.
				if (result.containerFormID != 0) {
					g_configuringContainerFormID = result.containerFormID;
					g_editingConfig = registry.ConfigFor(result.containerFormID).value_or(Engine::ContainerConfig{});
					g_ruleGroupPath.clear();
					g_defaultContainerName = DefaultContainerName(result.containerFormID);
					SetContainerNameBuffer(g_editingConfig.displayName);
					g_configFormMessage.clear();
					g_newRuleKeywordBuffer[0] = '\0';
					g_itemSearchBuffer[0] = '\0';
					g_mode = PanelMode::kContainerConfig;
					g_window->IsOpen = true;
				}
				return true;
			}

			// first wiring of hotkey_deposit -
			// previously reserved in config/UI but never dispatched to any
			// action.
			if (button->GetIDCode() == AppConfig::Get().containerRouting.hotkeyDeposit &&
				ModifiersSatisfied(AppConfig::Get().containerRouting.hotkeyDepositModifiers)) {
				if (!AllowHotkey(Engine::HotkeyAction::kDeposit, context)) return false;
				QueueDeposit(false, false);
				return true;
			}

			if (button->GetIDCode() != AppConfig::Get().craftingQueue.hotkeyOpenPanel ||
				!ModifiersSatisfied(AppConfig::Get().craftingQueue.hotkeyOpenPanelModifiers)) {
				return false;
			}

			if (!AllowHotkey(Engine::HotkeyAction::kOpenPanel, context)) return false;

			const bool willOpen = !g_window->IsOpen;
			if (willOpen) {
				// the snapshot is only rebuilt on request, so anything
				// crafted or moved outside the panel since the last visit
				// (vanilla Alchemy Lab, loot, drops) would leave it stale and
				// the queue would plan against ingredients that are gone. Force
				// a real rebuild on the first render after every open.
				g_virtualInventoryEverRefreshed = false;
				ClearSearchFields();

				// Capture the occupied station before CraftingMenuSwap::CloseIfOpen can end occupancy.
				spdlog::info(
					"UIModule: hotkey_open_panel pressed - {}", EngineBound::StationDetector::DescribeOccupiedFurniture());
				g_cachedStation = ResolveCurrentStation();
				if (auto* player = RE::PlayerCharacter::GetSingleton()) {
					g_cachedStationPosition = player->GetPosition();
				}
				EngineBound::CraftingMenuSwap::CloseIfOpen();
				g_mode = PanelMode::kStationView;
			}
			g_window->IsOpen = willOpen;
			return true;  // consume the key so it doesn't also move/act in-game
		}
	}

	void OnDataLoaded()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			spdlog::warn("UIModule: SKSE Menu Framework not installed - crafting/alchemy panel will not be "
						 "available this session.");
			return;
		}

		if (!WorkshopUI::HasRequiredExports()) {
			spdlog::error("UIModule: required Workshop drawing exports are missing from SKSE Menu Framework.");
			return;
		}

		g_window = SKSEMenuFramework::AddWindow(&RenderWindow);
		g_hotkeyListener = SKSEMenuFramework::AddInputEvent(&OnInput);
		g_automatonActivationListener = SKSEMenuFramework::AddEvent(&OnFrameTick, 0.0f);

		// F1 Mod Control Panel entry (player feedback):
		// coexists with the in-panel Settings tab, both read/write the same
		// Core::AppConfig singleton.
		SKSEMenuFramework::SetSection("Dwemer Logistics");
		SKSEMenuFramework::AddSectionItem("Settings", &RenderFrameworkSettings);
		SKSEMenuFramework::AddSectionItem("Containers", &RenderFrameworkContainers);
		SKSEMenuFramework::AddSectionItem("Presets", &RenderFrameworkPresets);

		spdlog::info("UIModule: panel registered (hotkey scan code {:#04x} from config), F1 Mod Control Panel "
					 "entry added.",
			AppConfig::Get().craftingQueue.hotkeyOpenPanel);
	}

	void OnRevert()
	{
		++g_depositEpoch; g_depositBusy = false;
		{ std::scoped_lock lock(g_depositResultMutex); g_depositResult.reset(); }
		if (g_mode == PanelMode::kContainerConfig) DiscardContainerEdits();
		CancelHotkeyCapture();
		g_inputSnapshot = 0;
		// force the next Crafting/
		// Alchemy tab render to rebuild the virtual inventory for real,
		// instead of trusting whatever it looked like before this
		// load/revert. See the comment on this declaration in UIModule.h
		// for cache invalidation details (player
		// screenshots showing the ingredient list still displaying
		// pre-reload contents until "Refresh" was clicked by hand).
		g_virtualInventoryEverRefreshed = false;
		spdlog::info("UIModule: reset virtual inventory refresh flag on revert - next "
					 "Crafting/Alchemy tab render will rebuild for real instead of showing pre-reload state.");
	}
}
