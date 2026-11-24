#include "Undo.h"

#include "PresetFile.h"

#include <wx/filename.h>

#include <filesystem>
#include <system_error>

namespace {

std::wstring PathOf(const wxString& folder, const wxString& file) {
	return wxFileName(folder, file).GetFullPath().ToStdWstring();
}

const FileSide& Side(const FileChange& c, bool before) {
	return before ? c.before : c.after;
}

// Makes the disk match `want` for this file; the disk is known to be `have`.
bool PutSide(const wxString& folder, const FileSide& have, const FileSide& want, std::string& error) {
	if (!want.exists)
		return RemoveFile(PathOf(folder, have.name), error);
	if (have.exists && have.bytes != want.bytes && !WriteFileSafely(PathOf(folder, have.name), want.bytes, true, error))
		return false;
	if (!have.exists)
		return WriteFileSafely(PathOf(folder, want.name), want.bytes, false, error);
	if (have.name != want.name) // Only capitals differ (same key)
		return MoveFileOnly(PathOf(folder, have.name), PathOf(folder, want.name), error);
	return true;
}

} // namespace

FolderSnapshot TakeSnapshot(const wxString& folder, const FolderSnapshot* reuse) {
	FolderSnapshot out;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::path(folder.ToStdWstring()), ec)) {
		std::error_code fileEc;
		if (!entry.is_regular_file(fileEc))
			continue;
		const wxString name(entry.path().filename().wstring());
		if (!wxFileName(name).GetExt().IsSameAs("xml", false))
			continue;
		FolderFile f;
		f.name = name;
		f.size = entry.file_size(fileEc);
		f.mtime = static_cast<std::int64_t>(entry.last_write_time(fileEc).time_since_epoch().count());
		const wxString key = name.Lower();
		if (reuse) {
			auto it = reuse->find(key);
			if (it != reuse->end() && it->second.name == f.name && it->second.size == f.size && it->second.mtime == f.mtime) {
				f.bytes = it->second.bytes;
				out.emplace(key, std::move(f));
				continue;
			}
		}
		if (!ReadFileBytes(entry.path().wstring(), f.bytes))
			continue; // Unreadable: not something any step could have written
		out.emplace(key, std::move(f));
	}
	return out;
}

HandCategories HandCategoriesOf(const std::vector<PresetRow>& rows) {
	HandCategories out;
	for (const PresetRow& row : rows)
		if (row.categorySetByUser)
			out[{row.fileName, row.presetName}] = row.category;
	return out;
}

std::vector<FileChange> DiffSnapshots(const FolderSnapshot& before, const FolderSnapshot& after) {
	std::vector<FileChange> out;
	auto side = [](const FolderSnapshot& snap, const wxString& key) {
		FileSide s;
		auto it = snap.find(key);
		if (it != snap.end()) {
			s.exists = true;
			s.name = it->second.name;
			s.bytes = it->second.bytes;
		}
		return s;
	};
	for (const auto& [key, f] : before) {
		auto it = after.find(key);
		if (it == after.end() || it->second.name != f.name || it->second.bytes != f.bytes)
			out.push_back({key, side(before, key), side(after, key)});
	}
	for (const auto& [key, f] : after)
		if (!before.count(key))
			out.push_back({key, side(before, key), side(after, key)});
	return out;
}

bool ApplyFileSide(const wxString& folder, const std::vector<FileChange>& files, bool toBefore, wxString& error) {
	// Every file must still be as the other side left it.
	for (const FileChange& c : files) {
		const FileSide& expect = Side(c, !toBefore);
		const wxString shown = expect.exists ? expect.name : Side(c, toBefore).name;
		std::string bytes;
		const bool exists = wxFileName::FileExists(wxFileName(folder, shown).GetFullPath());
		if (!expect.exists) {
			if (exists) {
				error = shown + ": a file with this name is there again";
				return false;
			}
			continue;
		}
		if (!exists || !ReadFileBytes(PathOf(folder, expect.name), bytes)) {
			error = expect.name + ": no longer there";
			return false;
		}
		if (bytes != expect.bytes) {
			error = expect.name + ": changed since";
			return false;
		}
	}

	// Removals first, so a name freed by one file can be taken by another.
	std::vector<const FileChange*> order;
	for (const FileChange& c : files)
		if (!Side(c, toBefore).exists)
			order.push_back(&c);
	for (const FileChange& c : files)
		if (Side(c, toBefore).exists)
			order.push_back(&c);

	std::vector<const FileChange*> done;
	for (const FileChange* c : order) {
		std::string why;
		if (PutSide(folder, Side(*c, !toBefore), Side(*c, toBefore), why)) {
			done.push_back(c);
			continue;
		}
		error = (Side(*c, toBefore).exists ? Side(*c, toBefore).name : Side(*c, !toBefore).name) + ": " +
				wxString::FromUTF8(why);
		// Put back what was already changed.
		for (auto it = done.rbegin(); it != done.rend(); ++it) {
			std::string ignored;
			PutSide(folder, Side(**it, toBefore), Side(**it, !toBefore), ignored);
		}
		return false;
	}
	return true;
}
