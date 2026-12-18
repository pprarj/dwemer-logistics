// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Awrawra
#include "TestFramework.h"
#include "Engine/ContainerPreset.h"
#include "Engine/ContainerSave.h"
#include "Engine/AmbiguityResolver.h"
#include "Engine/FormListMembership.h"
#include <algorithm>
#include <unordered_map>

using namespace DwemerLogistics::Engine;
namespace
{
	const std::string example = R"(schema = 1
[[containers]]
target = {plugin = "Example.esl", form = 0x812}
name = "Ingredients"
mode = "rules"
priority = 2
router = false
global = true
allow = [{kind = "all", children = [{kind = "keyword", value = "A"}, {kind = "keyword", value = "B"}]}]
exclude = []
)";
	PresetResolution Resolved(const ItemRef& f, PresetFormKind) { return { 0xFE012000u + f.localFormID, "ExampleRef", "" }; }
	MatchRule Keyword(const char* value) { MatchRule r; r.keyword = value; return r; }
}
DL_TEST(Presets_ParseVersionedNestedFileAndStableLightIdentity)
{
	const auto p = ParseContainerPreset(example, "example.toml");
	DL_CHECK(p.error.empty()); DL_CHECK_EQ(p.containers.size(), 1u);
	DL_CHECK_EQ(p.containers[0].target.localFormID, 0x812u);
	DL_CHECK_EQ(StableFormKey(p.containers[0].target), "example.esl:000812");
	DL_CHECK(ValidLocalFormID(0xFFF, true)); DL_CHECK(!ValidLocalFormID(0x1000, true));
	DL_CHECK(!ValidLocalFormID(0xFE012812, false)); DL_CHECK(!ValidLocalFormID(0, false));
}
DL_TEST(Presets_InvalidFilesHaveNoApplication)
{
	for (const auto& [from,to] : std::vector<std::pair<std::string,std::string>>{
		{"schema = 1","schema = 2"}, {"0x812","0xFE012812"}, {"mode = \"rules\"","mode = \"unknown\""},
		{"value = \"A\"","value = \"A AND B\""}, {"router = false","router = 1"}}) {
		auto text = example; text.replace(text.find(from), from.size(), to);
		const auto p = ParseContainerPreset(text, "bad.toml");
		DL_CHECK(!p.error.empty()); DL_CHECK(PlanPreset(p, {}, Resolved, false).configs.empty());
	}
	DL_CHECK(!ParseContainerPreset(example + "unknown = 1\n", "bad.toml").error.empty());
}
DL_TEST(Presets_ConflictsRejectAllOwnersIndependentlyOfOrder)
{
	auto a = ParseContainerPreset(example,"a.toml"), b = ParseContainerPreset(example,"b.toml");
	std::vector<ContainerPreset> files{a,b}; RejectPresetConflicts(files);
	DL_CHECK(!files[0].error.empty()); DL_CHECK(!files[1].error.empty());
	std::reverse(files.begin(),files.end()); RejectPresetConflicts(files);
	DL_CHECK(!files[0].error.empty()); DL_CHECK(!files[1].error.empty());
}
DL_TEST(Presets_SavedManualAndPresetEditsWinUntilExplicitReapply)
{
	const auto p = ParseContainerPreset(example,"a.toml");
	auto initial = PlanPreset(p,{},Resolved,false); DL_CHECK_EQ(initial.configs.size(),1u);
	initial.configs[0].displayName = "My own name"; initial.configs[0].manualOverride = true;
	DL_CHECK(PlanPreset(p,initial.configs,Resolved,false).configs.empty());
	const auto applied = PlanPreset(p,initial.configs,Resolved,true);
	DL_CHECK_EQ(applied.configs[0].displayName,"Ingredients"); DL_CHECK(!applied.configs[0].manualOverride);
	DL_CHECK_EQ(initial.configs[0].displayName,"My own name");
}
DL_TEST(Presets_PartialResolutionNeverProducesPartialMutationPlan)
{
	auto p = ParseContainerPreset(example,"a.toml"); auto next = p.containers[0]; next.target.localFormID++; p.containers.push_back(next);
	const auto plan = PlanPreset(p,{},[](const ItemRef& f,PresetFormKind kind) {
		if (f.localFormID == 0x813) return PresetResolution{0,"","Missing plugin or unresolved reference"};
		return Resolved(f,kind);
	},false);
	DL_CHECK(!plan.error.empty()); DL_CHECK(plan.configs.empty());
}
DL_TEST(Presets_CyclicFallbackAndUnregisteredFallbackAreRejected)
{
	auto p = ParseContainerPreset(example,"a.toml");
	p.containers[0].config.isRouter = true; p.containers[0].fallback = p.containers[0].target;
	DL_CHECK(!PlanPreset(p,{},Resolved,false).error.empty());
	p.containers[0].fallback.localFormID++;
	DL_CHECK(!PlanPreset(p,{},Resolved,false).error.empty());
}
DL_TEST(RuleGroups_MixedAllAnyEmptyAndLegacyOrMatrix)
{
	MatchRule both; both.kind = MatchRule::Kind::All; both.children = {Keyword("A"),Keyword("B")};
	MatchRule alternative; alternative.kind = MatchRule::Kind::Any; alternative.children = {both,Keyword("C")};
	ItemRef item;
	for (unsigned mask=0; mask<8; ++mask) {
		item.keywords.clear(); for (unsigned bit=0; bit<3; ++bit) if (mask & (1<<bit)) item.keywords.push_back(std::string(1,static_cast<char>('A'+bit)));
		DL_CHECK_EQ(alternative.Matches(item), ((mask & 3)==3 || (mask & 4)!=0));
		DL_CHECK_EQ(AnyRuleMatches({Keyword("A"),Keyword("B")},item),(mask & 3)!=0);
	}
	both.children.clear(); DL_CHECK(!both.Matches(item));
	alternative.children.clear(); DL_CHECK(!alternative.Matches(item));
	std::string error; DL_CHECK(!ValidRuleTree({both},error));
}
DL_TEST(FormListRules_UseExplicitMembershipAndBlacklistStillWinsOverBoth)
{
	MatchRule list; list.kind=MatchRule::Kind::FormList; list.formIdentity.formID=10;
	ItemRef item; item.formID=20; item.keywords={"KeywordListedAsAForm"};
	std::vector<unsigned> membership{20};
	const FormListMatcher snapshot=[&](const ItemRef& l,const ItemRef& i) { return l.formID==10 && std::find(membership.begin(),membership.end(),i.formID)!=membership.end(); };
	ContainerConfig c; c.containerFormID=100; c.mode=ContainerMode::Both; c.blacklist={list};
	DL_CHECK(list.Matches(item,snapshot)); DL_CHECK(!list.Matches(item));
	DL_CHECK(!AmbiguityResolver::Resolve(item,{{&c,0,1,true}},snapshot).hasWinner);
	membership.clear(); DL_CHECK(!list.Matches(item,snapshot));
	DL_CHECK(AmbiguityResolver::Resolve(item,{{&c,0,1,true}},snapshot).hasWinner);
	// This checks the pure membership boundary, not BGSListForm engine behavior.
}
DL_TEST(ContainerSave_V4RoundTripAndTruncationAreAtomic)
{
	const auto p = ParseContainerPreset(example,"a.toml");
	const auto c = PlanPreset(p,{},Resolved,false).configs[0];
	const std::vector<SavedContainer> entries{{c.containerFormID,"ExampleRef","Example.esl",c,0x812}};
	const auto bytes = EncodeContainerSave(entries);
	const auto loaded = DecodeContainerSave(bytes,4,[](unsigned n){return n;});
	DL_CHECK(loaded.error.empty()); DL_CHECK_EQ(loaded.entries.size(),1u);
	DL_CHECK_EQ(DescribeContainerConfig(loaded.entries[0].config),DescribeContainerConfig(c));
	DL_CHECK_EQ(loaded.entries[0].localFormID,0x812u);
	for (std::size_t n=0; n<bytes.size(); ++n) {
		const auto broken = DecodeContainerSave(std::span(bytes).first(n),4,[](unsigned id){return id;});
		DL_CHECK(!broken.error.empty()); DL_CHECK(broken.entries.empty());
	}
}
DL_TEST(FormListGraph_NestingCycleMutationAndOverflow)
{
	std::unordered_map<unsigned,std::vector<FormListMember>> graph{{1,{{2,true},{20,false}}},{2,{{1,true},{30,false}}}};
	const auto provider=[&](unsigned id){return graph[id];};
	const auto first=ExpandFormList(1,provider); DL_CHECK(first.complete); DL_CHECK_EQ(first.items.size(),2u);
	graph[2].push_back({40,false});
	const auto next=ExpandFormList(1,provider); DL_CHECK(next.items.contains(40)); DL_CHECK(!first.items.contains(40));
	graph[2].assign(4097,{50,false});
	const auto overflow=ExpandFormList(1,provider); DL_CHECK(!overflow.complete); DL_CHECK(overflow.items.empty());
	graph.clear(); for(unsigned i=1;i<12;++i)graph[i]={{i+1,true}};
	DL_CHECK(!ExpandFormList(1,provider).complete);
}
DL_TEST(FormListUnavailable_DestinationRejectedRegardlessOfNestingOrderAndMode)
{
	MatchRule unknown; unknown.kind=MatchRule::Kind::FormList; unknown.formIdentity.formID=10;
	MatchRule nested; nested.kind=MatchRule::Kind::All; nested.children={Keyword("NeverMatches"),unknown};
	ItemRef item; item.formID=20;
	const FormListMatcher unavailable=[](const ItemRef&,const ItemRef&)->std::optional<bool>{return std::nullopt;};
	ContainerConfig c; c.containerFormID=100; c.rules={Keyword("Anything")};
	for(const auto mode:{ContainerMode::ContentMatch,ContainerMode::RuleBased,ContainerMode::Both}) {
		c.mode=mode;
		for(unsigned order=0;order<2;++order) {
			c.blacklist={nested}; DL_CHECK(!AmbiguityResolver::Resolve(item,{{&c,0,1,true}},unavailable).hasWinner);
			std::reverse(nested.children.begin(),nested.children.end());
		}
	}
	c.blacklist.clear(); c.rules={nested}; c.mode=ContainerMode::Both;
	DL_CHECK(!AmbiguityResolver::Resolve(item,{{&c,0,1,true}},unavailable).hasWinner);
	const FormListMatcher validEmpty=[](const ItemRef&,const ItemRef&)->std::optional<bool>{return false;};
	DL_CHECK(AmbiguityResolver::Resolve(item,{{&c,0,1,true}},validEmpty).hasWinner);
}
DL_TEST(RouterFallback_CatchAllPreservesExclusionAndUnavailableFilterSafety)
{
	ItemRef item; item.formID=20; item.keywords={"Excluded"};
	ContainerConfig fallback; fallback.rules={Keyword("Unmatched")};
	DL_CHECK(AcceptsRouterFallback(fallback,item,{}));
	fallback.blacklist={Keyword("Excluded")}; DL_CHECK(!AcceptsRouterFallback(fallback,item,{}));
	MatchRule list; list.kind=MatchRule::Kind::FormList; list.formIdentity.formID=10;
	fallback.blacklist={list}; DL_CHECK(!AcceptsRouterFallback(fallback,item,{}));
	const FormListMatcher empty=[](const ItemRef&,const ItemRef&)->std::optional<bool>{return false;};
	DL_CHECK(AcceptsRouterFallback(fallback,item,empty));
}
DL_TEST(ContainerSave_LegacyFlatRulesStayOrAndBlacklistPrecedesBoth)
{
	// Literal v3 field order, independent of the v4 writer. The actual captured
	// v3 record is exercised separately; this covers non-default legacy fields.
	std::vector<std::uint8_t> bytes;
	const auto n=[&](unsigned value,unsigned size=4){for(unsigned i=0;i<size;++i)bytes.push_back(static_cast<std::uint8_t>(value>>(8*i)));};
	const auto s=[&](const std::string& text){n(static_cast<unsigned>(text.size()));bytes.insert(bytes.end(),text.begin(),text.end());};
	n(1);n(0xFE003ABC);s("");s("Example.esl");
	n(2);n(static_cast<unsigned>(-7));n(0,1);n(0);s("Legacy");
	n(4);n(1);s("A");n(1);s("B");n(0);n(0x01000800);s("LegacyItem");s("Example.esp");n(2);s("Misc");
	n(1);n(1);s("Blocked");n(1,1);
	const auto read=DecodeContainerSave(bytes,3,[](unsigned id){return id+0x1000;});
	DL_CHECK(read.error.empty()); DL_CHECK_EQ(read.entries.size(),1u);
	const auto& c=read.entries[0].config;
	DL_CHECK_EQ(c.priority,-7);DL_CHECK(c.globallyAvailable);DL_CHECK(c.manualOverride);DL_CHECK(c.presetOrigin.empty());
	DL_CHECK_EQ(read.entries[0].localFormID,0xABCu);DL_CHECK_EQ(c.rules.size(),4u);
	DL_CHECK(c.rules[0].kind==MatchRule::Kind::Keyword && c.rules[1].kind==MatchRule::Kind::Keyword);
	DL_CHECK_EQ(c.rules[2].formIdentity.localFormID,0x800u);
	ItemRef item;item.formID=100;item.formType="Weapon";item.keywords={"A"};
	DL_CHECK(AmbiguityResolver::Resolve(item,{{&c,0,0,false}}).hasWinner);
	item.keywords={"B","Blocked"};DL_CHECK(!AmbiguityResolver::Resolve(item,{{&c,0,1,true}}).hasWinner);
	item.keywords.clear();DL_CHECK(AmbiguityResolver::Resolve(item,{{&c,0,1,true}}).hasWinner);
	DL_CHECK(EncodeContainerSave(DecodeContainerSave(EncodeContainerSave(read.entries),4,[](unsigned id){return id;}).entries)==EncodeContainerSave(read.entries));
}
DL_TEST(StableIdentity_UnresolvedUsesLocalIdAndCaseInsensitivePluginWithoutPrefix)
{
	ItemRef saved; saved.pluginName="EXAMPLE.ESL";saved.localFormID=0x812;
	ItemRef live;live.pluginName="Example.esl";live.localFormID=0x812;live.formID=0xFE123812;
	DL_CHECK(saved==live);DL_CHECK_EQ(StableFormKey(saved),StableFormKey(live));
	live.pluginName="Other.esl";DL_CHECK(!(saved==live));
	live.pluginName="Example.esl";live.localFormID=0x813;DL_CHECK(!(saved==live));
}

