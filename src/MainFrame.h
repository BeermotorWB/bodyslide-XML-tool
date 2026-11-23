#pragma once

#include "PresetScan.h"
#include "Settings.h"

#include <wx/frame.h>

#include <vector>

class wxButton;
class wxChoice;
class wxListCtrl;
class wxStaticText;

// Main window: preset list on the left, body selector and the two preview views on the right.
// Milestone 1: picks the game, opens a preset folder and lists its presets.
class MainFrame : public wxFrame {
public:
	MainFrame();

private:
	void CheckGame();
	void OpenFolder();
	void Scan();
	void FillList();

	void OnOpenFolder(wxCommandEvent& event);
	void OnRescan(wxCommandEvent& event);
	void OnExit(wxCommandEvent& event);

	Settings settings;
	wxString folder;
	std::vector<PresetRow> rows;

	wxListCtrl* presetList = nullptr;
	wxButton* rescanButton = nullptr;
	wxStaticText* folderLabel = nullptr;
	wxChoice* bodyChoice = nullptr;
};
