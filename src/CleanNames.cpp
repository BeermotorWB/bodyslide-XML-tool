#include "CleanNames.h"

#include "PresetFile.h"

#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/msw/wrapwin.h>

#include <algorithm>
#include <map>
#include <set>

namespace {

std::string U8(const wxString& s) {
	return std::string(s.ToUTF8());
}

std::wstring PathOf(const wxString& folder, const wxString& file) {
	return wxFileName(folder, file).GetFullPath().ToStdWstring();
}

// Canonical decomposition, so an accented letter becomes the letter plus a combining mark.
std::wstring Decompose(const std::wstring& in) {
	if (in.empty())
		return in;
	int size = NormalizeString(NormalizationD, in.c_str(), static_cast<int>(in.size()), nullptr, 0);
	for (int tries = 0; size > 0 && tries < 4; tries++) {
		std::wstring out(static_cast<size_t>(size), L'\0');
		const int got = NormalizeString(NormalizationD, in.c_str(), static_cast<int>(in.size()), out.data(), size);
		if (got > 0) {
			out.resize(static_cast<size_t>(got));
			return out;
		}
		if (GetLastError() != ERROR_INSUFFICIENT_BUFFER)
			break;
		size = -got;
	}
	return in; // Accented letters then just become spaces below
}

bool IsCombiningMark(wchar_t c) {
	return (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF) ||
		   (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE20 && c <= 0xFE2F);
}

bool IsApostrophe(wchar_t c) {
	return c == L'\'' || c == L'`' || c == 0x00B4 || c == 0x2018 || c == 0x2019 || c == 0x201B || c == 0x02BC ||
		   c == 0x2032;
}

// CON, PRN, AUX, NUL, COM1-9, LPT1-9: Windows device names, not usable as file names.
bool IsReservedName(const wxString& stem) {
	const wxString s = stem.Upper();
	if (s == "CON" || s == "PRN" || s == "AUX" || s == "NUL")
		return true;
	return s.Length() == 4 && (s.StartsWith("COM") || s.StartsWith("LPT")) && s[3] >= '1' && s[3] <= '9';
}

std::set<wxString> FilesLower(const wxString& folder) {
	std::set<wxString> out;
	wxDir dir(folder);
	if (!dir.IsOpened())
		return out;
	wxString name;
	for (bool more = dir.GetFirst(&name, wxEmptyString, wxDIR_FILES | wxDIR_HIDDEN); more; more = dir.GetNext(&name))
		out.insert(name.Lower());
	return out;
}

// The distinct files of the given rows, in row order.
std::vector<wxString> FilesOf(const std::vector<PresetRow>& rows, const std::vector<size_t>& which) {
	std::vector<wxString> files;
	std::set<wxString> seen;
	std::vector<size_t> sorted = which;
	std::sort(sorted.begin(), sorted.end());
	for (size_t index : sorted)
		if (index < rows.size() && seen.insert(rows[index].fileName).second)
			files.push_back(rows[index].fileName);
	return files;
}

} // namespace

wxString CleanStem(const wxString& stem) {
	const std::wstring in = Decompose(stem.ToStdWstring());
	std::wstring out;
	for (wchar_t c : in) {
		if (IsCombiningMark(c) || IsApostrophe(c))
			continue;
		if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_' ||
			c == L'.')
			out += c;
		else if (c == L'#')
			out += L'-';
		else if (c == L'&')
			out += L" and ";
		else
			out += L' '; // Brackets, parens, characters Windows doesn't allow, other symbols, non-Latin
	}

	// Merge spaces; trim spaces and dots from both ends.
	std::wstring merged;
	for (wchar_t c : out)
		if (c != L' ' || (!merged.empty() && merged.back() != L' '))
			merged += c;
	const size_t first = merged.find_first_not_of(L" .");
	if (first == std::wstring::npos)
		return wxString();
	const size_t last = merged.find_last_not_of(L" .");
	return wxString(merged.substr(first, last - first + 1));
}

wxString PresetNameFromFile(const wxString& fileName, int presetIndex) {
	const wxString stem = wxFileName(fileName).GetName();
	return presetIndex <= 0 ? stem : wxString::Format("%s %d", stem, presetIndex + 1);
}

void MarkNames(std::vector<PresetRow>& rows) {
	std::map<wxString, bool> fileGoofy;
	for (PresetRow& row : rows) {
		auto it = fileGoofy.find(row.fileName);
		if (it == fileGoofy.end()) {
			const wxString stem = wxFileName(row.fileName).GetName();
			it = fileGoofy.emplace(row.fileName, CleanStem(stem) != stem).first;
		}
		// File name first, then the preset name (which then just has to match it).
		row.goofyName = it->second;
		row.presetNameDiffers = row.presetIndex >= 0 && row.presetName != PresetNameFromFile(row.fileName, row.presetIndex);
	}
}

