#include "GameSetup.h"

#include "EmbeddedRes.h"

#include "utils/ConfigurationManager.h"
#include "utils/GameUtil.h"
#include "utils/TargetGame.h"

#include <wx/filename.h>
#include <wx/log.h>
#include <wx/stdpaths.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>

namespace {

std::mutex logMutex;
std::vector<wxString> logged;

class CollectLog : public wxLog {
protected:
	void DoLogTextAtLevel(wxLogLevel level, const wxString& msg) override {
		if (level > wxLOG_Warning)
			return;
		std::lock_guard<std::mutex> lock(logMutex);
		if (logged.size() < 1000)
			logged.push_back(msg);
	}
};

} // namespace

std::string ExtractResources(std::string& error) {
	// One folder per build: the name carries a hash of the content.
	uint64_t hash = 1469598103934665603ull;
	for (size_t i = 0; i < kEmbeddedFileCount; i++) {
		for (const char* p = kEmbeddedFiles[i].path; *p; ++p)
			hash = (hash ^ static_cast<unsigned char>(*p)) * 1099511628211ull;
		for (size_t b = 0; b < kEmbeddedFiles[i].size; b++)
			hash = (hash ^ kEmbeddedFiles[i].data[b]) * 1099511628211ull;
	}
	char name[64];
	std::snprintf(name, sizeof(name), "bodyslide-XML-tool-res-%016llx", static_cast<unsigned long long>(hash));
	const wxString dir = wxFileName(wxStandardPaths::Get().GetTempDir(), wxEmptyString).GetPath() + "\\" + name;

	for (size_t i = 0; i < kEmbeddedFileCount; i++) {
		const EmbeddedFile& f = kEmbeddedFiles[i];
		wxFileName path(dir + "\\" + wxString::FromUTF8(f.path));
		path.Normalize(wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
		if (path.FileExists() && static_cast<size_t>(path.GetSize().GetValue()) == f.size)
			continue;
		if (!wxFileName::Mkdir(path.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL) && !wxFileName::DirExists(path.GetPath())) {
			error = "can't create " + std::string(path.GetPath().ToUTF8());
			return std::string();
		}
		std::ofstream out(path.GetFullPath().ToStdWstring(), std::ios::binary | std::ios::trunc);
		out.write(reinterpret_cast<const char*>(f.data), static_cast<std::streamsize>(f.size));
		if (!out) {
			error = "can't write " + std::string(path.GetFullPath().ToUTF8());
			return std::string();
		}
	}
	std::string out{dir.ToUTF8()};
	for (char& c : out)
		if (c == '\\')
			c = '/';
	return out;
}

void SetupGame(const wxString& gameExe, const std::string& resourceDir) {
	const wxFileName exe(gameExe);
	const wxString data = exe.GetPath() + "\\Data\\";

	TargetGame target = SKYRIMSE;
	const wxString exeName = exe.GetFullName().Lower();
	if (exeName == "skyrimvr.exe")
		target = SKYRIMVR;
	else if (exeName == "tesv.exe")
		target = SKYRIM;

	Config.SetValue("AppDir", resourceDir);
	Config.SetValue("GameDataPath", std::string(data.ToUTF8()));
	Config.SetValue("TargetGame", static_cast<int>(target));
	Config.SetValue("BSATextureScan", std::string("true"));
	GameUtil::InitArchives();
}

std::string GameDataPath() {
	return Config["GameDataPath"];
}

void InstallLogCollector() {
	delete wxLog::SetActiveTarget(new CollectLog);
}

std::vector<wxString> TakeLoggedWarnings() {
	std::lock_guard<std::mutex> lock(logMutex);
	std::vector<wxString> out;
	out.swap(logged);
	return out;
}
