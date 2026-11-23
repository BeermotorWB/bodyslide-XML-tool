#pragma once

#include "Classify.h"

#include <wx/string.h>

#include <memory>

class wxFileConfig;

// The tool's settings, in an ini beside its exe (SPEC.md "Technical").
class Settings {
public:
	Settings();
	~Settings();

	wxString IniPath() const { return iniPath; }

	// The game executable the user picked (e.g. SkyrimSE.exe).
	wxString GamePath() const;
	void SetGamePath(const wxString& path);

	// The preset folder opened last.
	wxString LastFolder() const;
	void SetLastFolder(const wxString& folder);

	// The slider set picked in the Body dropdown (SPEC.md "Body").
	wxString Body() const;
	void SetBody(const wxString& setName);

	// Data\CalienteTools\BodySlide beside the game executable; empty without a game.
	wxString BodySlideDir() const;

	// Rename's project name (SPEC.md "4. Rename").
	wxString ProjectName() const;
	void SetProjectName(const wxString& name);

	// Light / dark look like BodySlide's: "System", "Light" or "Dark" (default Dark); applies at the next start.
	wxString Appearance() const;
	void SetAppearance(const wxString& appearance);

	// Sort rule numbers (SPEC.md "3. Sort"); stock values when not set.
	Thresholds SortThresholds() const;
	void SetSortThresholds(const Thresholds& t);

	// Preview lighting: "BodySlide" (default), "Tweaked" or "Window".
	wxString PreviewLighting() const;
	void SetPreviewLighting(const wxString& name);

	// CSV log beside the exe.
	wxString LogPath() const;

private:
	wxString Read(const wxString& key) const;
	void Write(const wxString& key, const wxString& value);

	wxString iniPath;
	std::unique_ptr<wxFileConfig> config;
};
