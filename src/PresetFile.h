#pragma once

#include <string>
#include <map>
#include <vector>

// Byte-faithful work on preset files (CLAUDE.md "Preset file gotchas"): only the intended
// attribute bytes or whole <Preset> blocks change; BOM, line endings and everything else stay as authored.
// No XML is ever re-serialized.

// One <Preset> element as bytes in the file, in file order (comments, CDATA and <? ?> skipped).
struct PresetBlock {
	size_t start = 0;	 // Block start, including spaces/tabs before <Preset on its line
	size_t end = 0;		 // After </Preset> (or />), its trailing spaces/tabs and one line break
	size_t tagStart = 0; // The '<' of <Preset
	bool hasName = false;
	size_t nameStart = 0, nameEnd = 0; // The name value between its quotes
	char quote = '"';
	bool hasSet = false;
	size_t setStart = 0, setEnd = 0; // The set value between its quotes
	char setQuote = '"';
};

// False (with the reason) when the bytes can't be mapped safely, e.g. an unclosed <Preset>.
bool FindPresetBlocks(const std::string& data, std::vector<PresetBlock>& blocks, std::string& error);

// The block's bytes with its name set to `newName` (UTF-8): the value is replaced,
// or ` name="..."` is inserted after <Preset when the block has no name attribute.
std::string BlockWithName(const std::string& data, const PresetBlock& block, const std::string& newName);

// `data` with only that block's name changed.
std::string DataWithName(const std::string& data, const PresetBlock& block, const std::string& newName);

// `data` with only that block's set attribute changed (inserted after <Preset when it has none).
std::string DataWithSet(const std::string& data, const PresetBlock& block, const std::string& newSet);

// A file holding one preset: everything before the first block + this block (renamed) + everything after the last.
std::string SplitFile(const std::string& data, const std::vector<PresetBlock>& blocks, size_t index, const std::string& newName);
// The same, with the block's bytes unchanged (its name stays as authored).
std::string SplitFileAsIs(const std::string& data, const std::vector<PresetBlock>& blocks, size_t index);

// Well-formed, root <SliderPresets>, `count` <Preset> elements; with `names`, the presets' names
// (UTF-8, entities decoded) must be exactly these, in order.
bool VerifyPresetData(const std::string& data, size_t count, const std::vector<std::string>* names, std::string& error);

// Add effective slider values at the end of one preset, preserving its existing bytes.
bool DataWithSliderValues(const std::string& data, size_t presetIndex,
	const std::map<std::string, float>& small, const std::map<std::string, float>& big,
	std::string& result, std::string& error);

size_t CountCR(const std::string& data);

// 8 random hex digits, e.g. "3f9a1c2e".
std::string RandomHex8();

// Files (wide paths)
bool ReadFileBytes(const std::wstring& path, std::string& data);
// Writes a temp file in the same folder, then moves it to `path`. Without `replace`, fails if `path` exists.
bool WriteFileSafely(const std::wstring& path, const std::string& data, bool replace, std::string& error);
bool RecycleFile(const std::wstring& path, std::string& error);
bool RemoveFile(const std::wstring& path, std::string& error); // Permanent; only for a file already copied elsewhere
// Renames, also when only the capitals differ.
bool MoveFileOnly(const std::wstring& from, const std::wstring& to, std::string& error);

// CSV log beside the exe (SPEC.md "4. Rename"): appended, header written once.
struct LogEntry {
	std::string folder, oldFile, oldPresetName, newFile, category;
	bool overridden = false;
	std::string action; // name / rename / split / drop / recycle
};
void AppendLog(const std::wstring& logPath, const std::vector<LogEntry>& entries);
