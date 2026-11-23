#include "Theme.h"

#include <wx/app.h>
#include <wx/settings.h>

namespace Theme {

namespace {
bool dark = false;

wxColour Pick(const wxColour& light, const wxColour& darkColour) {
	return dark ? darkColour : light;
}
} // namespace

// As BodySlideApp::OnInit: SetAppearance(SettingsDialogShared::GetConfiguredAppearance(Config)).
void Apply(wxApp& app, const wxString& appearance) {
	wxApp::Appearance mode = wxApp::Appearance::Dark;
	if (appearance.IsSameAs("System", false))
		mode = wxApp::Appearance::System;
	else if (appearance.IsSameAs("Light", false))
		mode = wxApp::Appearance::Light;
	app.SetAppearance(mode);

	dark = mode == wxApp::Appearance::Dark ||
		   (mode == wxApp::Appearance::System && wxSystemSettings::GetAppearance().AreAppsDark());
}

bool IsDark() {
	return dark;
}

wxColour PreviewBackground() {
	return Pick(wxColour(210, 210, 210), wxColour(60, 60, 60));
}

wxColour InvalidText() {
	return Pick(wxColour(200, 0, 0), wxColour(255, 110, 110));
}

wxColour EmptyText() {
	return Pick(wxColour(128, 128, 128), wxColour(140, 140, 140));
}

wxColour MultiBodyText() {
	return Pick(wxColour(200, 100, 0), wxColour(255, 170, 80));
}

wxColour SetByUserText() {
	return Pick(wxColour(0, 0, 220), wxColour(120, 190, 255));
}

wxColour ProblemText() {
	return InvalidText();
}

wxColour AlternateGroupBackground() {
	return Pick(wxColour(220, 228, 245), wxColour(55, 65, 85));
}

} // namespace Theme
