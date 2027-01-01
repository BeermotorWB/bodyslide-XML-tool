# bodyslide-XML-tool — Spec (v2.0)

Personal tool, published as an unsupported proof of concept under GPL-3.0. Reuses BodySlide code (GPL-3.0).

## Workflow (authoritative, from the user)

> My goal is to be able to take a pile of presets I downloaded, sort them, rename them,
> then preview them and delete the ones I don't want. I tend to delete the chaff.

1. User unzips a pile of BodySlide preset `.xml` files into a folder.
2. User launches the tool; it asks for the folder to parse.
3. Tool finds the `.xml` files, checks each is a valid BodySlide preset file, and reports
   the body type. Body type is reported only, never judged.
4. Tool sorts the bodies into categories from their slider values.
5. Tool mass-renames the files: `<projectname> <category> <NNNN>.xml`.
6. User previews each body: two 3D panels, weight 0 on the left, weight 100 on the right.
7. Deleting a bad preset from the preview is one keystroke.

## Game data

- First run: file picker for the game executable (`SkyrimSE.exe`). Saved in the ini.
  Changed later in **File → Settings** (game executable and Appearance), so the ini is never hand-edited.
- All paths come from the `Data\` folder beside it. BodySlide folder: `Data\CalienteTools\BodySlide\`.
- Everything under the game folder is **read only**. The tool never writes there.
- If a required file is missing, show which file and where it looked.
  Missing textures are not fatal: preview untextured and say so.

## Body

- Body selector, copied from BodySlide's Outfit/Body selector, listing only the slider sets
  whose `OutputPath` + `OutputFile` is `meshes\actors\character\character assets\femalebody`.
  No outfits.
- Default `CBBE 3BBB Body Amazing` if present, otherwise the first in the list.
  Remembered in the ini.
- The selected set's base mesh and `.osd` morphs are used for both sorting and preview.
  Only the set's biggest shape is measured (e.g. `3BA`, not `3BA_Anus` / `3BA_Vagina`).
- Changing the body sorts every preset again and drops categories set by hand
  (may be reversed in user-acceptance testing).

## Where it reads and writes

| Location | Access |
|---|---|
| Game folder and everything under it | read only |
| Preset folder picked by the user | read; written only by Rename, Recycle Bin deletes, naming nameless presets at Open, Set body, Clean file name, Set preset name to file name and Adjust Save / Save As |
| Beside the tool's exe | ini, log |
| `%TEMP%\bodyslide-XML-tool-res-<hash>\` | the built-in preview shaders, unpacked once per build |

## 1. Open

- Folder picker (last folder remembered). Parse every `.xml` in it.
- Double-click a row on the Presets list (or Enter): its file opens in the program Windows uses for `.xml` files.
- **Filter:** box above the Presets list: shows only rows whose preset name or file name contains the text
  (capitals ignored), applied on Enter (empty + Enter shows all). It only hides rows in that list; Rename,
  Sort rules and the Preview and Duplicates tabs still use every row (Preview has its own Filter box). The status bar says `filter: N of M rows shown`.
- **Valid** = what BodySlide accepts (`PresetCollection::LoadPresetFile`): parses as XML,
  root `<SliderPresets>`, at least one `<Preset>` with a `name` attribute.
  `<SetSlider>` needs `name` and `size`; `value` / 100; `size` = `small` | `big` | `both`.
- Status per file: **OK**, **Empty** (0 bytes or no `<Preset>`; BodySlide empties files
  instead of deleting them), **Invalid** (parse error, shown with the error).
- A file with several `<Preset>` blocks gives one row per block. Rename splits it
  into one file per preset, clones included.
- **Rescan** button re-reads the folder, e.g. after fixing files in another app.
- A `<Preset>` with a missing or blank `name` is never lost: when the file parses, the tool writes
  `name="Untitled Preset <8 random hex digits>"` into it right away (byte-faithful, logged as `name`),
  so it can be sorted, previewed and renamed like any other. Details says "had no name; the tool named it".
  If that write fails, the row is **Invalid** with the reason.

## 2. Body type

- Best guess from the `set` attribute, ignoring capitals; first match wins:
  1. contains `CBBE` or `3BA` → CBBE. Covers sets with other bodies' parts grafted on, e.g.
     `CBBE 3BBB Body Amazing UBE Anus`, `(multi) SE 3BBB Amazing (3BA Body+BHUNP+TBD)`.
  2. contains `UNP` (`UUNP`, `BHUNP`) → UNP. `BHUNP 3BBB` (the first BHUNP release's name) is UNP.
  3. contains `UBE` → UBE.
  4. contains `3BBB` → CBBE.
  5. anything else → **Unknown** (usually an outfit name, saved with an outfit picked in BodySlide).
- Shown as a label only. Only CBBE-family presets are sorted and renamed.
  Non-CBBE and Unknown presets are left untouched until the user fixes them and rescans.
  The Details column says why, e.g. `set "7SeasBlouse" isn't a body name`, `UNP body, not sorted`.
