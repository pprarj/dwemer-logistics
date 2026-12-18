# Changelog

## v1.3.0

### NEW FEATURES

- External container presets with saved-player precedence, per-file status, configuration access from Settings, and preview/confirmation before reapplication.
- FormList item filters and visual ALL/ANY rule groups. Separate rules remain OR; Both remains rule OR contents, with exclusions first. Destinations with an unavailable list wait until it can be evaluated.

### CHANGES

- Full-width rule workspace with nested group targets and a compact Add form.
- Visible General, Containers and Presets tabs in the panel and separate Settings, Containers and Presets entries in the Mod Control Panel; searchable, sorted destinations with Configure beside the name and bounded scrolling lists.

### FIXES

- Form type rules match native signatures, including Ingredient, while retaining saved and preset type names.
- Remembered unresolved destinations retain their configurations when saved again. Router fallbacks honor exclusions.

### UPDATING

- The new container save format requires an earlier game save and its matching SKSE co-save when downgrading.

## v1.2.0

### CHANGES

- [Panel] Workshop styling brings an opaque charcoal background, brass accents, grouped sections and scrollable lists. Columns stack when the window is narrow. Header buttons stay above the lists and wrap when needed. Use Close to leave a screen; Back buttons have been removed.
- [Crafting] Select a recipe from the searchable list to see its materials, availability and quantity beside the queue. Alchemy keeps its free selection and known-effect filters, with the selected two to four ingredients shown together.
- [Containers] Receiving rules and distribution options have separate sections. Priority and reference details are under Advanced. Apply is highlighted beside Close in the header; Close discards unapplied changes.
- [Settings] Hotkeys, crafting and logistics are grouped. Diagnostics and safety can be expanded when needed. Changes still apply immediately, and Save persists them.

## v1.1.0

### NEW FEATURES

- [Containers] Name each registered container within Dwemer Logistics. Apply saves the name; Restore default name restores the original name on the next Apply. Names in the world and vanilla menus are unchanged.

### FIXES

- [Hotkeys] Dwemer Logistics shortcuts now respect other menus and text input. Opening the panel from a crafting station and rebinding in both Settings entry points remain available.
- [Containers] The bottom Close button closes the panel and discards changes that have not been applied. Back returns to the main view.

### CHANGES

- [Routing] The container form explains that destination rules control routing and that the fallback receives only unmatched items.

## v1.0.0

### NEW FEATURES

- [Compatibility] Works on Skyrim SE/AE 1.7.104 (built against CommonLibSSE-NG 6.7.1). The previous build did not load on 1.7.99 and later.
- [Alchemy] Potions and poisons crafted through the panel now grant Alchemy skill experience, matching the vanilla Alchemy Lab (including the unrounded value the lab uses).
- [Alchemy] Crafting through the panel now counts the vanilla "Potions Mixed" / "Poisons Mixed" statistics and notifies mods that track crafting (for example the Matters series), and shows the usual "item added" message on delivery.
- [Crafting] Weapons and armor crafted at a forge through the panel now count the vanilla "Weapons Made" / "Armor Made" statistics and notify crafting-tracking mods, the same as crafting at the bench.
- [Panel] The crafting recipe list and the alchemy ingredient list now have a search field that filters by name (case-insensitive). The text is cleared when the panel closes, and an ingredient you already ticked stays part of the selection even if the search hides it.

### FIXES

- [Automaton] Fixed the Tier 1/2 automaton compartment losing its items after saving, quitting and loading: the compartment's saved record was being skipped on load, so a new empty compartment was created. The load now reads each saved record once, by type.
- [Alchemy] Fixed a crash on exiting the Alchemy Lab or closing the panel after crafting a potion or poison through the panel, on 1.6.1170 and 1.7.104.
- [Alchemy] Fixed remote alchemy crafting on 1.7.104 consuming ingredients without delivering the potion.
- [Logging] The log file is rotated per session (the last three are kept) and records each consumed and delivered unit, so a crafting problem can be diagnosed from the log.
- [Tomes] Skill tome distribution now resolves its leveled lists by FormID, with the editor ID as a fallback.

### KNOWN ISSUES

- [Panel] Typing in a search field can open the menu of the STB Active Effects / STB Widgets mods (part of Oathvein UI) when the typed key is their menu key (END and DEL in some setups). Dwemer Logistics could not stop it; those mods appear to read the key directly from Windows. The same keys also open their menus while the game console is open, so this is not specific to the Dwemer Logistics search field. If it happens, change the OpenMenu value in STB_ActiveEffects.ini and STB_Widgets.ini.

### NOTES FOR EXISTING SAVES

- No save-specific action needed. Items crafted by the panel before this version are unaffected.
