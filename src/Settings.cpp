#include "Settings.h"

#include <wx/fileconf.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>

Settings::Settings() {
	wxFileName ini(wxStandardPaths::Get().GetExecutablePath());
	ini.SetExt("ini");
	iniPath = ini.GetFullPath();
	config = std::make_unique<wxFileConfig>(wxEmptyString, wxEmptyString, iniPath, wxEmptyString, wxCONFIG_USE_LOCAL_FILE);
}

Settings::~Settings() = default;

wxString Settings::Read(const wxString& key) const {
	return config->Read(key, wxEmptyString);
}

void Settings::Write(const wxString& key, const wxString& value) {
	config->Write(key, value);
	config->Flush();
}

wxString Settings::GamePath() const {
	return Read("GamePath");
}

void Settings::SetGamePath(const wxString& path) {
	Write("GamePath", path);
}

wxString Settings::LastFolder() const {
	return Read("LastFolder");
}

void Settings::SetLastFolder(const wxString& folder) {
	Write("LastFolder", folder);
}
