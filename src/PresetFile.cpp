#include "PresetFile.h"

#include "tinyxml2.h"

#include <windows.h>
#include <shellapi.h>

#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iomanip>
#include <locale>
#include <random>
#include <sstream>

namespace {

bool StartsWith(const std::string& data, size_t pos, const char* text) {
	return data.compare(pos, std::strlen(text), text) == 0;
}

bool IsSpace(char c) {
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Skips <!-- -->, <![CDATA[ ]]>, <? ?> and <!...> at pos; npos when unterminated, pos when none.
size_t SkipSpecial(const std::string& data, size_t pos) {
	struct Pair {
		const char* open;
		const char* close;
	};
	static const Pair pairs[] = {{"<!--", "-->"}, {"<![CDATA[", "]]>"}, {"<?", "?>"}, {"<!", ">"}};
	for (const Pair& p : pairs) {
		if (!StartsWith(data, pos, p.open))
			continue;
		const size_t close = data.find(p.close, pos + std::strlen(p.open));
		return close == std::string::npos ? std::string::npos : close + std::strlen(p.close);
	}
	return pos;
}

bool IsPresetTag(const std::string& data, size_t pos, const char* tag) {
	const size_t len = std::strlen(tag);
	return StartsWith(data, pos, tag) && pos + len < data.size() &&
		   (IsSpace(data[pos + len]) || data[pos + len] == '/' || data[pos + len] == '>');
}

std::string EscapeAttr(const std::string& value, char quote) {
	std::string out;
	for (char c : value) {
		switch (c) {
			case '&': out += "&amp;"; break;
			case '<': out += "&lt;"; break;
			case '>': out += "&gt;"; break;
			case '"': out += quote == '"' ? "&quot;" : "\""; break;
			case '\'': out += quote == '\'' ? "&apos;" : "'"; break;
			default: out += c;
		}
	}
	return out;
}

std::string WinError(DWORD code) {
	wchar_t* buf = nullptr;
	FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
				   reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
	std::string out = "Windows error " + std::to_string(code);
	if (buf) {
		const int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
		std::string text(n > 0 ? n - 1 : 0, '\0');
		if (n > 0)
			WideCharToMultiByte(CP_UTF8, 0, buf, -1, text.data(), n, nullptr, nullptr);
		while (!text.empty() && IsSpace(text.back()))
			text.pop_back();
		out += ": " + text;
		LocalFree(buf);
	}
	return out;
}

std::string CsvField(const std::string& s) {
	if (s.find_first_of(",\"\r\n") == std::string::npos)
		return s;
	std::string out = "\"";
	for (char c : s)
		out += c == '"' ? std::string("\"\"") : std::string(1, c);
	return out + "\"";
}

} // namespace

bool FindPresetBlocks(const std::string& data, std::vector<PresetBlock>& blocks, std::string& error) {
	blocks.clear();
	size_t pos = 0;
	while ((pos = data.find('<', pos)) != std::string::npos) {
		const size_t skipped = SkipSpecial(data, pos);
		if (skipped == std::string::npos) {
			error = "unterminated comment or declaration";
			return false;
		}
		if (skipped != pos) {
			pos = skipped;
			continue;
		}
		if (!IsPresetTag(data, pos, "<Preset")) {
			pos++;
			continue;
		}

		PresetBlock b;
		b.tagStart = pos;
		b.start = pos;
		while (b.start > 0 && (data[b.start - 1] == ' ' || data[b.start - 1] == '\t'))
			b.start--;

		// Start tag attributes, quotes respected.
		size_t i = pos + 7;
		bool selfClosing = false;
		for (;;) {
			while (i < data.size() && IsSpace(data[i]))
				i++;
			if (i >= data.size()) {
				error = "unclosed <Preset> tag";
				return false;
			}
			if (data[i] == '>') {
				i++;
				break;
			}
			if (data[i] == '/' && i + 1 < data.size() && data[i + 1] == '>') {
				selfClosing = true;
				i += 2;
				break;
			}
			const size_t nameFrom = i;
			while (i < data.size() && !IsSpace(data[i]) && data[i] != '=' && data[i] != '>' && data[i] != '/')
				i++;
			const std::string attr = data.substr(nameFrom, i - nameFrom);
			while (i < data.size() && IsSpace(data[i]))
				i++;
			if (i >= data.size() || data[i] != '=') {
				error = "attribute without a value in <Preset>";
				return false;
			}
			i++;
			while (i < data.size() && IsSpace(data[i]))
				i++;
			if (i >= data.size() || (data[i] != '"' && data[i] != '\'')) {
				error = "unquoted attribute in <Preset>";
				return false;
			}
			const char q = data[i];
			const size_t valueFrom = i + 1;
			const size_t valueTo = data.find(q, valueFrom);
			if (valueTo == std::string::npos) {
				error = "unclosed attribute value in <Preset>";
				return false;
			}
			if (attr == "name" && !b.hasName) {
				b.hasName = true;
				b.nameStart = valueFrom;
				b.nameEnd = valueTo;
				b.quote = q;
			}
			else if (attr == "set" && !b.hasSet) {
				b.hasSet = true;
				b.setStart = valueFrom;
				b.setEnd = valueTo;
				b.setQuote = q;
			}
			i = valueTo + 1;
		}

		// Matching </Preset>, comments skipped.
		size_t endTag = i;
		if (!selfClosing) {
			size_t p = i;
			for (;;) {
				p = data.find('<', p);
				if (p == std::string::npos) {
					error = "<Preset> without </Preset>";
					return false;
				}
				const size_t s = SkipSpecial(data, p);
				if (s == std::string::npos) {
					error = "unterminated comment inside <Preset>";
					return false;
				}
				if (s != p) {
					p = s;
					continue;
				}
				if (IsPresetTag(data, p, "<Preset")) {
					error = "<Preset> inside <Preset>";
					return false;
				}
				if (IsPresetTag(data, p, "</Preset")) {
					const size_t gt = data.find('>', p);
					if (gt == std::string::npos) {
						error = "unclosed </Preset>";
						return false;
					}
					endTag = gt + 1;
					break;
				}
				p++;
			}
		}

		b.end = endTag;
		while (b.end < data.size() && (data[b.end] == ' ' || data[b.end] == '\t'))
			b.end++;
		if (b.end < data.size() && data[b.end] == '\r' && b.end + 1 < data.size() && data[b.end + 1] == '\n')
			b.end += 2;
		else if (b.end < data.size() && data[b.end] == '\n')
			b.end++;

		blocks.push_back(b);
		pos = b.end;
	}
	return true;
}

bool DataWithSliderValues(const std::string& data, size_t presetIndex,
	const std::map<std::string, float>& small, const std::map<std::string, float>& big,
	std::string& result, std::string& error) {
	std::vector<PresetBlock> blocks;
	if (!FindPresetBlocks(data, blocks, error) || presetIndex >= blocks.size()) {
		if (error.empty()) error = "preset no longer exists";
		return false;
	}
	const PresetBlock& block = blocks[presetIndex];
	const size_t close = data.rfind("</Preset", block.end);
	if (close == std::string::npos || close < block.tagStart) {
		error = "cannot insert slider values into this preset";
		return false;
	}
	const std::string newline = data.find("\r\n") != std::string::npos ? "\r\n" : "\n";
	tinyxml2::XMLDocument doc;
	if (doc.Parse(data.data(), data.size()) != tinyxml2::XML_SUCCESS || !doc.FirstChildElement("SliderPresets")) {
		error = "cannot parse preset file";
		return false;
	}
	const tinyxml2::XMLElement* preset = doc.FirstChildElement("SliderPresets")->FirstChildElement("Preset");
	for (size_t i = 0; i < presetIndex && preset; ++i) preset = preset->NextSiblingElement("Preset");
	if (!preset) { error = "preset no longer exists"; return false; }
	std::map<std::string, float> originalSmall, originalBig;
	for (const auto* slider = preset->FirstChildElement("SetSlider"); slider; slider = slider->NextSiblingElement("SetSlider")) {
		const char* name = slider->Attribute("name");
		const char* size = slider->Attribute("size");
		if (!name || !size) continue;
		const float value = slider->FloatAttribute("value") / 100.0f;
		if (std::string(size) == "small" || std::string(size) == "both") originalSmall[name] = value;
		if (std::string(size) == "big" || std::string(size) == "both") originalBig[name] = value;
	}
	std::ostringstream out;
	out.imbue(std::locale::classic());
	out << std::setprecision(9);
	for (const auto& [name, value] : small) {
		const auto old = originalSmall.find(name);
		if (old == originalSmall.end() || old->second != value)
			out << "<SetSlider name=\"" << EscapeAttr(name, '"') << "\" size=\"small\" value=\"" << value * 100.0f << "\"/>" << newline;
	}
	for (const auto& [name, value] : big) {
		const auto old = originalBig.find(name);
		if (old == originalBig.end() || old->second != value)
			out << "<SetSlider name=\"" << EscapeAttr(name, '"') << "\" size=\"big\" value=\"" << value * 100.0f << "\"/>" << newline;
	}
	result = data;
	if (!out.str().empty()) result.insert(close, newline + out.str());
	return VerifyPresetData(result, blocks.size(), nullptr, error);
}

std::string BlockWithName(const std::string& data, const PresetBlock& block, const std::string& newName) {
	std::string out = data.substr(block.start, block.end - block.start);
	if (block.hasName)
		out.replace(block.nameStart - block.start, block.nameEnd - block.nameStart, EscapeAttr(newName, block.quote));
	else
		out.insert(block.tagStart - block.start + 7, " name=\"" + EscapeAttr(newName, '"') + "\"");
	return out;
}

std::string DataWithName(const std::string& data, const PresetBlock& block, const std::string& newName) {
	return data.substr(0, block.start) + BlockWithName(data, block, newName) + data.substr(block.end);
}

std::string DataWithSet(const std::string& data, const PresetBlock& block, const std::string& newSet) {
	std::string out = data;
	if (block.hasSet)
		out.replace(block.setStart, block.setEnd - block.setStart, EscapeAttr(newSet, block.setQuote));
	else
		out.insert(block.tagStart + 7, " set=\"" + EscapeAttr(newSet, '"') + "\"");
	return out;
}

std::string SplitFile(const std::string& data, const std::vector<PresetBlock>& blocks, size_t index, const std::string& newName) {
	return data.substr(0, blocks.front().start) + BlockWithName(data, blocks[index], newName) + data.substr(blocks.back().end);
}

std::string SplitFileAsIs(const std::string& data, const std::vector<PresetBlock>& blocks, size_t index) {
	const PresetBlock& b = blocks[index];
	return data.substr(0, blocks.front().start) + data.substr(b.start, b.end - b.start) + data.substr(blocks.back().end);
}

bool VerifyPresetData(const std::string& data, size_t count, const std::vector<std::string>* names, std::string& error) {
	tinyxml2::XMLDocument doc;
	if (doc.Parse(data.data(), data.size()) != tinyxml2::XML_SUCCESS) {
		error = std::string("not well-formed: ") + doc.ErrorName();
		return false;
	}
	const tinyxml2::XMLElement* root = doc.FirstChildElement("SliderPresets");
	if (!root) {
		error = "no <SliderPresets>";
		return false;
	}
	std::vector<std::string> found;
	for (const tinyxml2::XMLElement* p = root->FirstChildElement("Preset"); p; p = p->NextSiblingElement("Preset"))
		found.push_back(p->Attribute("name") ? p->Attribute("name") : "");
	if (found.size() != count) {
		error = "expected " + std::to_string(count) + " <Preset>, found " + std::to_string(found.size());
		return false;
	}
	if (names && found != *names) {
		error = "preset name doesn't match";
		return false;
	}
	return true;
}

size_t CountCR(const std::string& data) {
	size_t n = 0;
	for (char c : data)
		n += c == '\r';
	return n;
}

std::string RandomHex8() {
	static std::mt19937 rng{std::random_device{}()};
	static const char digits[] = "0123456789abcdef";
	std::string out;
	std::uniform_int_distribution<int> pick(0, 15);
	for (int i = 0; i < 8; i++)
		out += digits[pick(rng)];
	return out;
}

bool ReadFileBytes(const std::wstring& path, std::string& data) {
	std::ifstream in(std::filesystem::path(path), std::ios::binary);
	if (!in)
		return false;
	data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	return !in.bad();
}

bool WriteFileSafely(const std::wstring& path, const std::string& data, bool replace, std::string& error) {
	const std::filesystem::path target(path);
	const std::string hex = RandomHex8();
	const std::filesystem::path temp =
		target.parent_path() / (L".bsxt-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::wstring(hex.begin(), hex.end()) + L".tmp");
	{
		std::ofstream out(temp, std::ios::binary | std::ios::trunc);
		if (!out) {
			error = "can't create a temporary file in the folder";
			return false;
		}
		out.write(data.data(), static_cast<std::streamsize>(data.size()));
		out.close();
		if (!out) {
			DeleteFileW(temp.c_str());
			error = "writing the temporary file failed";
			return false;
		}
	}
	// What landed on disk is what was meant.
	std::string back;
	if (!ReadFileBytes(temp.wstring(), back) || back != data) {
		DeleteFileW(temp.c_str());
		error = "the written file reads back different";
		return false;
	}
	DWORD flags = MOVEFILE_WRITE_THROUGH;
	if (replace)
		flags |= MOVEFILE_REPLACE_EXISTING;
	if (!MoveFileExW(temp.c_str(), target.c_str(), flags)) {
		const DWORD code = GetLastError();
		DeleteFileW(temp.c_str());
		error = WinError(code);
		return false;
	}
	return true;
}

bool RecycleFile(const std::wstring& path, std::string& error) {
	std::wstring from = std::filesystem::absolute(std::filesystem::path(path)).wstring();
	from.push_back(L'\0'); // Double-null terminated list
	SHFILEOPSTRUCTW op{};
	op.wFunc = FO_DELETE;
	op.pFrom = from.c_str();
	// Recycle Bin, no prompts; warns instead of deleting for good when the file can't be recycled.
	op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING;
	const int result = SHFileOperationW(&op);
	if (result != 0 || op.fAnyOperationsAborted) {
		error = result != 0 ? "Recycle Bin error " + std::to_string(result) : "sending to the Recycle Bin was cancelled";
		return false;
	}
	return true;
}

bool RemoveFile(const std::wstring& path, std::string& error) {
	if (DeleteFileW(path.c_str()))
		return true;
	error = WinError(GetLastError());
	return false;
}

bool MoveFileOnly(const std::wstring& from, const std::wstring& to, std::string& error) {
	if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH))
		return true;
	error = WinError(GetLastError());
	return false;
}

void AppendLog(const std::wstring& logPath, const std::vector<LogEntry>& entries) {
	if (entries.empty())
		return;
	const bool isNew = !std::filesystem::exists(std::filesystem::path(logPath));
	std::ofstream out(std::filesystem::path(logPath), std::ios::binary | std::ios::app);
	if (!out)
		return;
	if (isNew)
		out << "timestamp,folder,old_file,old_preset_name,new_file,category,overridden,action\r\n";

	const std::time_t now = std::time(nullptr);
	std::tm local{};
	localtime_s(&local, &now);
	char stamp[32];
	std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);

	for (const LogEntry& e : entries)
		out << stamp << ',' << CsvField(e.folder) << ',' << CsvField(e.oldFile) << ',' << CsvField(e.oldPresetName) << ','
			<< CsvField(e.newFile) << ',' << CsvField(e.category) << ',' << (e.overridden ? "yes" : "no") << ','
			<< CsvField(e.action) << "\r\n";
}
