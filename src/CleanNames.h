#pragma once

#include "PresetScan.h"

#include <wx/string.h>

#include <map>
#include <string>
#include <utility>
#include <vector>

// SPEC.md "7. Clean names": two right-click items, each on the files of the selected rows only.

// The cleaned file name stem (no extension): brackets and junk become spaces, apostrophes go,
// '#' -> '-', '&' -> "and", accents dropped, spaces merged, spaces and dots trimmed.
// Empty when nothing is left.
wxString CleanStem(const wxString& stem);

// Sets goofyName and presetNameDiffers on every row.
void MarkNames(std::vector<PresetRow>& rows);

// The name "Set preset name to file name" gives the preset at `presetIndex`: "Foo", "Foo 2", "Foo 3"...
wxString PresetNameFromFile(const wxString& fileName, int presetIndex);

struct CleanOutcome {
	int changed = 0;					   // Files renamed or written
	std::vector<wxString> errors;		   // A file with an error is left as it was
	std::map<wxString, wxString> newFile;  // Old file name -> new file name (Clean file name)
	// (file, old preset name) -> new preset name (Set preset name to file name)
	std::map<std::pair<wxString, wxString>, wxString> newPreset;
	// (old file, preset index) -> the new file holding that preset (Split multi-preset file)
	std::map<std::pair<wxString, int>, wxString> splitTo;
};

// Renames the files of the given rows to their cleaned names. File contents are not touched.
CleanOutcome CleanFileNames(const wxString& folder, const std::vector<PresetRow>& rows, const std::vector<size_t>& which,
							const std::wstring& logPath);

// Split multi-preset file: every preset of each selected file with several gets its own file, named after the
// preset through CleanStem (taken names get " 2", " 3"...). Header, BOM, line endings and the preset's bytes
// are copied as they are. The original goes to the Recycle Bin once all new files are written and checked;
// if anything fails the new files are taken back and the original stays.
CleanOutcome SplitPresetFiles(const wxString& folder, const std::vector<PresetRow>& rows, const std::vector<size_t>& which,
							  const std::wstring& logPath);

// Sets the name of every preset in the files of the given rows from the file name:
// "Foo", then "Foo 2", "Foo 3"... in file order. Byte-faithful; checked against the scan first, verified after.
CleanOutcome SetPresetNamesFromFile(const wxString& folder, const std::vector<PresetRow>& rows,
									const std::vector<size_t>& which, const std::wstring& logPath);
