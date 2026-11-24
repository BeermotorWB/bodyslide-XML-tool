#pragma once

#include "PresetScan.h"

#include <wx/string.h>

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

// SPEC.md "8. Undo": each step keeps the bytes of every .xml file it changed, before and after, plus the
// categories set by hand before and after. Undo puts "before" back, Redo "after".

// The .xml files of a folder (not subfolders), keyed by lower-case name (Windows names ignore capitals).
struct FolderFile {
	wxString name; // As on disk
	std::uintmax_t size = 0;
	std::int64_t mtime = 0; // Last write time, file-system ticks
	std::string bytes;
};
using FolderSnapshot = std::map<wxString, FolderFile>;

// Reads the folder. Files whose name, size and time match one in `reuse` take its bytes instead of being read.
FolderSnapshot TakeSnapshot(const wxString& folder, const FolderSnapshot* reuse = nullptr);

// One file's state on one side of a step; `exists` false = no such file.
struct FileSide {
	bool exists = false;
	wxString name;
	std::string bytes;
};
struct FileChange {
	wxString key; // Lower-case name
	FileSide before, after;
};

// Category picked by hand, per (file, preset).
using HandCategories = std::map<std::pair<wxString, wxString>, wxString>;
HandCategories HandCategoriesOf(const std::vector<PresetRow>& rows);

struct UndoStep {
	wxString label; // e.g. "Clean file name (50 files)"
	std::vector<FileChange> files;
	HandCategories categoriesBefore, categoriesAfter;
};

// The files that differ between two snapshots (name, bytes, or there on one side only).
std::vector<FileChange> DiffSnapshots(const FolderSnapshot& before, const FolderSnapshot& after);

// Puts the files of a step to one side: `toBefore` true for undo, false for redo. First checks that every file
// is still as the other side left it; if not, nothing is changed and `error` names the file. If a write fails
// part way, the files already changed are put back.
bool ApplyFileSide(const wxString& folder, const std::vector<FileChange>& files, bool toBefore, wxString& error);
