#include "PresetScan.h"

#include "PresetFile.h"
#include "tinyxml2.h"

#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/strconv.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace {

// Text from a preset file. tinyxml2 hands back the file's bytes as they are; most are UTF-8,
// but presets saved by hand in other editors are often Windows-1252.
wxString FromFileText(const char* text) {
	if (!text || !*text)
		return wxString();
	wxString s = wxString::FromUTF8(text);
	if (s.empty())
		s = wxString(text, wxCSConv(wxFONTENCODING_CP1252));
	return s;
}

// "XML_ERROR_MISMATCHED_ELEMENT" -> "mismatched element"
wxString ReadableError(const tinyxml2::XMLDocument& doc) {
	wxString name = doc.ErrorName();
	wxString rest;
	if (name.StartsWith("XML_ERROR_", &rest) || name.StartsWith("XML_", &rest))
		name = rest;
	name.Replace("_", " ");
	name.MakeLower();
	if (doc.ErrorLineNum() > 0)
		return wxString::Format("line %d: %s", doc.ErrorLineNum(), name);
	return name;
}

PresetRow FileRow(const wxString& fileName, PresetStatus status, const wxString& details) {
	PresetRow row;
	row.fileName = fileName;
	row.status = status;
	row.details = details;
	return row;
}

bool IsBlank(const char* text) {
	if (!text)
		return true;
	for (; *text; ++text)
		if (!std::isspace(static_cast<unsigned char>(*text)))
			return false;
	return true;
}

} // namespace

BodyType BodyTypeFromSet(const std::string& set) {
	std::string upper;
	upper.reserve(set.size());
	for (char c : set)
		upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));

	auto has = [&upper](const char* part) { return upper.find(part) != std::string::npos; };

	// A set that names a CBBE body is CBBE, even with other bodies' parts grafted on
	// ("CBBE 3BBB Body Amazing UBE Anus", "(multi) SE 3BBB Amazing (3BA Body+BHUNP+TBD)").
	if (has("CBBE") || has("3BA"))
		return BodyType::CBBE;
	// Before 3BBB: the original BHUNP release was named "BHUNP 3BBB".
	if (has("UNP")) // UNP, UUNP, BHUNP
		return BodyType::UNP;
	if (has("UBE"))
		return BodyType::UBE;
	if (has("3BBB"))
		return BodyType::CBBE;
	return BodyType::Unknown;
}

const char* BodyTypeLabel(BodyType type) {
	switch (type) {
		case BodyType::CBBE: return "CBBE";
		case BodyType::UNP: return "UNP";
		case BodyType::UBE: return "UBE";
		case BodyType::Unknown: return "Unknown";
		default: return "";
	}
}

const char* StatusLabel(PresetStatus status) {
	switch (status) {
		case PresetStatus::OK: return "OK";
		case PresetStatus::Empty: return "Empty";
		case PresetStatus::MultiBody: return "Multi Body";
		default: return "Invalid";
	}
}

// Gives every nameless preset of the file "Untitled Preset <8 hex digits>", written in place.
// Byte-faithful: only the name value changes (or a name attribute is inserted after <Preset).
static bool NameUntitledPresets(const std::wstring& path, std::string& data, const std::vector<size_t>& nameless,
								std::vector<std::string>& newNames, std::string& error) {
	std::vector<PresetBlock> blocks;
	if (!FindPresetBlocks(data, blocks, error))
		return false;

	tinyxml2::XMLDocument doc;
	doc.Parse(data.data(), data.size());
	std::vector<std::string> names;
	for (const tinyxml2::XMLElement* p = doc.FirstChildElement("SliderPresets")->FirstChildElement("Preset"); p;
		 p = p->NextSiblingElement("Preset"))
		names.push_back(p->Attribute("name") ? p->Attribute("name") : "");
	if (blocks.size() != names.size()) {
		error = "the <Preset> blocks can't be matched up safely";
		return false;
	}

	std::string fixed = data;
	newNames.clear();
	// Last block first, so earlier offsets stay valid.
	for (auto it = nameless.rbegin(); it != nameless.rend(); ++it) {
		const std::string name = "Untitled Preset " + RandomHex8();
		fixed = DataWithName(fixed, blocks[*it], name);
		names[*it] = name;
		newNames.insert(newNames.begin(), name);
	}

	if (!VerifyPresetData(fixed, names.size(), &names, error))
		return false;
	if (CountCR(fixed) != CountCR(data)) {
		error = "line endings would change";
		return false;
	}
	if (!WriteFileSafely(path, fixed, true, error))
		return false;
	data = std::move(fixed);
	return true;
}