// Signatures independently checked against extern/commonlibsse-ng/src/RE/F/FormTypes.cpp.
DL_TEST(FormTypes_RealSignaturesAndLegacyNamesCoverEveryPickerType)
{
 const std::pair<const char*,const char*> types[] = {
  {"Armor","ARMO"},{"Weapon","WEAP"},{"Ammo","AMMO"},{"Ingredient","INGR"},
  {"AlchemyItem","ALCH"},{"Book","BOOK"},{"Misc","MISC"},{"SoulGem","SLGM"},
  {"KeyMaster","KEYM"},{"Scroll","SCRL"},{"Light","LIGH"},{"Apparatus","APPA"}};
 for(const auto& [name,signature]:types) {
  MatchRule r; r.kind=MatchRule::Kind::FormType;
  for(const auto* ruleType:{name,signature}) for(const auto* itemType:{name,signature}) {
   r.formType=ruleType; ItemRef item;item.formType=itemType;DL_CHECK(r.Matches(item));
  }
  r.formType=name;ItemRef other;other.formType=signature==std::string("INGR")?"MISC":"INGR";DL_CHECK(!r.Matches(other));
 }
 MatchRule unknown;unknown.kind=MatchRule::Kind::FormType;unknown.formType="not_a_type";
 ItemRef item;item.formType="INGR";DL_CHECK(!unknown.Matches(item));
 item.formType="another_unknown";DL_CHECK(!unknown.Matches(item));
}
DL_TEST(FormTypes_RealIngredientAllAnyAndExclusionRegression)
{
 ItemRef blue;blue.formID=0x77E1C;blue.formType="INGR";
 ItemRef red;red.formID=0x77E1D;red.formType="INGR";
 ItemRef iron;iron.formID=0x100;iron.formType="MISC";
 MatchRule type;type.kind=MatchRule::Kind::FormType;type.formType="Ingredient";
 MatchRule exact;exact.kind=MatchRule::Kind::FormIdentity;exact.formIdentity=blue;
 MatchRule group;group.kind=MatchRule::Kind::All;group.children={type,exact};
 ContainerConfig c;c.containerFormID=10;c.mode=ContainerMode::RuleBased;c.rules={group};
 const auto accepts=[&](const ItemRef& i){return AmbiguityResolver::Resolve(i,{{&c,0,0,false}}).hasWinner;};
 DL_CHECK(accepts(blue));DL_CHECK(!accepts(red));DL_CHECK(!accepts(iron));
 c.rules[0].kind=MatchRule::Kind::Any;
 DL_CHECK(accepts(blue));DL_CHECK(accepts(red));DL_CHECK(!accepts(iron));
 c.blacklist={type};DL_CHECK(!accepts(blue));DL_CHECK(!accepts(red));
 c.mode=ContainerMode::Both;DL_CHECK(!AmbiguityResolver::Resolve(blue,{{&c,0,1,true}}).hasWinner);
 DL_CHECK(!AcceptsRouterFallback(c,red,{}));
}
DL_TEST(FormTypes_PresetAndCoSaveRetainBothVocabularies)
{
 for(const auto* value:{"Ingredient","INGR"}) {
  auto text=example;const auto a=text.find("allow = "),b=text.find("\nexclude",a);
  text.replace(a,b-a,std::string("allow = [{kind = \"type\", value = \"")+value+"\"}]");
  auto preset=ParseContainerPreset(text,"types.toml");DL_CHECK(preset.error.empty());
  auto plan=PlanPreset(preset,{},Resolved,false);DL_CHECK_EQ(plan.configs.size(),1u);if(plan.configs.empty()) continue;
  ItemRef blue;blue.formID=0x77E1C;blue.formType="INGR";
  DL_CHECK(plan.configs[0].rules[0].Matches(blue));
  SavedContainer saved;saved.formID=20;saved.pluginName="Example.esm";saved.localFormID=20;saved.config=plan.configs[0];
  const auto bytes=EncodeContainerSave({saved});auto decoded=DecodeContainerSave(bytes,4,[](unsigned id){return id;});
  DL_CHECK(decoded.error.empty());DL_CHECK_EQ(decoded.entries[0].config.rules[0].formType,value);
  DL_CHECK(decoded.entries[0].config.rules[0].Matches(blue));
 }
}