CleanOutcome CleanFileNames(const wxString& folder, const std::vector<PresetRow>& rows, const std::vector<size_t>& which,
							const std::wstring& logPath) {
	CleanOutcome outcome;
	const std::string folderU8 = U8(folder);
	std::set<wxString> taken = FilesLower(folder);

	for (const wxString& file : FilesOf(rows, which)) {
		const wxFileName fn(file);
		const wxString ext = fn.GetExt();
		wxString stem = CleanStem(fn.GetName());
		if (stem == fn.GetName())
			continue; // Already clean
		if (stem.empty())
			stem = "Untitled Preset " + wxString::FromUTF8(RandomHex8());

		// Free name: the file's own (only capitals differ) or not taken; else " 2", " 3"...
		const wxString self = file.Lower();
		auto fullName = [&](const wxString& s) { return ext.empty() ? s : s + "." + ext; };
		auto isFree = [&](const wxString& s) {
			const wxString lower = fullName(s).Lower();
			return !IsReservedName(s) && (lower == self || !taken.count(lower));
		};
		wxString newStem = stem;
		for (int n = 2; !isFree(newStem); n++)
			newStem = wxString::Format("%s %d", stem, n);
		const wxString newFile = fullName(newStem);

		std::string error;
		if (!wxFileName::FileExists(wxFileName(folder, file).GetFullPath())) {
			outcome.errors.push_back(file + ": not found; Rescan and try again");
			continue;
		}
		if (!MoveFileOnly(PathOf(folder, file), PathOf(folder, newFile), error)) {
			outcome.errors.push_back(file + ": " + wxString::FromUTF8(error));
			continue;
		}
		taken.erase(self);
		taken.insert(newFile.Lower());
		outcome.newFile[file] = newFile;
		outcome.changed++;

		std::vector<LogEntry> log;
		for (const PresetRow& row : rows)
			if (row.fileName == file)
				log.push_back({folderU8, U8(file), U8(row.presetName), U8(newFile), U8(row.category), row.categorySetByUser,
							   "clean"});
		AppendLog(logPath, log);
	}
	return outcome;
}

CleanOutcome SplitPresetFiles(const wxString& folder, const std::vector<PresetRow>& rows, const std::vector<size_t>& which,
							  const std::wstring& logPath) {
	CleanOutcome outcome;
	const std::string folderU8 = U8(folder);
	std::set<wxString> taken = FilesLower(folder);

	for (const wxString& file : FilesOf(rows, which)) {
		auto fail = [&](const wxString& why) { outcome.errors.push_back(file + ": " + why); };
		const std::wstring path = PathOf(folder, file);

		std::vector<const PresetRow*> scanned;
		bool wholeFile = false;
		for (const PresetRow& r : rows)
			if (r.fileName == file) {
				scanned.push_back(&r);
				wholeFile |= r.presetIndex < 0;
			}
		if (scanned.size() < 2)
			continue; // One preset: nothing to split
		if (wholeFile) {
			fail("can't be split (not a valid preset file)");
			continue;
		}

		// The file must still be what was scanned.
		const std::vector<PresetRow> now = ScanFile(folder, file);
		bool same = now.size() == scanned.size();
		for (size_t i = 0; same && i < now.size(); i++)
			same = now[i].presetName == scanned[i]->presetName;
		if (!same) {
			fail("changed since the scan; Rescan and try again");
			continue;
		}
		std::string data, error;
		std::vector<PresetBlock> blocks;
		if (!ReadFileBytes(path, data)) {
			fail("can't read the file");
			continue;
		}
		if (!FindPresetBlocks(data, blocks, error) || blocks.size() != scanned.size()) {
			fail(error.empty() ? wxString("the <Preset> blocks can't be matched up safely") : wxString::FromUTF8(error));
			continue;
		}

		// New names: the cleaned preset name, made unique (capitals ignored). The original's own name is
		// still taken until it's in the Recycle Bin.
		const wxString ext = wxFileName(file).GetExt().empty() ? wxString("xml") : wxFileName(file).GetExt();
		std::vector<wxString> newFiles;
		for (const PresetRow* r : scanned) {
			wxString stem = CleanStem(r->presetName);
			if (stem.empty())
				stem = "Untitled Preset " + wxString::FromUTF8(RandomHex8());
			wxString candidate = stem;
			for (int n = 2; IsReservedName(candidate) || taken.count((candidate + "." + ext).Lower()); n++)
				candidate = wxString::Format("%s %d", stem, n);
			newFiles.push_back(candidate + "." + ext);
			taken.insert(newFiles.back().Lower());
		}

		// Write and check every new file; on any failure take them all back.
		std::vector<std::wstring> written;
		bool ok = true;
		for (size_t i = 0; i < blocks.size() && ok; i++) {
			const std::string out = SplitFileAsIs(data, blocks, i);
			const std::vector<std::string> names{U8(scanned[i]->presetName)};
			const std::wstring newPath = PathOf(folder, newFiles[i]);
			std::string back;
			wxString why;
			if (!VerifyPresetData(out, 1, &names, error))
				why = "check before writing failed: " + wxString::FromUTF8(error);
			else if (!WriteFileSafely(newPath, out, false, error))
				why = wxString::FromUTF8(error);
			else {
				written.push_back(newPath);
				if (!ReadFileBytes(newPath, back) || back != out)
					why = "the written file doesn't check out";
			}
			if (!why.empty()) {
				fail(newFiles[i] + ": " + why + "; nothing changed");
				ok = false;
			}
		}
		if (ok && !RecycleFile(path, error)) {
			fail("couldn't send it to the Recycle Bin (" + wxString::FromUTF8(error) + "); nothing changed");
			ok = false;
		}
		if (!ok) {
			for (const std::wstring& p : written)
				RemoveFile(p, error);
			for (const wxString& f : newFiles)
				taken.erase(f.Lower());
			continue;
		}
		taken.erase(file.Lower());
		outcome.changed++;

		std::vector<LogEntry> log;
		for (size_t i = 0; i < scanned.size(); i++) {
			const PresetRow& r = *scanned[i];
			outcome.splitTo[{file, r.presetIndex}] = newFiles[i];
			log.push_back({folderU8, U8(file), U8(r.presetName), U8(newFiles[i]), U8(r.category), r.categorySetByUser, "split"});
		}
		log.push_back({folderU8, U8(file), "", "", "", false, "recycle"});
		AppendLog(logPath, log);
	}
	return outcome;
}

