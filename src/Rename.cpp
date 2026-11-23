#include "Rename.h"

#include "Classify.h"
#include "PresetFile.h"
#include "Sorter.h"
#include "tinyxml2.h"

#include <wx/dir.h>
#include <wx/filename.h>

#include <algorithm>
#include <map>
#include <set>

namespace {

// "<project> <Category> NNNN.xml" (capitals ignored): category and number, or false.
bool ParseNamed(const wxString& file, const wxString& project, wxString* category, int* number) {
	wxFileName fn(file);
	if (!fn.GetExt().IsSameAs("xml", false))
		return false;
	const wxString stem = fn.GetName();
	const wxString prefix = project + " ";
	if (stem.Length() <= prefix.Length() || !stem.Left(prefix.Length()).IsSameAs(prefix, false))
		return false;
	const wxString rest = stem.Mid(prefix.Length());
	for (const char* cat : kCategoryNames) {
		const wxString c = wxString(cat) + " ";
		if (rest.Length() != c.Length() + 4 || !rest.Left(c.Length()).IsSameAs(c, false))
			continue;
		const wxString digits = rest.Mid(c.Length());
		long n = 0;
		if (!digits.IsNumber() || !digits.ToLong(&n))
			continue;
		*category = cat;
		*number = static_cast<int>(n);
		return true;
	}
	return false;
}

std::vector<wxString> AllFiles(const wxString& folder) {
	std::vector<wxString> out;
	wxDir dir(folder);
	if (!dir.IsOpened())
		return out;
	wxString name;
	for (bool more = dir.GetFirst(&name, wxEmptyString, wxDIR_FILES | wxDIR_HIDDEN); more; more = dir.GetNext(&name))
		out.push_back(name);
	return out;
}

std::wstring PathOf(const wxString& folder, const wxString& file) {
	return wxFileName(folder, file).GetFullPath().ToStdWstring();
}

std::string U8(const wxString& s) {
	return std::string(s.ToUTF8());
}

} // namespace

const char* RenameActionLabel(RenameAction action) {
	switch (action) {
		case RenameAction::Rename: return "rename";
		case RenameAction::Split: return "split";
		case RenameAction::Drop: return "drop (not CBBE)";
		default: return "to Recycle Bin";
	}
}

RenamePlan PlanRename(const wxString& folder, const std::vector<PresetRow>& rows, const wxString& projectName) {
	RenamePlan plan;
	const wxString project = wxString(projectName).Trim(true).Trim(false);
	if (project.empty()) {
		plan.problems.push_back("Enter a project name.");
		return plan;
	}
	if (project.find_first_of("\\/:*?\"<>|") != wxString::npos || project.EndsWith(".")) {
		plan.problems.push_back("The project name can't contain \\ / : * ? \" < > | or end with a dot.");
		return plan;
	}

	const std::vector<wxString> files = AllFiles(folder);
	std::set<wxString> existingLower;
	std::map<wxString, int> highest;
	for (const wxString& f : files) {
		existingLower.insert(f.Lower());
		wxString cat;
		int n = 0;
		if (ParseNamed(f, project, &cat, &n))
			highest[cat] = std::max(highest[cat], n);
	}

	// Rows come file by file, files A-Z (ScanFolder).
	for (size_t first = 0; first < rows.size();) {
		size_t last = first;
		while (last < rows.size() && rows[last].fileName == rows[first].fileName)
			last++;
		const wxString& file = rows[first].fileName;

		bool skip = false;
		bool anyCBBE = false;
		wxString cat;
		int n = 0;
		if (ParseNamed(file, project, &cat, &n))
			skip = true; // Already named that way: counted above, left as it is
		for (size_t i = first; i < last && !skip; i++) {
			const PresetRow& row = rows[i];
			if (row.status != PresetStatus::OK || row.presetIndex < 0)
				skip = true; // Invalid, Empty, Multi Body
			else if (IsSortable(row)) {
				if (row.category.empty())
					skip = true; // Not sorted
				anyCBBE = true;
			}
		}
		if (skip || !anyCBBE) {
			first = last;
			continue;
		}

		plan.filesToChange++;
		const bool single = last - first == 1;
		for (size_t i = first; i < last; i++) {
			const PresetRow& row = rows[i];
			RenameItem item;
			item.row = i;
			item.oldFile = file;
			item.presetName = row.presetName;
			item.byUser = row.categorySetByUser;
			if (!IsSortable(row)) {
				item.action = RenameAction::Drop;
				plan.items.push_back(item);
				continue;
			}
			item.action = single ? RenameAction::Rename : RenameAction::Split;
			item.category = row.category;
			const int number = ++highest[row.category];
			if (number > 9999)
				plan.problems.push_back("More than 9999 presets in category " + row.category + ".");
			item.newFile = wxString::Format("%s %s %04d.xml", project, row.category, number);
			plan.items.push_back(item);
		}
		if (!single) {
			RenameItem recycle;
			recycle.action = RenameAction::Recycle;
			recycle.row = first;
			recycle.oldFile = file;
			plan.items.push_back(recycle);
		}
		first = last;
	}

	// Collisions, capitals ignored (Windows file names).
	std::set<wxString> newLower;
	for (const RenameItem& item : plan.items) {
		if (item.newFile.empty())
			continue;
		const wxString lower = item.newFile.Lower();
		if (!newLower.insert(lower).second)
			plan.problems.push_back("Two presets would get the same name: " + item.newFile);
		else if (existingLower.count(lower) && !(item.action == RenameAction::Rename && lower == item.oldFile.Lower()))
			plan.problems.push_back("A file with this name already exists: " + item.newFile);
	}
	return plan;
}

