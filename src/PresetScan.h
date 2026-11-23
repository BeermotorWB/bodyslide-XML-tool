#pragma once

#include <wx/string.h>

#include <map>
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

	// Slider values as BodySlide reads them: value / 100, for weight 0 (small) and weight 100 (big).
	// A slider missing here takes the slider set's default when the body is built.
	std::map<std::string, float> small, big;

	// Sort (Milestone 2)
	wxString category;		  // Shown category; empty when the row isn't sorted
	wxString sorterCategory;  // What the sorter said
	bool categorySetByUser = false; // Category picked by hand, wins over the sorter
};

// Best guess from a preset's set attribute, ignoring capitals.
BodyType BodyTypeFromSet(const std::string& set);

const char* BodyTypeLabel(BodyType type);
const char* StatusLabel(PresetStatus status);

// Every .xml file in the folder (not subfolders), sorted by file name, presets in file order.
std::vector<PresetRow> ScanFolder(const wxString& folder);

// The rows of one file.
std::vector<PresetRow> ScanFile(const wxString& folder, const wxString& fileName);
