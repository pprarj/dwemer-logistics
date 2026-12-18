# Dwemer Logistics

Automated crafting and container logistics for Skyrim Special Edition and Anniversary Edition.

Author: Awrawra

The Workshop interface uses a charcoal background and brass accents, with grouped controls and scrollable lists. Crafting, alchemy, container rules, automaton actions and Settings keep their contextual access. The window fits the available screen area, and its columns stack at narrower widths.

## What it does

Queue items at a forge, smelter, tanning rack or cooking pot, or queue potions and poisons in the alchemy panel. The panel consumes materials from your inventory and registered containers without moving them into your inventory first. Enchanting and tempering are outside the crafting queue.

Register containers and choose what each one accepts, using its contents or rules for items, keywords and item types. Give each container a name within Dwemer Logistics to identify it in the form and destination picker. Names and rules are kept with your save; the names shown in the world and vanilla menus stay as they are.

Use the proximity deposit hotkey to sort eligible items into nearby registered containers. A container marked Router forwards items deposited directly into it to matching registered destinations. Set the acceptance rules on the destination containers. The fallback receives only items with no match; without one, those items stay in the router.

Three tiers of summoned Dwemer automatons provide storage and remote sorting. The Apprentice spider and Adept sphere have personal compartments. The Expert centurion distributes eligible items to containers marked Available globally. Mark the final destination containers as global and click Apply; the centurion uses their rules and contents to find destinations. A container's Router option controls items deposited directly into it.

## Container presets and filters

Version 1.3.0 adds external container presets, FormList membership filters and visual ALL/ANY groups. In Settings, inspect preset status, configure registered destinations or preview and confirm a reapplication. Saved player settings take precedence over external defaults.

See [the preset schema and examples](PRESETS.txt) for file placement, reference identity, nested filters and the LOTD leather-storage example. Both mode still accepts rule OR existing contents; exclusions take precedence.

## Controls

The default keyboard shortcuts are H to open the panel, I to configure the container under the crosshair, and O to deposit by proximity. Change them in the panel's Settings or its Settings entry in the SKSE Menu Framework Mod Control Panel. Modifier combinations are supported.

Use Close in the header to leave a screen. In a container form, Apply is beside Close and saves your changes; Close discards unapplied changes and closes the panel. Restore default name prepares the container's original name for the next Apply. Crafting and alchemy keep Settings and Refresh in the header, above the scrolling lists.

The panel hotkey also opens Dwemer Logistics from a vanilla crafting station. Shortcuts respect other menus and text fields, including container name entry.

## Requirements

- SKSE64 matching your game runtime.
- Address Library for SKSE Plugins matching your game runtime.
- SKSE Menu Framework and its requirements.

## Installation and updates

Install the archive with your mod manager and enable DwemerLogistics.esl. The archive contains the ESL, the SKSE plugin DLL, its default TOML configuration, license and third-party notice texts, the preset guide, and an inactive LOTD leather-storage example. Launch the game through SKSE.

The container data format changes in 1.3.0. After saving with this version, older DLLs cannot read that container configuration. Keep an earlier game save and its matching SKSE co-save if you intend to downgrade. Preset files and your general DwemerLogistics.toml are separate.

## Compatibility

The DLL targets Skyrim SE/AE, including 1.6.1170 and 1.7.104. VR is unsupported. Crafting overhaul recipes still depend on their requirements and conditions; no new overhaul compatibility is claimed for this update.

## Known issues

Typing in a panel search field can open the menu of the STB Active Effects / STB Widgets mods (part of Oathvein UI) when the typed key is their menu key (END and DEL in some setups). It was seen on 1.6.1170 and it was not stopped by Dwemer Logistics; those mods appear to read the key directly from Windows. The same keys also open their menus while the game console is open, so this is not specific to the Dwemer Logistics search field. If it happens, change the OpenMenu value in STB_ActiveEffects.ini and STB_Widgets.ini.

## Credits

Built with CommonLibSSE-NG (alandtse/CommonLibVR, ng branch) and SKSE Menu Framework.

Source is licensed under GPL-3.0-only. See [LICENSE](LICENSE),
[third-party notices](THIRD-PARTY-NOTICES.md) and [build instructions](DEVELOPMENT.md).
