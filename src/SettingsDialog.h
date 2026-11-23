#pragma once

#include <wx/dialog.h>

class wxChoice;
class wxTextCtrl;

// File > Settings: the game executable and the appearance, so the ini never has to be edited by hand.
class SettingsDialog : public wxDialog {
public:
	SettingsDialog(wxWindow* parent, const wxString& gamePath, const wxString& appearance);

	wxString GamePath() const;
	wxString Appearance() const; // "System", "Light" or "Dark"

private:
	void OnBrowse(wxCommandEvent& event);

	wxTextCtrl* gamePathText = nullptr;
	wxChoice* appearanceChoice = nullptr;
};
