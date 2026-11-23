#include "SettingsDialog.h"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

SettingsDialog::SettingsDialog(wxWindow* parent, const wxString& gamePath, const wxString& appearance)
	: wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	sizer->Add(new wxStaticText(this, wxID_ANY, "Game executable (e.g. SkyrimSE.exe):"), 0, wxLEFT | wxRIGHT | wxTOP, 10);
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	gamePathText = new wxTextCtrl(this, wxID_ANY, gamePath, wxDefaultPosition, wxSize(480, -1), wxTE_READONLY);
	row->Add(gamePathText, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	auto* browse = new wxButton(this, wxID_ANY, "Browse...");
	row->Add(browse, 0);
	sizer->Add(row, 0, wxEXPAND | wxALL, 10);

	// As BodySlide's settings: System / Light / Dark, applied at the next start.
	auto* lookRow = new wxBoxSizer(wxHORIZONTAL);
	lookRow->Add(new wxStaticText(this, wxID_ANY, "Appearance:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	const wxString modes[3] = {"System", "Light", "Dark"};
	appearanceChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, modes);
	int pick = appearanceChoice->FindString(appearance, false);
	appearanceChoice->SetSelection(pick == wxNOT_FOUND ? 2 : pick);
	lookRow->Add(appearanceChoice, 0, wxRIGHT, 6);
	lookRow->Add(new wxStaticText(this, wxID_ANY, "(takes effect after a restart)"), 0, wxALIGN_CENTER_VERTICAL);
	sizer->Add(lookRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

	sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
	SetSizerAndFit(sizer);
	CentreOnParent();

	browse->Bind(wxEVT_BUTTON, &SettingsDialog::OnBrowse, this);
}

wxString SettingsDialog::GamePath() const {
	return gamePathText->GetValue();
}

wxString SettingsDialog::Appearance() const {
	return appearanceChoice->GetStringSelection();
}

void SettingsDialog::OnBrowse(wxCommandEvent&) {
	const wxFileName current(gamePathText->GetValue());
	wxFileDialog dlg(this, "Choose the game executable (SkyrimSE.exe)", current.GetPath(), current.GetFullName(),
					 "SkyrimSE.exe|SkyrimSE.exe|Programs (*.exe)|*.exe", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
	if (dlg.ShowModal() == wxID_OK)
		gamePathText->SetValue(dlg.GetPath());
}
