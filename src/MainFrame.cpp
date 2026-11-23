#include "MainFrame.h"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>

#include <set>

namespace {

enum Column { ColFile, ColPreset, ColBodyType, ColCategory, ColStatus, ColDetails };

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
	fileMenu->Append(wxID_REFRESH, "&Rescan\tF5");
	fileMenu->Enable(wxID_REFRESH, false);
	fileMenu->AppendSeparator();
	fileMenu->Append(wxID_EXIT, "E&xit");
	auto* menuBar = new wxMenuBar;
	menuBar->Append(fileMenu, "&File");
	SetMenuBar(menuBar);

	auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);

	auto* left = new wxPanel(splitter);
	auto* leftSizer = new wxBoxSizer(wxVERTICAL);

	auto* folderRow = new wxBoxSizer(wxHORIZONTAL);
	folderRow->Add(new wxButton(left, wxID_OPEN, "Open folder..."), 0, wxRIGHT, 6);
	rescanButton = new wxButton(left, wxID_REFRESH, "Rescan");
	rescanButton->Disable();
	folderRow->Add(rescanButton, 0, wxRIGHT, 6);
	folderLabel = new wxStaticText(left, wxID_ANY, "No folder open", wxDefaultPosition, wxDefaultSize,
								   wxST_ELLIPSIZE_MIDDLE);
	folderRow->Add(folderLabel, 1, wxALIGN_CENTER_VERTICAL);
	leftSizer->Add(folderRow, 0, wxEXPAND | wxALL, 6);

	presetList = new wxListCtrl(left, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
	presetList->AppendColumn("File", wxLIST_FORMAT_LEFT, 200);
	presetList->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 160);
	presetList->AppendColumn("Body type", wxLIST_FORMAT_LEFT, 75);
	presetList->AppendColumn("Category", wxLIST_FORMAT_LEFT, 75);
	presetList->AppendColumn("Status", wxLIST_FORMAT_LEFT, 60);
	presetList->AppendColumn("Details", wxLIST_FORMAT_LEFT, 200);
	leftSizer->Add(presetList, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	left->SetSizer(leftSizer);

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
	splitter->SplitVertically(left, right, 800);

	CreateStatusBar(2);
	SetStatusText("No folder open", 0);

	Bind(wxEVT_MENU, &MainFrame::OnOpenFolder, this, wxID_OPEN);
	Bind(wxEVT_BUTTON, &MainFrame::OnOpenFolder, this, wxID_OPEN);
	Bind(wxEVT_MENU, &MainFrame::OnRescan, this, wxID_REFRESH);
	Bind(wxEVT_BUTTON, &MainFrame::OnRescan, this, wxID_REFRESH);
	Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);

	// After the window is up, so the picker opens over it.
	CallAfter(&MainFrame::CheckGame);
}

// SPEC.md "Game data": the game executable is picked on first run and saved in the ini.
// The tool only reads under the game folder.
void MainFrame::CheckGame() {
	wxString exe = settings.GamePath();
	if (exe.empty() || !wxFileName::FileExists(exe)) {
		wxFileDialog dlg(this, "Choose the game executable (SkyrimSE.exe)", wxEmptyString, "SkyrimSE.exe",
						 "SkyrimSE.exe|SkyrimSE.exe|Programs (*.exe)|*.exe", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
		if (dlg.ShowModal() != wxID_OK) {
			SetStatusText("No game chosen; restart the tool to choose it", 1);
			return;
		}
		exe = dlg.GetPath();
		settings.SetGamePath(exe);
	}
	SetStatusText("Game: " + exe, 1);

	wxFileName bodySlideDir = wxFileName::DirName(wxFileName(exe).GetPath());
	bodySlideDir.AppendDir("Data");
	bodySlideDir.AppendDir("CalienteTools");
	bodySlideDir.AppendDir("BodySlide");
	if (!bodySlideDir.DirExists())
		wxMessageBox("The BodySlide folder was not found.\n\nLooked for:\n" + bodySlideDir.GetPath(),
					 "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
}

void MainFrame::OpenFolder() {
	wxDirDialog dlg(this, "Choose the folder of preset .xml files", settings.LastFolder(),
					wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
	if (dlg.ShowModal() != wxID_OK)
		return;
	folder = dlg.GetPath();
	settings.SetLastFolder(folder);
	folderLabel->SetLabel(folder);
	rescanButton->Enable();
	GetMenuBar()->Enable(wxID_REFRESH, true);
	Scan();
}

void MainFrame::Scan() {
	if (folder.empty())
		return;
	wxBusyCursor busy;
	rows = ScanFolder(folder);
	FillList();
}

void MainFrame::FillList() {
	presetList->Freeze();
	presetList->DeleteAllItems();

	std::set<wxString> files;
	int ok = 0, empty = 0, invalid = 0;
	long index = 0;
	for (const PresetRow& row : rows) {
		presetList->InsertItem(index, row.fileName);
		presetList->SetItem(index, ColPreset, row.presetName);
		presetList->SetItem(index, ColBodyType, BodyTypeLabel(row.bodyType));
		presetList->SetItem(index, ColStatus, StatusLabel(row.status));
		presetList->SetItem(index, ColDetails, row.details);
		if (row.status == PresetStatus::Invalid)
			presetList->SetItemTextColour(index, *wxRED);
		else if (row.status == PresetStatus::Empty)
			presetList->SetItemTextColour(index, wxColour(128, 128, 128));
		++index;

		files.insert(row.fileName);
		switch (row.status) {
			case PresetStatus::OK: ++ok; break;
			case PresetStatus::Empty: ++empty; break;
			case PresetStatus::Invalid: ++invalid; break;
		}
	}

	presetList->Thaw();
	SetStatusText(wxString::Format("%zu files: %d OK, %d Empty, %d Invalid", files.size(), ok, empty, invalid), 0);
}

void MainFrame::OnOpenFolder(wxCommandEvent&) {
	OpenFolder();
}

void MainFrame::OnRescan(wxCommandEvent&) {
	Scan();
}

void MainFrame::OnExit(wxCommandEvent&) {
	Close(true);
}
