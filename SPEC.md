# bodyslide-XML-tool — Spec (draft)

Personal tool, never distributed. Reuses BodySlide code (GPL-3.0).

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

## Where it reads and writes

| Location | Access |
|---|---|
| Game folder and everything under it | read only |
| Preset folder picked by the user | read; written only by Rename and Recycle Bin deletes |
| Beside the tool's exe | ini, log |

## 1. Open

- Folder picker (last folder remembered). Parse every `.xml` in it.
- **Valid** = what BodySlide accepts (`PresetCollection::LoadPresetFile`): parses as XML,
  root `<SliderPresets>`, at least one `<Preset>` with a `name` attribute.
  `<SetSlider>` needs `name` and `size`; `value` / 100; `size` = `small` | `big` | `both`.
- Status per file: **OK**, **Empty** (0 bytes or no `<Preset>`; BodySlide empties files
  instead of deleting them), **Invalid** (parse error, shown with the error).
- A file with several `<Preset>` blocks gives one row per block. Rename splits it
  into one file per preset, clones included.
- **Rescan** button re-reads the folder, e.g. after fixing files in another app.

## 2. Body type

- Best guess from the `set` attribute (e.g. contains `UUNP` / `BHUNP` / `UNP` → UNP family,
  `UBE` → UBE, `CBBE` / `3BA` / `3BBB` → CBBE). Anything else → **Unknown**.
- Shown as a label only. Only CBBE-family presets are sorted and renamed.
  Non-CBBE and Unknown presets are left untouched until the user fixes them and rescans.

## 3. Sort

Stock categories only in this version; thresholds not exposed in the UI.

Each preset is built on the target body exactly as BodySlide builds it
(`vertex += diff * value`, `invert` → `1 - value`, missing sliders take the set default
for that weight, zap and UV sliders don't move shape). The weight-0 and weight-100 bodies
are measured separately and averaged.

Measurements (tape-measure girth = convex-hull perimeter of a horizontal cross-section):
bust, waist, hips, thigh, arm. Muscle score from the 9 `Muscle*` sliders, weighted by morph
strength. Exact bands and rules carried over from the previous app's working classifier
(verified by Testing, Set A).

| # | Category | Rule (first match wins) |
|---|---|---|
| 1 | Muscular | muscle ≥ 0.25 |
| 2 | Thick | waist / max(bust, hips) ≥ 0.72 |
| 3 | Petite | bust ≤ 66.0 and hips ≤ 65.5 and thigh ≤ 44.5 |
| 4 | Slim | bust ≤ 69.0 and hips ≤ 67.0 and waist ≤ 44.5 |
| 5 | Buxom | bust − hips ≥ 6.0 |
| 6 | Pear | hips − bust ≥ 3.0 |
| 7 | Voluptuous | bust ≥ 75.0 and hips ≥ 72.0 |
| 8 | Hourglass | waist / hips ≤ 0.67 |
| 9 | Natural | everything else |

- Per-row category override (dropdown). The override wins over the classifier.
- Measurements stay internal; no measurement columns.

## 4. Rename

- Project name entered in the UI, remembered in the ini.
- New name: `<projectname> <category> <NNNN>.xml`, `NNNN` four digits.
- Numbering continues after the highest existing number for that project name and
  category in the folder. Files already named that way are counted and left as they are.
- The `<Preset name="...">` inside the file is changed to match the file name.
- `set=` is never changed in this version.
- Multi-preset files are split: one new file per preset; the original goes to the Recycle Bin.
- Dry-run list first (old → new), then one **Rename** button.
- Byte-faithful edits: only the `name` attribute changes. BOM and line endings stay as authored.
  Split files copy the original's header, BOM and line endings.
- Collision check is case-insensitive. Verify every written file afterwards
  (well-formed, one `<Preset>`, name == file name).
- Log beside the exe (CSV, appended): timestamp, folder, old file, old preset name, new file,
  category, overridden, action (rename / split / delete).

## 5. Preview & delete

- BodySlide's preview code, with **two** views: weight 0 left, weight 100 right.
- The views rotate, pan and zoom together. Mouse controls as BodySlide's preview.
- Textured as in BodySlide: loose file under `Data\` first, then `Data\*.bsa`
  (BodySlide `GameUtil::GetArchiveFiles`).
- Better lighting and shading than BodySlide's preview (modern shaders; the target GPU is fast).
- Body selector (see Body) above the views.
- Preset list instead of BodySlide's Preset dropdown: click or arrow through.
  Filterable by category and status.
- `Del` sends the selected preset's file to the **Recycle Bin**, like a normal app.

## Technical

- C++ / wxWidgets / CMake / vcpkg, the same stack as BodySlide, so its code drops in as is.
- BodySlide source as a git submodule
  (`https://github.com/ousnius/bodyslide-and-outfit-studio`), pinned to a commit.
  Reused: nifly (NIF), FSEngine (`.bsa`), texture loaders, TinyXML-2, `src/render/*`,
  `DiffData`, `SliderSet`, `SliderPresets`, `ConfigurationManager`.
- Single exe, settings in an ini beside it.

## Testing

- **Set A (regression):** the old 390 presets plus the prototype's expected categories,
  copied into `tests\`. Every category must match; girths must be within ±0.1.
- **Set B (robustness):** a fresh dump from the user. Covers parse, Empty/Invalid,
  body-type labels, split, rename, no crashes. The user judges its categories in preview.

## Later / to discuss

- **Very important:** detect duplicate and near-identical presets (e.g. the many almost-identical
  "big boobs with giant ass" presets), to save time culling.
- Multi-select (Ctrl+click) mass delete.
- Per-row Set picker applied at Rename.
- Exposing sort thresholds in the UI.
