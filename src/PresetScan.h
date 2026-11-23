#pragma once

#include <wx/string.h>

#include <string>
#include <vector>

// Open step (SPEC.md "1. Open" and "2. Body type"): reads the preset .xml files of a folder.

enum class PresetStatus { OK, Empty, Invalid };

// None: the row stands for a whole file that has no usable preset (Empty, or Invalid before any <Preset>).
enum class BodyType { None, CBBE, UNP, UBE, Unknown };

// One row of the list: one <Preset> block, or the whole file when it has none to show.
struct PresetRow {
	wxString fileName; // File name only, without the folder
	wxString presetName;
	wxString setName;
	BodyType bodyType = BodyType::None;
	PresetStatus status = PresetStatus::OK;
	wxString details; // Why a row is Empty or Invalid
};

// Best guess from a preset's set attribute, ignoring capitals.
BodyType BodyTypeFromSet(const std::string& set);

const char* BodyTypeLabel(BodyType type);
const char* StatusLabel(PresetStatus status);

// Every .xml file in the folder (not subfolders), sorted by file name, presets in file order.
std::vector<PresetRow> ScanFolder(const wxString& folder);

// The rows of one file.
std::vector<PresetRow> ScanFile(const wxString& folder, const wxString& fileName);
