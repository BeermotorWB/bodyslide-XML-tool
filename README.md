# bodyslide-XML-tool

A Windows tool for working through a pile of downloaded BodySlide preset `.xml` files: sort them,
rename them, preview them and delete the unwanted ones.

## Project status

This project is a proof of concept developed for personal use. It is provided as is, without warranty
or support. Bug reports and feature requests are not accepted. Further development may occur at the
author's discretion, with no set schedule or roadmap.

The source code is licensed under the GNU General Public License, version 3. Anyone may fork, modify
and redistribute it under the terms of that license.

## Features

- **Sort:** builds each CBBE/3BA preset on the selected body, measures it and assigns a category such
  as Petite, Slim, Muscular, Buxom or Pear. The rules can be edited.
- **Rename:** mass-renames files to `<project> <category> <number>.xml` and cleans up junk names.
- **Preview:** shows the body in 3D at weight 0 and weight 100, with one key to delete.
- **Duplicates:** groups copies and look-alikes by comparing the bodies at weight 100.
- **Adjust:** changes a preset's weight range while keeping its proportions.
- **Undo / redo** for file changes.

## Before use

- **Work on a copy of the presets.** The tool renames, edits and deletes files in the folder that is
  opened. Deleted files go to the Recycle Bin.
- The tool does not write to the game folder unless the opened preset folder is inside it.
- Only CBBE/3BA presets are sorted and compared. UNP and UBE presets are only identified.
- Categories and duplicate matches are estimates. Check the preview before deleting anything.

## Games

Built and tested with Skyrim Special Edition. Skyrim VR and the original Skyrim are recognized but
untested.

Fallout 4 presets use nearly the same file format, so this could be a good starting point for a
Fallout 4 version. It does not work there yet: the body location, measurement heights and texture
handling are still Skyrim-specific. Forks are welcome.

## Requirements

- 64-bit Windows
- A supported game (see above)
- BodySlide and a CBBE/3BA body, installed in the game's `Data` folder

On first run, select the game's `.exe`, such as `SkyrimSE.exe`. Settings are saved in an `.ini` file
beside the tool.

## Building

Visual Studio 2026 with the C++ tools, PowerShell 7 and Git are required.

```
git clone --recurse-submodules https://github.com/BeermotorWB/bodyslide-XML-tool.git
cd bodyslide-XML-tool
pwsh -NoProfile -File .\scripts\Build-Clean.ps1
```

The script compiles all dependencies from source, which needs about 7 GB of disk space, and scans the
finished program with Microsoft Defender. `SPEC.md` describes how the tool works in detail.

## License and credits

GPL-3.0; see `LICENSE`. Built on the source code of
[BodySlide and Outfit Studio](https://github.com/ousnius/bodyslide-and-outfit-studio) by ousnius and
contributors. This project is not affiliated with or endorsed by them.