- **Set body** (Unknown presets only): select rows on either tab, right-click → Set body → pick a body
  from the Body list. Writes `set="<body's set name>"` into the file (byte-faithful: only that value
  changes, or the attribute is added), verified and logged (`set: <name>`), then rescans.
  This also clears Multi Body once a file has no Unknown presets left.
- **Multi Body** status: a file holding both CBBE and Unknown presets. Not sorted, left alone by
  Rename until the user fixes `set=` and rescans (Unknown presets are never dropped unless the user says so).

## 3. Sort

Stock categories (names and rule order fixed). The rule numbers can be changed in **Sort rules...** (below).

Each preset is built on the target body exactly as BodySlide builds it
(`vertex += diff * value`, `invert` → `1 - value`, missing sliders take the set default
for that weight, zap and UV sliders don't move shape; toggle and clamp sliders as BodySlide).
The weight-0 and weight-100 bodies are measured separately; each weight's girths are rounded
to 0.01 and muscle to 0.001, then averaged (as the old app).
Sorting runs by itself after Open and Rescan, on all cores, with progress in the status bar.

Measurements (tape-measure girth = convex-hull perimeter of a horizontal cross-section):
bust, waist, hips, thigh, arm. The muscle score uses the morph values applied by the mesh builder
for the 9 `Muscle*` sliders, weighted by morph strength. The measurement bands come from the previous app. Compact build rules take precedence.

| # | Category | Rule (first match wins) |
|---|---|---|
| 1 | Petite | hips ≤ 65.5 and thigh ≤ 44.5, with either bust ≤ 66.0 or waist within the Slim waist limit |
| 2 | Slim | bust ≤ 69.0 and hips ≤ 67.0 and waist ≤ 44.5 |
| 3 | Muscular | muscle ≥ 0.25 |
| 4 | Thick | waist / max(bust, hips) ≥ 0.72 |
| 5 | Buxom | bust − hips ≥ 6.0 |
| 6 | Pear | hips − bust ≥ 3.0 |
| 7 | Voluptuous | bust ≥ 75.0 and hips ≥ 72.0 |
| 8 | Hourglass | waist / hips ≤ 0.67 |
| 9 | Natural | everything else |

- Category override in bulk (a per-row dropdown is too slow on ~900 rows): select rows
  (Ctrl/Shift+click), right-click, pick a category; "Use the sorter's category" undoes it.
  The override wins over the classifier and shows in blue. It survives Rescan while the
  file and preset name stay the same; opening another folder starts fresh.
- Click a column header to sort the list by it (again to reverse); blanks last.
- Measurements stay off the main lists; no measurement columns there.
- **Sort rules...** button (Presets tab, enabled once sorted): a dialog with the 9 rules in their fixed
  order and only their numbers editable; a count per category (`22 -> 31` while editing); every sorted
  CBBE preset with its bust, waist, hips, thigh, arm and muscle values and its category now and with the
  edited numbers (changes marked). If a compact build takes precedence, the matching shape trait
  appears in parentheses. The preset selected on the Presets tab is shown first. **Reset to stock**
  restores the table above. OK saves the numbers in the ini (stock values aren't stored) and works the
  categories out again from the stored measurements, without rebuilding; categories set by hand stay.

## 4. Rename

- Project name box and **Rename…** button above the list; the name is remembered in the ini.
  Rename is disabled while sorting runs.
- New name: `<projectname> <category> <NNNN>.xml`, `NNNN` four digits.
- Numbering continues after the highest existing number for that project name and
  category in the folder, in old-file-name order (A→Z). Files already named that way
  (capitals ignored) are counted and left as they are.
- Only sorted CBBE presets are renamed. Files with an Empty, Invalid or Multi Body row are left alone.
- The `<Preset name="...">` inside the file is changed to match the file name.
- Rename never changes `set=` (only Set body does, see "2. Body type").
- Multi-preset files are split: one new file per CBBE preset; UNP / UBE presets in the same file
  are dropped; the original goes to the Recycle Bin (so dropped presets stay recoverable).
  If any step fails, the new files are taken back and the original stays.
- Dry-run list first (old → new), then one **Rename** button.
- Byte-faithful edits: only the `name` attribute changes. BOM and line endings stay as authored.
  Split files copy the original's header, BOM and line endings.
- Collision check is case-insensitive. Verify every written file afterwards
  (well-formed, one `<Preset>`, name == file name).
- Each file is re-read before writing; if it changed since the scan it's left alone.
- Log beside the exe (`<exe name>-log.csv`, appended): timestamp, folder, old file, old preset name,
  new file, category, overridden, action (name / rename / split / drop / recycle / delete).

## 5. Preview & delete

The window has two tabs. **Presets**: open, sort, remediate (fix or delete non-CBBE presets), rename.
**Preview**: look at the bodies and cull.

- Preview tab: Body selector (see Body; kept in sync with the one on the Presets tab) above
  **two** views, weight 0 left, weight 100 right, made from BodySlide's preview code
  (`GLSurface`, lights and colors from BodySlide's stock `Config.xml`, its shaders).
- The views rotate, pan and zoom together. Mouse controls as BodySlide's preview:
  left drag pans, right drag turns, wheel zooms, middle drag pans (Shift: zooms).
  Both views draw on every camera move without waiting for the screen refresh (swap interval 0),
  so they turn smoothly and in step.
- Every shape of the body set is shown (e.g. `3BA`, `3BA_Anus`, `3BA_Vagina`).
- Textured as in BodySlide: loose file under `Data\` first, then `Data\*.bsa`
  (BodySlide `GameUtil::GetArchiveFiles`). Missing textures: shown untextured, the status bar says which.
- Preset list (Preset, Category) instead of BodySlide's Preset dropdown: click or arrow through.
  Filterable by category. Click a column header to sort by it (again to reverse; blanks last; the selected
  preset stays selected). Lists every OK preset; a non-CBBE preset is shown the BodySlide way
  (sliders the body has take its values, the rest stay at the body's defaults).
- Both lists: select rows (Ctrl/Shift+click), then `Del` or right-click → Delete: their files go to
  the **Recycle Bin** (the whole file if it holds several presets), no prompt; the next row gets
  selected. Every delete is logged (`delete`). The views show the preset last clicked or arrowed to.
- **Filter:** box on the Preview tab, the same as the Presets one: preset name or file name contains the
  text (capitals ignored), applied on Enter (empty + Enter shows all). Works together with the category filter.
- Right-click is the same on every tab: set category, use the sorter's category, Set body, Clean file name,
  Set preset name to file name, Delete.
- BodySlide's shaders are built into the exe and unpacked to `%TEMP%` at start (single exe).
- Lighting: see "Lighting" below.

## 6. Duplicates

A third tab, **Duplicates**, for finding duplicate and near-identical presets (e.g. the many
almost-identical "big boobs with giant ass" presets) and culling them by hand.

- Only sorted CBBE presets are compared. Only the folder the user opened is read; never the game's
  `SliderPresets` unless the user opens that folder.
- Only the **weight 100** bodies are compared; many authors leave weight 0 at zeroed sliders, so it says
  little about a preset. The signals are five relative girth differences and the mean distance between
  matching sampled vertices relative to body height. The displayed gap is in percent.
  Runs on all cores again after each sort, Rescan, delete or a body change.
- **Find:** a choice of two scores; switching regroups at once without comparing again.
  - **Close duplicates** (default): the gap is the largest single signal, so presets that differ only in
    one place (e.g. the bust) are kept apart.
  - **Look-alikes:** the gap is the average of the signals; the largest girth difference is capped at
    the second largest, so presets with the same overall build and one deliberate local difference are
    grouped.
- **How close** slider from "closer" to "looser"; groups update while dragging. Its range is the
  closest 2% of all pairs, measured separately for each Find choice; default 5% of that range. The
  range stays the same after deletes and rescans; it's measured again only for another folder or body.
- A group only holds presets that are all within the limit of each other (no chaining).
- A **tree**: a row per group (`Group 3 - 4 presets, up to 0.12 apart`), its presets under it
  (columns Category, Gap = distance to the group's first preset). All groups start open; folded groups
  stay folded while they exist. Groups in file order of their first preset (a group keeps its place
  when it shrinks); members in file order.
- **Filter:** type part of a preset or file name and press Enter (capitals ignored). A match shows its
  entire duplicate group. Empty + Enter shows all groups. The filter does not change group membership.
- Two views side by side of the clicked preset: weight 0 (left) and weight 100 (right); clicking a
  group row shows its first preset. Cameras move together.
- `Del` and right-click as on the other tabs, on the selected presets only (group rows are ignored).
  After a delete the preset that came after the deleted one is selected.

## 7. Clean names

Two separate right-click items, on every tab. They work on the files of the selected rows only,
no dry run (the user can double-click a file to fix it by hand). Each is logged; a Rescan follows.
Categories set by hand carry over.

- **Clean file name**: renames the file only; its contents are not touched.
  - Brackets and parens removed, words kept: `(SDZ21) Hot Babe Body (Nude)` -> `SDZ21 Hot Babe Body Nude`;
    touching a word they become a space: `Granhadd_3BA#005(Uthgerd)` -> `Granhadd_3BA-005 Uthgerd`.
  - Apostrophes removed, straight and curly: `Dibella's` -> `Dibellas`.
  - `#` -> `-`; `&` -> `and`.
  - Accents dropped: `gravite` from `gravit` + e-acute.
  - Characters Windows doesn't allow (`< > : " / \ | ? *`), control characters, `~ , ! + %` and any
    other symbol or non-Latin character become a space. Kept: letters A-Z, digits, space, `-`, `_`, `.`.
  - Repeated spaces merged; spaces and dots trimmed from both ends.
  - A name that cleans to nothing becomes `Untitled Preset <8 hex>`.
  - If the cleaned name is taken (capitals ignored), ` 2`, ` 3`... is added: `Amani 2.xml`.
  - A name that is already clean is left alone.
- **Set preset name to file name**: the `<Preset name=` of every preset in the file is set from the
  file name. One preset: `Foo`. Several, in file order: `Foo`, `Foo 2`, `Foo 3`. Byte-faithful,
  verified like Rename. The file name is not changed.
- **Marked at Open** (Presets tab). Workflow: fix the file name first, then the preset name.
  - A row whose file name Clean file name would change gets the Duplicates group background shading and
    the Details note `Filename has goofy chars`.
  - A preset name that isn't what Set preset name to file name would give (goofy characters included)
    gets `Preset name differs from file name`.
- **Rename file** (Presets tab only): right-click item (greyed unless exactly one file is selected) or F2.
  The File cell is edited in the row, Wrye Bash style; no slow-click editing. Only the part before `.xml`
  is selected; `.xml` is put back if typed over. Enter or clicking away applies, Esc cancels. A taken name
  (capitals ignored) is refused; anything else Windows refuses shows its error. No other checks: a goofy
  name just gets marked at the next scan. The preset name inside is left alone. Logged (`rename by hand`).
- **Ctrl+A** on the Presets list selects every row shown (filtered rows stay unselected).
- **Split multi-preset file** (right-click, every tab; greyed unless a selected file holds several presets).
  Every row of such a file has the Details note `File holds N presets`.
  - Every preset gets its own file, whatever its body type (the rescan labels it as usual).
  - New file name = the preset name through the Clean file name rules (`Foo (Nude)` -> `Foo Nude.xml`);
    taken names get ` 2`, ` 3`...
  - Each new file is the original's header, the preset's bytes as authored, and the original's tail:
    BOM and line endings kept. The preset name inside is not changed (Set preset name to file name is
    the user's next step).
  - The original goes to the Recycle Bin once every new file is written and checked; if any step fails
    the new files are taken back and the original stays. No dry run. Logged (`split`, `recycle`).
  - Unlike Rename's split, nothing is dropped.

## 8. Undo

- **How:** every action that changes files keeps, in memory, each affected file's bytes before and after
  (a file that didn't exist before or doesn't exist after is recorded as absent). Undo puts the "before"
  state back, Redo the "after" state. One mechanism covers renames, edits, splits and deletes.
  Preset files are a few KB, so even 1000 files is a few MB.
- **One step = one whole action**, e.g. Clean file name on 50 files comes back in one Ctrl+Z.
- **Undoable:** category picks (set category, use the sorter's category); Clean file name, Rename file (F2),
  Set preset name to file name; Set body; Split multi-preset file (new files removed, original back);
  Delete (files back); the project Rename (splits and drops included).
- **Not undoable:** Sort rules changes, body change, the automatic "Untitled Preset" naming at Open.
- **Redo:** Ctrl+Y. Any new action clears the redo list.
- **History** lasts until the tool closes or another folder is opened. No limit on steps.
- **Recycle Bin:** undo of a delete or split writes the files back from memory; it doesn't take them out of
  the Recycle Bin. The copy there stays, harmless.
- **All or nothing:** before undo (or redo) every file is checked against what the action left (or what
  undo left). If any file changed since (edited by hand, deleted, renamed), the whole step is refused and
  the tool says which file. No half undos.
- Restored files get the original bytes exactly (BOM, line endings); Windows gives them a new modified time.
- A rescan follows each undo or redo that changed files; categories set by hand are the step's own.
  Undoing a category pick only refreshes the lists (no file changed).
- **Edit menu:** Undo and Redo items naming the action, e.g. "Undo Clean file name (50 files)", greyed out
  when there's nothing to undo or redo.
- Ctrl+Z and Ctrl+Y work on every tab, but not while typing in a text box (Filter, Project name, in-row
  rename): there they undo the typing as usual.
- Logged: `undo: <action>`, `redo: <action>`.

## Appearance

- Light / dark the same way BodySlide does it (`wxApp::SetAppearance` at start): File → Settings →
  Appearance: System / Light / **Dark** (default), saved in the ini, applied at the next start.
- The app's own colours (Invalid, Multi Body, set by you, duplicate group shading, problems text) have
  a light and a dark version (`src/Theme.*`). The 3D view background is BodySlide's light grey in
  light mode and dark grey in dark mode.

## Lighting

- A **Lighting** dropdown on the Preview and Duplicates tabs (one setting, saved in the ini):
  - **BodySlide**: BodySlide's own `default` shader, unchanged (the default).
  - **Tweaked**: a copy of it with small changes: one more directional light from above and in front of
    the camera, the flat frontal light at 75%, and the skin's `_sk` map (texture slot 2) tinting the light
    that wraps past the shadow edge.
  - **Window**: Tweaked lit by strong sunlight from high on one side (view space, so it stays on the side
    facing the viewer); frontal and ambient light turned down.
- Our shaders live in `res/shaders/` (`bsxt_tweaked.glsl` holds the shared code, the `.frag` files set its
  knobs) and are built into the exe with BodySlide's. They use BodySlide's `default.vert`.
- Tried and dropped (2026-11-23): a from-scratch PBR skin shader after Community Shaders' Advanced Skin,
  raytraced shadows (CPU and Vulkan ray query), spotlight and candle lights. BodySlide's own look with
  small tweaks looked better.

## Technical

- C++ / wxWidgets / CMake / vcpkg, the same stack as BodySlide, so its code drops in as is.
- BodySlide source as a git submodule
  (`https://github.com/ousnius/bodyslide-and-outfit-studio`), pinned to a commit.
  Reused: nifly (NIF), FSEngine (`.bsa`), texture loaders, TinyXML-2, `src/render/*`,
  `DiffData`, `SliderSet`, `SliderPresets`, `ConfigurationManager`.
- Single exe, settings in an ini beside it.

## Testing

- Test data lives in `tests\` and is **never tracked in git** (`tests/`, `testdata/`, `testdataforrename/` are ignored).
- **Set A (regression):** the old 390 presets plus the prototype's expected categories,
  in `tests\setA\`. Girths must be within ±0.1. The report compares categories with the old rules
  so the effects of compact build taking precedence can be reviewed.
  Unknown presets (outfit name in `set=`) are skipped. Run headless:
  `bodyslide-XML-tool.exe --selftest <presets dir> --expected <csv> --report <file>`.
- **Set B (robustness):** a fresh dump from the user, in `tests\setB\`. Covers parse, Empty/Invalid,
  body-type labels, split, rename, no crashes. The user judges its categories in preview.
  Rename runs headless on a **scratch copy** only:
  `bodyslide-XML-tool.exe --renametest <dir> --project <name> --log <csv> --report <file>`.
- **Duplicates** (read only): `bodyslide-XML-tool.exe --dupetest <dir> --report <file>` reports pair
  gaps and group counts at several slider positions, for both Find choices. Add `--dupe-pair-details` for two comparable
  presets to report per-weight girths, the raw weight 100 mesh distance, overall categories and shape traits.
  Add `--dupe-group-slider <0–100>` to list every group and its members at that slider position.

## Later / to discuss

## Adjust preset range

- An **Adjust** tab adjusts one preset's weight range while keeping its proportions.
- **Filter:** type part of a preset or file name and press Enter (capitals ignored). Empty + Enter
  shows all presets.
- The preset list is on the left. Two preview panes show the selected preset: low weight
  (weight 0) on the left and high weight (weight 100) on the right, with synchronized cameras.
- A low-weight control sits above the left preview and a high-weight control above the right;
  each control displays its selected weight value beneath it. Changing a control updates its
  corresponding preview.
- The user chooses the original weight values that become the adjusted preset's weight 0 and
  weight 100. Each control ranges from −100% to 200%; typed values cannot exceed those limits.
  Reversed endpoints are supported.
- The controls adjust the whole preset; individual BodySlide sliders are not shown or edited.
- For a slider unknown to the selected body, interpolate when both endpoint values are present;
  leave the slider unchanged when either endpoint is missing.
- **Save** overwrites the selected preset; **Save As** creates a copy in the open preset folder.
- Save and Save As buttons are at the top and also available from the preset list's right-click menu.
- Delete or the right-click menu sends the selected preset's whole file to the Recycle Bin, with undo,
  then selects the next available preset.
- Unsaved Adjust-tab changes are discarded silently when switching presets, leaving the tab, deleting,
  opening or rescanning a folder, changing the body or settings, or closing the application.
- The game folder remains read only. Combining presets and Split Mix are out of scope.


