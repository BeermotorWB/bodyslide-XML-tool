#pragma once

#include <wx/dialog.h>

class wxTextCtrl;

// File > Settings: the game executable, so the ini never has to be edited by hand.
class SettingsDialog : public wxDialog {
public:
	SettingsDialog(wxWindow* parent, const wxString& gamePath);

	wxString GamePath() const;

private:
	void OnBrowse(wxCommandEvent& event);

	wxTextCtrl* gamePathText = nullptr;
};
