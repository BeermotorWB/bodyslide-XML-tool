#include "SettingsDialog.h"

#include <wx/button.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

SettingsDialog::SettingsDialog(wxWindow* parent, const wxString& gamePath)
	: wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	sizer->Add(new wxStaticText(this, wxID_ANY, "Game executable (e.g. SkyrimSE.exe):"), 0, wxLEFT | wxRIGHT | wxTOP, 10);
	auto* row = new wxBoxSizer(wxHORIZONTAL);
	gamePathText = new wxTextCtrl(this, wxID_ANY, gamePath, wxDefaultPosition, wxSize(480, -1), wxTE_READONLY);
	row->Add(gamePathText, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	auto* browse = new wxButton(this, wxID_ANY, "Browse...");
	row->Add(browse, 0);
	sizer->Add(row, 0, wxEXPAND | wxALL, 10);

	sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
	SetSizerAndFit(sizer);
	CentreOnParent();

	browse->Bind(wxEVT_BUTTON, &SettingsDialog::OnBrowse, this);
}

wxString SettingsDialog::GamePath() const {
	return gamePathText->GetValue();
}

void SettingsDialog::OnBrowse(wxCommandEvent&) {
	const wxFileName current(gamePathText->GetValue());
	wxFileDialog dlg(this, "Choose the game executable (SkyrimSE.exe)", current.GetPath(), current.GetFullName(),
					 "SkyrimSE.exe|SkyrimSE.exe|Programs (*.exe)|*.exe", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
	if (dlg.ShowModal() == wxID_OK)
		gamePathText->SetValue(dlg.GetPath());
}