RenameOutcome ApplyRename(const wxString& folder, const RenamePlan& plan, const std::vector<PresetRow>& rows,
						  const std::wstring& logPath) {
	RenameOutcome outcome;
	const std::string folderU8 = U8(folder);

	for (size_t first = 0; first < plan.items.size();) {
		size_t last = first;
		while (last < plan.items.size() && plan.items[last].oldFile == plan.items[first].oldFile)
			last++;
		const wxString& oldFile = plan.items[first].oldFile;
		const std::wstring oldPath = PathOf(folder, oldFile);
		auto fail = [&](const wxString& why) { outcome.errors.push_back(oldFile + ": " + why); };

		// The file must still be what was scanned.
		const std::vector<PresetRow> now = ScanFile(folder, oldFile);
		bool same = true;
		size_t scanned = 0;
		for (const PresetRow& r : rows)
			if (r.fileName == oldFile) {
				if (scanned >= now.size() || now[scanned].presetName != r.presetName || now[scanned].status != PresetStatus::OK)
					same = false;
				scanned++;
			}
		std::string data;
		std::vector<PresetBlock> blocks;
		std::string error;
		if (!same || scanned != now.size())
			fail("changed since the scan; Rescan and try again");
		else if (!ReadFileBytes(oldPath, data))
			fail("can't read the file");
		else if (!FindPresetBlocks(data, blocks, error))
			fail(wxString::FromUTF8(error));
		else if (blocks.size() != now.size())
			fail("the <Preset> blocks can't be matched up safely");
		else {
			std::vector<std::wstring> written;
			std::vector<LogEntry> log;
			bool ok = true;
			for (size_t k = first; k < last && ok; k++) {
				const RenameItem& item = plan.items[k];
				const PresetRow& row = rows[item.row];
				LogEntry entry{folderU8,	 U8(oldFile),	U8(item.presetName), U8(item.newFile),
							   U8(item.category), item.byUser, ""};

				if (item.action == RenameAction::Rename || item.action == RenameAction::Split) {
					const std::string newName = U8(wxFileName(item.newFile).GetName());
					const std::string out = item.action == RenameAction::Rename
												? DataWithName(data, blocks[0], newName)
												: SplitFile(data, blocks, static_cast<size_t>(row.presetIndex), newName);
					const std::vector<std::string> names{newName};
					if (!VerifyPresetData(out, 1, &names, error)) {
						fail(wxString::FromUTF8("check before writing failed: " + error));
						ok = false;
						break;
					}
					if (item.action == RenameAction::Rename && CountCR(out) != CountCR(data)) {
						fail("line endings would change");
						ok = false;
						break;
					}

					const std::wstring newPath = PathOf(folder, item.newFile);
					bool done;
					if (item.newFile.Lower() == oldFile.Lower()) // Only capitals change
						done = WriteFileSafely(oldPath, out, true, error) && MoveFileOnly(oldPath, newPath, error);
					else
						done = WriteFileSafely(newPath, out, false, error);
					if (!done) {
						fail(item.newFile + ": " + wxString::FromUTF8(error));
						ok = false;
						break;
					}
					written.push_back(newPath);

					// Verify what's on disk.
					std::string back;
					if (!ReadFileBytes(newPath, back) || back != out || !VerifyPresetData(back, 1, &names, error)) {
						fail(item.newFile + ": the written file doesn't check out");
						ok = false;
						break;
					}
					entry.action = item.action == RenameAction::Rename ? "rename" : "split";
				}
				else if (item.action == RenameAction::Drop)
					entry.action = "drop";
				else
					entry.action = "recycle";
				log.push_back(entry);
			}

			if (ok) {
				const RenameItem& head = plan.items[first];
				if (head.action == RenameAction::Rename) {
					if (head.newFile.Lower() != oldFile.Lower() && !RemoveFile(oldPath, error)) {
						fail("renamed copy written, but the old file couldn't be removed: " + wxString::FromUTF8(error));
						ok = false;
					}
				}
				else if (!RecycleFile(oldPath, error)) {
					fail("couldn't send it to the Recycle Bin (" + wxString::FromUTF8(error) + "); nothing changed");
					ok = false;
				}
				else
					outcome.filesRecycled++;
			}

			if (ok) {
				outcome.filesWritten += static_cast<int>(written.size());
				AppendLog(logPath, log);
			}
			else if (plan.items[first].newFile.Lower() != oldFile.Lower()) {
				// Failed part way: take back the new files, the original stays as it was.
				for (const std::wstring& p : written)
					RemoveFile(p, error);
			}
		}
		first = last;
	}
	return outcome;
}

