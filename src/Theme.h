#pragma once

#include <wx/colour.h>
#include <wx/string.h>

class wxApp;

// Light / dark look, the same way BodySlide does it: wxApp::SetAppearance at startup from a setting
// (System / Light / Dark), taking effect at the next start. Every colour the app sets itself has a
// light and a dark version here.
namespace Theme {

// "System", "Light" or "Dark" (the ini value). Call before any window exists.
void Apply(wxApp& app, const wxString& appearance);
bool IsDark();

wxColour PreviewBackground(); // Behind the 3D bodies

// Row text in the preset lists
wxColour InvalidText();
wxColour EmptyText();
wxColour MultiBodyText();
wxColour SetByUserText(); // Category picked by hand
wxColour ProblemText();	  // e.g. Rename's "can't rename until fixed"

// Duplicates list: shading of every other group.
wxColour AlternateGroupBackground();

} // namespace Theme
