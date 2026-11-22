#pragma once

#include <wx/frame.h>

class wxListCtrl;
class wxChoice;

// Main window: preset list on the left, body selector and the two preview views on the right.
// Milestone 0 only lays the window out; nothing is loaded yet.
class MainFrame : public wxFrame {
public:
	MainFrame();

private:
	void OnExit(wxCommandEvent& event);

	wxListCtrl* presetList = nullptr;
	wxChoice* bodyChoice = nullptr;
};
