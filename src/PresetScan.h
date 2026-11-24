#pragma once

#include <wx/string.h>

#include <map>
#include <string>
#include <vector>

// Open step (SPEC.md "1. Open" and "2. Body type"): reads the preset .xml files of a folder.

// MultiBody: a file holding CBBE and Unknown presets; left alone until the user fixes set= and rescans.
enum class PresetStatus { OK, Empty, Invalid, MultiBody };

// None: the row stands for a whole file that has no usable preset (Empty, or Invalid before any <Preset>).
enum class BodyType { None, CBBE, UNP, UBE, Unknown };

// One row of the list: one <Preset> block, or the whole file when it has none to show.
struct PresetRow {
	wxString fileName; // File name only, without the folder
	int presetIndex = -1; // Position of the <Preset> in the file; -1 for a whole-file row
	int presetsInFile = 0;
	wxString presetName;
	wxString setName;
	BodyType bodyType = BodyType::None;
	PresetStatus status = PresetStatus::OK;
	wxString details; // Why a row is Empty or Invalid

	// SPEC.md "7. Clean names", set by MarkNames (CleanNames.h)
	bool goofyName = false;			// Clean file name would change the file name
	bool presetNameDiffers = false; // Not what Set preset name to file name would make it

	// Slider values as BodySlide reads them: value / 100, for weight 0 (small) and weight 100 (big).
	// A slider missing here takes the slider set's default when the body is built.
	std::map<std::string, float> small, big;

	// Sort (Milestone 2)
	wxString category;		  // Shown category; empty when the row isn't sorted
	wxString sorterCategory;  // What the sorter said
	bool categorySetByUser = false; // Category picked by hand, wins over the sorter

	// What the sorter measured (weight 0 and 100 averaged), for the Sort rules dialog.
	struct Measurements {
		bool measured = false;
		double bust = 0, waist = 0, hips = 0, thigh = 0, arm = 0, muscle = 0;
	} measurements;
};

// Best guess from a preset's set attribute, ignoring capitals.
BodyType BodyTypeFromSet(const std::string& set);

const char* BodyTypeLabel(BodyType type);
const char* StatusLabel(PresetStatus status);

// Every .xml file in the folder (not subfolders), sorted by file name, presets in file order.
// With `logPath`, a preset with a missing or blank name gets "Untitled Preset <8 hex digits>"
// written into its file right away (SPEC.md "1. Open"), logged there. Without it nothing is written.
std::vector<PresetRow> ScanFolder(const wxString& folder, const std::wstring& logPath = std::wstring());

// The rows of one file.
std::vector<PresetRow> ScanFile(const wxString& folder, const wxString& fileName, const std::wstring& logPath = std::wstring());