std::vector<PresetRow> ScanFile(const wxString& folder, const wxString& fileName, const std::wstring& logPath) {
	std::vector<PresetRow> rows;
	const std::wstring path = wxFileName(folder, fileName).GetFullPath().ToStdWstring();

	std::string data;
	if (!ReadFileBytes(path, data)) {
		rows.push_back(FileRow(fileName, PresetStatus::Invalid, "can't open the file"));
		return rows;
	}

	// BodySlide empties preset files instead of deleting them.
	if (data.empty()) {
		rows.push_back(FileRow(fileName, PresetStatus::Empty, "0 bytes"));
		return rows;
	}

	// Same checks as BodySlide's PresetCollection::LoadPresetFile.
	tinyxml2::XMLDocument doc;
	if (doc.Parse(data.data(), data.size()) != tinyxml2::XML_SUCCESS) {
		if (doc.ErrorID() == tinyxml2::XML_ERROR_EMPTY_DOCUMENT)
			rows.push_back(FileRow(fileName, PresetStatus::Empty, "no content"));
		else
			rows.push_back(FileRow(fileName, PresetStatus::Invalid, ReadableError(doc)));
		return rows;
	}

	const tinyxml2::XMLElement* root = doc.FirstChildElement("SliderPresets");
	if (!root) {
		const tinyxml2::XMLElement* top = doc.RootElement();
		wxString details = "not a BodySlide preset file";
		if (top)
			details += wxString::Format(" (top tag is <%s>, not <SliderPresets>)", FromFileText(top->Name()));
		rows.push_back(FileRow(fileName, PresetStatus::Invalid, details));
		return rows;
	}

	// Nameless presets get a name written in right away, so they can be looked at (SPEC.md "1. Open").
	std::vector<size_t> nameless;
	{
		size_t index = 0;
		for (const tinyxml2::XMLElement* p = root->FirstChildElement("Preset"); p; p = p->NextSiblingElement("Preset"), index++)
			if (IsBlank(p->Attribute("name")))
				nameless.push_back(index);
	}
	std::set<size_t> named;
	wxString nameError;
	if (!nameless.empty() && !logPath.empty()) {
		std::vector<std::string> newNames;
		std::string error;
		if (NameUntitledPresets(path, data, nameless, newNames, error)) {
			named.insert(nameless.begin(), nameless.end());
			doc.Parse(data.data(), data.size());
			root = doc.FirstChildElement("SliderPresets");
			std::vector<LogEntry> log;
			for (const std::string& n : newNames)
				log.push_back({std::string(folder.ToUTF8()), std::string(fileName.ToUTF8()), "", std::string(fileName.ToUTF8()), "",
							   false, "name: " + n});
			AppendLog(logPath, log);
		}
		else
			nameError = wxString::FromUTF8(error);
	}

	int index = 0;
	for (const tinyxml2::XMLElement* preset = root->FirstChildElement("Preset"); preset;
		 preset = preset->NextSiblingElement("Preset"), index++) {
		PresetRow row;
		row.fileName = fileName;
		row.presetIndex = index;
		row.setName = FromFileText(preset->Attribute("set"));
		row.bodyType = BodyTypeFromSet(preset->Attribute("set") ? preset->Attribute("set") : "");

		const char* name = preset->Attribute("name");
		if (IsBlank(name)) {
			row.status = PresetStatus::Invalid;
			row.details = "preset has no name";
			if (!nameError.empty())
				row.details += " (couldn't add one: " + nameError + ")";
		}
		else {
			row.presetName = FromFileText(name);
			// Why an OK preset won't be sorted (only CBBE presets are).
			if (named.count(static_cast<size_t>(index)))
				row.details = "had no name; the tool named it";
			else if (row.bodyType == BodyType::Unknown)
				row.details = row.setName.empty() ? wxString("no set= in the preset")
												  : wxString::Format("set \"%s\" isn't a body name", row.setName);
			else if (row.bodyType != BodyType::CBBE)
				row.details = wxString::Format("%s body, not sorted", BodyTypeLabel(row.bodyType));
		}

		// As PresetCollection::LoadPresetFile: name and size required, value / 100, a later entry wins.
		for (const tinyxml2::XMLElement* slider = preset->FirstChildElement("SetSlider"); slider;
			 slider = slider->NextSiblingElement("SetSlider")) {
			const char* sliderName = slider->Attribute("name");
			const char* size = slider->Attribute("size");
			if (!sliderName || !size)
				continue;
			const float value = slider->FloatAttribute("value") / 100.0f;
			const std::string applyTo = size;
			if (applyTo == "small" || applyTo == "both")
				row.small[sliderName] = value;
			if (applyTo == "big" || applyTo == "both")
				row.big[sliderName] = value;
		}
		rows.push_back(row);
	}

	if (rows.empty()) {
		rows.push_back(FileRow(fileName, PresetStatus::Empty, "no <Preset> in the file"));
		return rows;
	}

	for (PresetRow& row : rows)
		row.presetsInFile = static_cast<int>(rows.size());

	// CBBE mixed with Unknown: left alone until the user fixes set= (SPEC.md "4. Rename").
	bool hasCBBE = false, hasUnknown = false;
	for (const PresetRow& row : rows) {
		hasCBBE |= row.status == PresetStatus::OK && row.bodyType == BodyType::CBBE;
		hasUnknown |= row.status == PresetStatus::OK && row.bodyType == BodyType::Unknown;
	}
	if (hasCBBE && hasUnknown)
		for (PresetRow& row : rows)
			if (row.status == PresetStatus::OK) {
				row.status = PresetStatus::MultiBody;
				row.details = "file mixes CBBE and Unknown presets; fix set= and Rescan";
			}
	return rows;
}

std::vector<PresetRow> ScanFolder(const wxString& folder, const std::wstring& logPath) {
	std::vector<wxString> names;
	wxDir dir(folder);
	if (dir.IsOpened()) {
		wxString name;
		// All files, then the extension test, so ".XML" counts too.
		for (bool more = dir.GetFirst(&name, wxEmptyString, wxDIR_FILES); more; more = dir.GetNext(&name))
			if (wxFileName(name).GetExt().IsSameAs("xml", false))
				names.push_back(name);
	}
	std::sort(names.begin(), names.end(), [](const wxString& a, const wxString& b) { return a.CmpNoCase(b) < 0; });

	std::vector<PresetRow> rows;
	for (const wxString& name : names) {
		std::vector<PresetRow> fileRows = ScanFile(folder, name, logPath);
		rows.insert(rows.end(), fileRows.begin(), fileRows.end());
	}
	return rows;
}