CleanOutcome SetPresetNamesFromFile(const wxString& folder, const std::vector<PresetRow>& rows,
									const std::vector<size_t>& which, const std::wstring& logPath) {
	CleanOutcome outcome;
	const std::string folderU8 = U8(folder);

	for (const wxString& file : FilesOf(rows, which)) {
		auto fail = [&](const wxString& why) { outcome.errors.push_back(file + ": " + why); };
		const std::wstring path = PathOf(folder, file);

		// The file's presets as scanned; a whole-file row (Empty, Invalid) has none to name.
		std::vector<const PresetRow*> scanned;
		bool wholeFile = false;
		for (const PresetRow& r : rows)
			if (r.fileName == file) {
				scanned.push_back(&r);
				wholeFile |= r.presetIndex < 0;
			}
		if (wholeFile || scanned.empty()) {
			fail("no presets to name");
			continue;
		}

		// The file must still be what was scanned.
		const std::vector<PresetRow> now = ScanFile(folder, file);
		bool same = now.size() == scanned.size();
		for (size_t i = 0; same && i < now.size(); i++)
			same = now[i].presetName == scanned[i]->presetName;
		if (!same) {
			fail("changed since the scan; Rescan and try again");
			continue;
		}

		std::string data, error;
		std::vector<PresetBlock> blocks;
		if (!ReadFileBytes(path, data)) {
			fail("can't read the file");
			continue;
		}
		if (!FindPresetBlocks(data, blocks, error) || blocks.size() != scanned.size()) {
			fail(error.empty() ? wxString("the <Preset> blocks can't be matched up safely") : wxString::FromUTF8(error));
			continue;
		}

		std::vector<std::string> names;
		for (size_t i = 0; i < blocks.size(); i++)
			names.push_back(U8(PresetNameFromFile(file, static_cast<int>(i))));

		bool anyChange = false;
		for (size_t i = 0; i < blocks.size(); i++)
			anyChange |= U8(scanned[i]->presetName) != names[i];
		if (!anyChange)
			continue;

		// Last block first, so earlier offsets stay valid.
		std::string out = data;
		for (size_t i = blocks.size(); i-- > 0;)
			out = DataWithName(out, blocks[i], names[i]);

		if (!VerifyPresetData(out, names.size(), &names, error) || CountCR(out) != CountCR(data)) {
			fail("check before writing failed" + (error.empty() ? wxString() : ": " + wxString::FromUTF8(error)));
			continue;
		}
		if (!WriteFileSafely(path, out, true, error)) {
			fail(wxString::FromUTF8(error));
			continue;
		}
		std::string back;
		if (!ReadFileBytes(path, back) || back != out) {
			fail("the written file doesn't check out");
			continue;
		}
		outcome.changed++;

		std::vector<LogEntry> log;
		for (size_t i = 0; i < scanned.size(); i++) {
			const PresetRow& r = *scanned[i];
			outcome.newPreset[{file, r.presetName}] = wxString::FromUTF8(names[i]);
			log.push_back({folderU8, U8(file), U8(r.presetName), U8(file), U8(r.category), r.categorySetByUser, "name"});
		}
		AppendLog(logPath, log);
	}
	return outcome;
}
