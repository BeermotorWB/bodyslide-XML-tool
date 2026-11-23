#pragma once

#include "PresetScan.h"

#include <wx/string.h>

#include <string>
#include <vector>

// SPEC.md "4. Rename": <projectname> <category> <NNNN>.xml

enum class RenameAction {
	Rename, // One-preset file renamed, preset name set to the new file name
	Split,	// One preset of a multi-preset file written to its own new file
	Drop,	// Non-CBBE preset of a split file, not kept (the original goes to the Recycle Bin)
	Recycle // The split original, sent to the Recycle Bin
};

const char* RenameActionLabel(RenameAction action);

struct RenameItem {
	RenameAction action = RenameAction::Rename;
	size_t row = 0;		  // Index into the scanned rows (the file's first row for Recycle)
	wxString oldFile;
	wxString presetName;
	wxString newFile;	  // Empty for Drop / Recycle
	wxString category;
	bool byUser = false;
};

struct RenamePlan {
	std::vector<RenameItem> items; // Grouped by old file, in old-file-name order
	std::vector<wxString> problems; // Any problem blocks the whole Rename
	int filesToChange = 0;
};

// Plans the renames for every CBBE preset with a category. Nothing is written.
RenamePlan PlanRename(const wxString& folder, const std::vector<PresetRow>& rows, const wxString& projectName);

struct RenameOutcome {
	int filesWritten = 0;
	int filesRecycled = 0;
	std::vector<wxString> errors; // A file with an error is left as it was
};

// Writes set="<setName>" into the given presets' files (Unknown presets assigned a body), byte-faithful:
// only that attribute changes. Each file is checked against the scan first and verified after.
// Returns one error per file that was left as it was; `written` counts files changed.
std::vector<wxString> WritePresetSets(const wxString& folder, const std::vector<PresetRow>& rows,
									  const std::vector<size_t>& which, const std::string& setName,
									  const std::wstring& logPath, int* written);

// Writes the plan. Each file is checked against the scan first, every written file is
// verified, and every action is logged.
RenameOutcome ApplyRename(const wxString& folder, const RenamePlan& plan, const std::vector<PresetRow>& rows,
						  const std::wstring& logPath);
