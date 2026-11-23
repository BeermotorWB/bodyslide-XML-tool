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

wxString Settings::Body() const {
	return Read("Body");
}

void Settings::SetBody(const wxString& setName) {
	Write("Body", setName);
}

wxString Settings::ProjectName() const {
	return Read("ProjectName");
}

void Settings::SetProjectName(const wxString& name) {
	Write("ProjectName", name);
}

wxString Settings::Appearance() const {
	const wxString value = Read("Appearance");
	return value.empty() ? wxString("Dark") : value;
}

void Settings::SetAppearance(const wxString& appearance) {
	Write("Appearance", appearance);
}

wxString Settings::LogPath() const {
	wxFileName log(wxStandardPaths::Get().GetExecutablePath());
	log.SetName(log.GetName() + "-log");
	log.SetExt("csv");
	return log.GetFullPath();
}

wxString Settings::BodySlideDir() const {
	const wxString exe = GamePath();
	if (exe.empty())
		return wxString();
	wxFileName dir = wxFileName::DirName(wxFileName(exe).GetPath());
	dir.AppendDir("Data");
	dir.AppendDir("CalienteTools");
	dir.AppendDir("BodySlide");
	return dir.GetPath();
}