std::vector<wxString> WritePresetSets(const wxString& folder, const std::vector<PresetRow>& rows,
									  const std::vector<size_t>& which, const std::string& setName,
									  const std::wstring& logPath, int* written) {
	std::vector<wxString> errors;
	*written = 0;

	// Presets to change, by file
	std::map<wxString, std::vector<size_t>> byFile;
	for (size_t index : which)
		if (index < rows.size() && rows[index].presetIndex >= 0)
			byFile[rows[index].fileName].push_back(index);

	const std::string folderU8 = U8(folder);
	for (const auto& [file, indices] : byFile) {
		auto fail = [&](const wxString& why) { errors.push_back(file + ": " + why); };
		const std::wstring path = PathOf(folder, file);

		// The file must still be what was scanned.
		const std::vector<PresetRow> now = ScanFile(folder, file);
		std::vector<wxString> scannedNames;
		for (const PresetRow& r : rows)
			if (r.fileName == file)
				scannedNames.push_back(r.presetName);
		bool same = now.size() == scannedNames.size();
		for (size_t i = 0; same && i < now.size(); i++)
			same = now[i].presetName == scannedNames[i];

		std::string data, error;
		std::vector<PresetBlock> blocks;
		if (!same) {
			fail("changed since the scan; Rescan and try again");
			continue;
		}
		if (!ReadFileBytes(path, data)) {
			fail("can't read the file");
			continue;
		}
		if (!FindPresetBlocks(data, blocks, error) || blocks.size() != now.size()) {
			fail(error.empty() ? wxString("the <Preset> blocks can't be matched up safely") : wxString::FromUTF8(error));
			continue;
		}

		// Last block first, so earlier offsets stay valid.
		std::vector<size_t> targets;
		for (size_t index : indices)
			targets.push_back(static_cast<size_t>(rows[index].presetIndex));
		std::sort(targets.begin(), targets.end());
		std::string out = data;
		for (auto it = targets.rbegin(); it != targets.rend(); ++it)
			out = DataWithSet(out, blocks[*it], setName);

		// Verify: same presets, same names, the new set on each target, line endings unchanged.
		tinyxml2::XMLDocument before, after;
		before.Parse(data.data(), data.size());
		after.Parse(out.data(), out.size());
		std::vector<std::string> namesBefore;
		for (auto* p = before.FirstChildElement("SliderPresets")->FirstChildElement("Preset"); p; p = p->NextSiblingElement("Preset"))
			namesBefore.push_back(p->Attribute("name") ? p->Attribute("name") : "");
		bool ok = VerifyPresetData(out, namesBefore.size(), &namesBefore, error) && CountCR(out) == CountCR(data);
		if (ok) {
			size_t i = 0;
			for (auto* p = after.FirstChildElement("SliderPresets")->FirstChildElement("Preset"); p; p = p->NextSiblingElement("Preset"), i++)
				if (std::binary_search(targets.begin(), targets.end(), i))
					ok = ok && p->Attribute("set") && setName == p->Attribute("set");
		}
		if (!ok) {
			fail("check before writing failed" + (error.empty() ? wxString() : ": " + wxString::FromUTF8(error)));
			continue;
		}
		if (!WriteFileSafely(path, out, true, error)) {
			fail(wxString::FromUTF8(error));
			continue;
		}
		(*written)++;

		std::vector<LogEntry> log;
		for (size_t index : indices)
			log.push_back({folderU8, U8(file), U8(rows[index].presetName), U8(file), "", false, "set: " + setName});
		AppendLog(logPath, log);
	}
	return errors;
}
