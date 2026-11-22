#include "MainFrame.h"

#include <wx/choice.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>

namespace {

// Placeholder for one preview view until the renderer is ported.
wxPanel* MakePreviewPlaceholder(wxWindow* parent, const wxString& label) {
	auto* panel = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SUNKEN);
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	sizer->AddStretchSpacer();
	sizer->Add(new wxStaticText(panel, wxID_ANY, label), 0, wxALIGN_CENTER);
	sizer->AddStretchSpacer();
	panel->SetSizer(sizer);
	return panel;
}

} // namespace

MainFrame::MainFrame()
	: wxFrame(nullptr, wxID_ANY, "bodyslide-XML-tool", wxDefaultPosition, wxSize(1400, 850)) {
	auto* fileMenu = new wxMenu;
	fileMenu->Append(wxID_OPEN, "&Open folder...\tCtrl+O");
	fileMenu->Enable(wxID_OPEN, false);
	fileMenu->AppendSeparator();
	fileMenu->Append(wxID_EXIT, "E&xit");
	auto* menuBar = new wxMenuBar;
	menuBar->Append(fileMenu, "&File");
	SetMenuBar(menuBar);

	auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);

	presetList = new wxListCtrl(splitter, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
	presetList->AppendColumn("File", wxLIST_FORMAT_LEFT, 220);
	presetList->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 180);
	presetList->AppendColumn("Body type", wxLIST_FORMAT_LEFT, 90);
	presetList->AppendColumn("Category", wxLIST_FORMAT_LEFT, 90);
	presetList->AppendColumn("Status", wxLIST_FORMAT_LEFT, 80);

	auto* right = new wxPanel(splitter);
	auto* rightSizer = new wxBoxSizer(wxVERTICAL);

	auto* bodyRow = new wxBoxSizer(wxHORIZONTAL);
	bodyRow->Add(new wxStaticText(right, wxID_ANY, "Body:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	bodyChoice = new wxChoice(right, wxID_ANY);
	bodyChoice->Disable();
	bodyRow->Add(bodyChoice, 1);
	rightSizer->Add(bodyRow, 0, wxEXPAND | wxALL, 6);

	auto* views = new wxBoxSizer(wxHORIZONTAL);
	views->Add(MakePreviewPlaceholder(right, "Weight 0"), 1, wxEXPAND | wxRIGHT, 3);
	views->Add(MakePreviewPlaceholder(right, "Weight 100"), 1, wxEXPAND | wxLEFT, 3);
	rightSizer->Add(views, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	right->SetSizer(rightSizer);

	splitter->SetMinimumPaneSize(200);
	splitter->SplitVertically(presetList, right, 680);

	CreateStatusBar();
	SetStatusText("No folder open");

	Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
}

void MainFrame::OnExit(wxCommandEvent&) {
	Close(true);
}
