# Container presets (schema 1)

Place `.toml` files in `Data/SKSE/Plugins/DwemerLogistics/Presets/`. These files
are separate from `DwemerLogistics.toml`. The loader reads immediate children
with the `.toml` extension, in filename order. Limits are 128 files, 1 MiB per
file, 256 targets and 4096 rule nodes per file. Groups support eight levels of
nesting. Saved container data is limited to 4096 entries and 16 MiB.

Each file is one application unit. Every target, rule form and fallback must
resolve and validate before any of its new defaults are applied. All files
declaring the same target are rejected, including duplicate declarations in one
file. Fix errors and choose **Reload preset files** in Settings to reread them.
No file writes to a container's inventory.

Defaults are applied after save restoration and on a new game. Every saved
configuration takes precedence, including player edits and configurations
whose original preset has been removed. Removing a file does not unregister a
container. Settings shows each file's status and saved unresolved destinations;
**Retry pending presets** retries resolution without loading cells. It also
retries remembered save references. Visiting their cell retains the existing
proximity recovery path.

To replace saved settings, choose **Preview reapply**, read the before/after
values, then **Confirm reapply**. **Cancel preview** changes nothing. A change
to the registry or loaded definitions invalidates that preview. Settings lists
registered destinations with **Configure**, including containers reached through
an activator. The container form's **Apply** saves player edits; **Close**
discards its unapplied fields.

## Reference identity

A target is a placed container **reference** (REFR), identified by its defining
plugin filename and local FormID. A container base record (CONT) or activator
base record (ACTI) is rejected. An activator reference is also rejected: find
the real chest it accesses. Files are optional; a missing plugin or unresolved
target leaves the file pending and saved settings intact.

Use `form = 0x812` for local ID `812` in a light plugin, not `FE123812`. Light
IDs must fit `001..FFF`; full-plugin IDs must fit `000001..FFFFFF`. Load-order
prefixes and runtime-created reference IDs are not preset identities. Plugin
names compare without case. Presets never force a cell to load or create a
replacement chest. Their resolution depends on the actual placed references
available in the running game and mod version.

The `global` field opts a destination into the Expert automaton's distribution.
It does not extend the local deposit hotkey, Apprentice/Adept sorting range,
or their compartments. Registering a preset uses the same container-reference
and persistence path as registration under the crosshair.

## File fields

The top-level fields are `schema = 1` and one or more `[[containers]]` tables.
Unknown keys, wrong types and unsupported schemas reject the file.

| Field | Value |
|---|---|
| `target` | `{ plugin = "Plugin.esm", form = 0xLOCAL }`, placed container reference |
| `name` | DL display name, 1..1024 bytes, without control characters |
| `mode` | `"content"`, `"rules"` or `"both"` |
| `priority` | Signed integer; higher wins destination ties |
| `router` | Boolean, forwards direct deposits |
| `fallback` | Optional plugin/local reference table; requires `router = true` |
| `global` | Boolean, opt-in for Tier 3 global distribution |
| `allow` | Array of rule tables, combined as ANY (OR) |
| `exclude` | Array of rule tables, combined as ANY (OR), evaluated first |

All fields except `fallback` are required. A fallback must already be registered
or be included in the same file. Cyclic fallback graphs reject the application.
A router's fallback accepts unmatched items without requiring its allow rules
to match, while still honoring exclusions and unavailable-filter protection.

`content` accepts items already held by the destination. `rules` accepts matches
from `allow`. `both` accepts **rule OR existing contents**: an ALL group does not
restrict the contents branch. Exclusions eliminate the destination in all modes.
An empty allow array accepts nothing in `rules` mode; empty groups are invalid.

## Rules and groups

| `kind` | Other fields | Meaning |
|---|---|---|
| `"keyword"` | `value = "KeywordEditorID"` | One resolved keyword EditorID |
| `"type"` | `value = "Ingredient"` | Inventory form type |
| `"item"` | `form = { plugin = "Plugin.esm", form = 0xLOCAL }` | Specific item/base form |
| `"list"` | Same `form` table, pointing to a FormList | Item/base membership |
| `"all"` | `children = [ ... ]` | Every child must match (AND) |
| `"any"` | `children = [ ... ]` | At least one child must match (OR) |

Types: `Armor`, `Weapon`, `Ammo`, `Ingredient`, `AlchemyItem`, `Book`, `Misc`,
`SoulGem`, `KeyMaster`, `Scroll`, `Light`, `Apparatus`.

For `(keyword A AND keyword B) OR item C`, add an ALL group containing the two
keyword rules, then add the specific item rule alongside that group in the root
allow array. A and B stand for real keyword EditorIDs, and C is a selected item;
typing an expression into the keyword field does not create a group. In the
editor, choose **Add inside this group** before adding its children. **Add to
root instead** returns to the root ANY array. Groups can be switched between
ALL and ANY. The same editor works for exclusions.

FormLists include plugin-defined and script-added members, expanded freshly for
each routing action. Nested lists are followed once each; cycles terminate.
Expansion is limited to depth 8 and 4096 traversed members per root list.
Exceeded limits or unavailable lists make every destination using that list
ineligible for that decision, including router fallback. A valid empty list has
no members. Lists containing keywords match those keyword forms themselves;
they do not test which keywords an inventory item carries.

## LOTD leather-storage example

The optional `LOTD-leather.toml.example` describes the static leather-storage layout in the 6.10.0 package:

- Activator reference `2BAD7D`, in `DBMDGLibrary`, uses
  `ActivateLinkedChestDummyScript` and links to reference `614C07`.
- Destination reference `614C07`, in `DBMQA`, has container base
  `DBM_StorageLeather` (`0B4024`) and the persistent flag.
- `DBM_SortLeathers` (`120EDA`) is the FormList used by that chest's supply script.

All IDs above belong to `LegacyoftheDragonborn.esm`. The example targets the
reference `614C07`, not the base chest or activator. Its list can gain members
through LOTD's own scripts. Check the reference layout when using another LOTD
version. The download places the example in
`SKSE/Plugins/DwemerLogistics/Presets/`; the source repository keeps it under
`config/Presets/`. The `.example` extension keeps this file inactive until you copy it to
the presets folder and rename it with the `.toml` extension.

## Saved data

Versions 1, 2 and 3 of the container co-save record remain readable. Legacy
allow/exclude arrays keep their ANY behavior. Version 4 stores groups, stable
list/item identities, preset origin, player-override state and remembered
unresolved references. It also retains a pending fallback's stable identity.
Skyrim's own inventories are not part of this record.

After saving with 1.3.0, older DLLs cannot read the new container record. Keep
an earlier game save and its matching SKSE co-save if you intend to downgrade.
