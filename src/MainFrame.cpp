#include "MainFrame.h"

#include "Rename.h"
#include "RenameDialog.h"
#include "SettingsDialog.h"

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
#include <wx/textctrl.h>
#include <wx/utils.h>

#include <algorithm>
#include <map>
#include <numeric>
#include <set>

namespace {

enum Column { ColFile, ColPreset, ColBodyType, ColCategory, ColStatus, ColDetails, ColCount };

const char* const kDefaultBody = "CBBE 3BBB Body Amazing";

// Context menu ids: one per category, then "use the sorter's category".
const int kIdCategoryFirst = wxID_HIGHEST + 100;
const int kIdCategoryClear = kIdCategoryFirst + 9;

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
	: wxFrame(nullptr, wxID_ANY, "bodyslide-XML-tool", wxDefaultPosition, wxSize(1400, 850))
	, progressTimer(this) {
	auto* fileMenu = new wxMenu;
	fileMenu->Append(wxID_OPEN, "&Open folder...\tCtrl+O");
	fileMenu->Append(wxID_REFRESH, "&Rescan\tF5");
	fileMenu->Enable(wxID_REFRESH, false);
	fileMenu->AppendSeparator();
	fileMenu->Append(wxID_PREFERENCES, "&Settings...");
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

	auto* renameRow = new wxBoxSizer(wxHORIZONTAL);
	renameRow->Add(new wxStaticText(left, wxID_ANY, "Project name:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	projectText = new wxTextCtrl(left, wxID_ANY, settings.ProjectName(), wxDefaultPosition, wxSize(200, -1));
	renameRow->Add(projectText, 0, wxRIGHT, 6);
	renameButton = new wxButton(left, wxID_ANY, "Rename...");
	renameButton->Disable();
	renameRow->Add(renameButton, 0);
	leftSizer->Add(renameRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

	presetList = new wxListCtrl(left, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT);
	presetList->AppendColumn("File", wxLIST_FORMAT_LEFT, 200);
	presetList->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 160);
	presetList->AppendColumn("Body type", wxLIST_FORMAT_LEFT, 75);
	presetList->AppendColumn("Category", wxLIST_FORMAT_LEFT, 85);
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
	Bind(wxEVT_MENU, &MainFrame::OnSettings, this, wxID_PREFERENCES);
	Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
	Bind(wxEVT_TIMER, &MainFrame::OnProgressTimer, this);
	bodyChoice->Bind(wxEVT_CHOICE, &MainFrame::OnBodyChanged, this);
	presetList->Bind(wxEVT_LIST_COL_CLICK, &MainFrame::OnColumnClick, this);
	presetList->Bind(wxEVT_CONTEXT_MENU, &MainFrame::OnListContextMenu, this);
	renameButton->Bind(wxEVT_BUTTON, &MainFrame::OnRename, this);

	// After the window is up, so the picker opens over it.
	CallAfter(&MainFrame::CheckGame);
}

MainFrame::~MainFrame() {
	StopSort();
}

// SPEC.md "Game data": the game executable is picked on first run and saved in the ini.
// The tool only reads under the game folder.
void MainFrame::CheckGame() {
	wxString exe = settings.GamePath();
	if (exe.empty() || !wxFileName::FileExists(exe)) {
		wxFileDialog dlg(this, "Choose the game executable (SkyrimSE.exe)", wxEmptyString, "SkyrimSE.exe",
						 "SkyrimSE.exe|SkyrimSE.exe|Programs (*.exe)|*.exe", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
		if (dlg.ShowModal() != wxID_OK) {
			SetStatusText("No game chosen; pick it in File > Settings", 1);
			return;
		}
		exe = dlg.GetPath();
		settings.SetGamePath(exe);
	}
	CheckBodySlideFolder();
	LoadBodies();
}

void MainFrame::CheckBodySlideFolder() {
	SetStatusText("Game: " + settings.GamePath(), 1);
	const wxString dir = settings.BodySlideDir();
	if (!wxFileName::DirExists(dir))
		wxMessageBox("The BodySlide folder was not found.\n\nLooked for:\n" + dir, "bodyslide-XML-tool",
					 wxOK | wxICON_WARNING, this);
}

// SPEC.md "Body": only slider sets that build femalebody; default CBBE 3BBB Body Amazing, remembered in the ini.
void MainFrame::LoadBodies() {
	const wxString dir = settings.BodySlideDir();
	{
		wxBusyCursor busy;
		bodies = dir.empty() ? std::vector<BodyEntry>() : FindBodies(dir.ToUTF8().data());
	}

	bodyChoice->Clear();
	for (const BodyEntry& body : bodies)
		bodyChoice->Append(wxString::FromUTF8(body.setName));
	bodyChoice->Enable(!bodies.empty());
	if (bodies.empty()) {
		if (wxFileName::DirExists(dir))
			wxMessageBox("No slider set that builds femalebody was found.\n\nLooked in:\n" + dir + "\\SliderSets",
						 "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
		return;
	}

	int pick = bodyChoice->FindString(settings.Body(), true);
	if (pick == wxNOT_FOUND)
		pick = bodyChoice->FindString(kDefaultBody, true);
	bodyChoice->SetSelection(pick == wxNOT_FOUND ? 0 : pick);
	StartSort();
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
	StopSort();
	rows.clear(); // Another folder: nothing carries over
	Scan();
}

void MainFrame::Scan() {
	if (folder.empty())
		return;
	StopSort();

	// Categories set by hand survive a Rescan while the file and preset name stay the same.
	std::map<std::pair<wxString, wxString>, wxString> byUser;
	for (const PresetRow& row : rows)
		if (row.categorySetByUser)
			byUser[{row.fileName, row.presetName}] = row.category;
	{
		wxBusyCursor busy;
		rows = ScanFolder(folder, settings.LogPath().ToStdWstring());
	}
	for (PresetRow& row : rows) {
		auto it = byUser.find({row.fileName, row.presetName});
		if (it != byUser.end() && IsSortable(row)) {
			row.categorySetByUser = true;
			row.category = it->second;
		}
	}
	SortOrder();
	FillList();
	StartSort();
}

void MainFrame::StartSort() {
	StopSort();

	size_t total = 0;
	for (PresetRow& row : rows) {
		row.sorterCategory.clear();
		if (!row.categorySetByUser)
			row.category.clear();
		if (IsSortable(row))
			++total;
	}

	const int pick = bodyChoice->GetSelection();
	if (total == 0 || pick == wxNOT_FOUND || pick >= static_cast<int>(bodies.size())) {
		FillList();
		return;
	}
	FillList();

	const BodyEntry body = bodies[pick];
	const std::string bodySlideDir{settings.BodySlideDir().ToUTF8()};
	const int generation = ++sortGeneration;
	sortCancel = false;
	sortDone = 0;
	sortTotal = total;
	sorting = true;
	progressTimer.Start(200);
	UpdateSummary();

	sortThread = std::thread([this, generation, rowsCopy = rows, body, bodySlideDir, oldModel = model, oldBody = modelBody]() {
		std::shared_ptr<BodyModel> useModel = oldModel;
		std::string error;
		if (!useModel || oldBody != body.setName) {
			useModel = std::make_shared<BodyModel>();
			if (!useModel->Load(bodySlideDir, body, error))
				useModel.reset();
		}
		std::vector<SortResult> results;
		if (useModel && !sortCancel)
			results = SortRows(*useModel, rowsCopy, sortDone, sortCancel);
		if (sortCancel)
			return;
		CallAfter([this, generation, useModel, name = body.setName, results, error]() {
			OnSortDone(generation, useModel, name, results, error);
		});
	});
}

void MainFrame::StopSort() {
	if (sortThread.joinable()) {
		sortCancel = true;
		sortThread.join();
	}
	sorting = false;
	progressTimer.Stop();
}

void MainFrame::OnSortDone(int generation, std::shared_ptr<BodyModel> newModel, std::string newModelBody,
						   std::vector<SortResult> results, std::string error) {
	if (generation != sortGeneration)
		return; // A newer scan or sort replaced this one
	StopSort();

	if (!newModel) {
		UpdateSummary();
		wxMessageBox("The body could not be loaded, so nothing was sorted.\n\n" + wxString::FromUTF8(error),
					 "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
		return;
	}
	model = newModel;
	modelBody = newModelBody;

	for (size_t i = 0; i < rows.size() && i < results.size(); i++) {
		if (!results[i].measured)
			continue;
		rows[i].sorterCategory = results[i].category;
		if (!rows[i].categorySetByUser)
			rows[i].category = rows[i].sorterCategory;
	}
	if (sortColumn == ColCategory)
		SortOrder();
	FillList();
}

void MainFrame::FillList() {
	presetList->Freeze();
	presetList->DeleteAllItems();
	for (long item = 0; item < static_cast<long>(order.size()); item++) {
		const PresetRow& row = rows[order[item]];
		presetList->InsertItem(item, row.fileName);
		presetList->SetItemData(item, static_cast<long>(order[item]));
		UpdateRowItem(item, row);
	}
	presetList->Thaw();
	UpdateSummary();
}

void MainFrame::UpdateRowItem(long item, const PresetRow& row) {
	for (int col = ColPreset; col < ColCount; col++)
		presetList->SetItem(item, col, ColumnText(row, col));
	if (row.status == PresetStatus::Invalid)
		presetList->SetItemTextColour(item, *wxRED);
	else if (row.status == PresetStatus::MultiBody)
		presetList->SetItemTextColour(item, wxColour(200, 100, 0));
	else if (row.status == PresetStatus::Empty)
		presetList->SetItemTextColour(item, wxColour(128, 128, 128));
	else if (row.categorySetByUser)
		presetList->SetItemTextColour(item, *wxBLUE);
	else
		presetList->SetItemTextColour(item, presetList->GetTextColour());
}

void MainFrame::UpdateSummary() {
	UpdateRenameButton();
	if (rows.empty() && folder.empty()) {
		SetStatusText("No folder open", 0);
		return;
	}
	std::set<wxString> files;
	int ok = 0, empty = 0, invalid = 0, multi = 0, sorted = 0, byUser = 0;
	for (const PresetRow& row : rows) {
		files.insert(row.fileName);
		switch (row.status) {
			case PresetStatus::OK: ++ok; break;
			case PresetStatus::Empty: ++empty; break;
			case PresetStatus::Invalid: ++invalid; break;
			case PresetStatus::MultiBody: ++multi; break;
		}
		if (!row.category.empty())
			++sorted;
		if (row.categorySetByUser)
			++byUser;
	}
	wxString text = wxString::Format("%zu files: %d OK, %d Empty, %d Invalid", files.size(), ok, empty, invalid);
	if (multi > 0)
		text += wxString::Format(", %d Multi Body", multi);
	if (sorting)
		text += wxString::Format("  |  Sorting %zu / %zu...", sortDone.load(), sortTotal);
	else if (sorted > 0)
		text += wxString::Format("  |  %d sorted, %d set by you", sorted, byUser);
	SetStatusText(text, 0);
}

wxString MainFrame::ColumnText(const PresetRow& row, int column) const {
	switch (column) {
		case ColFile: return row.fileName;
		case ColPreset: return row.presetName;
		case ColBodyType: return BodyTypeLabel(row.bodyType);
		case ColCategory: return row.category;
		case ColStatus: return StatusLabel(row.status);
		case ColDetails: return row.details;
		default: return wxString();
	}
}

// Display order by the clicked column; blanks always last, ties keep file order.
void MainFrame::SortOrder() {
	order.resize(rows.size());
	std::iota(order.begin(), order.end(), size_t(0));
	if (sortColumn < 0)
		return;
	std::stable_sort(order.begin(), order.end(), [this](size_t a, size_t b) {
		const wxString ta = ColumnText(rows[a], sortColumn);
		const wxString tb = ColumnText(rows[b], sortColumn);
		if (ta.empty() != tb.empty())
			return tb.empty();
		const int cmp = ta.CmpNoCase(tb);
		return sortAscending ? cmp < 0 : cmp > 0;
	});
}

std::vector<size_t> MainFrame::SelectedRows() const {
	std::vector<size_t> out;
	for (long item = presetList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); item != -1;
		 item = presetList->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
		out.push_back(static_cast<size_t>(presetList->GetItemData(item)));
	return out;
}

void MainFrame::OnOpenFolder(wxCommandEvent&) {
	OpenFolder();
}

void MainFrame::OnRescan(wxCommandEvent&) {
	Scan();
}

void MainFrame::OnSettings(wxCommandEvent&) {
	SettingsDialog dlg(this, settings.GamePath());
	if (dlg.ShowModal() != wxID_OK || dlg.GamePath() == settings.GamePath())
		return;
	StopSort();
	settings.SetGamePath(dlg.GamePath());
	model.reset(); // Another game: its own body files
	modelBody.clear();
	CheckBodySlideFolder();
	LoadBodies();
}

void MainFrame::OnExit(wxCommandEvent&) {
	Close(true);
}

// Another body: every preset is sorted again and categories set by hand are dropped.
void MainFrame::OnBodyChanged(wxCommandEvent&) {
	const int pick = bodyChoice->GetSelection();
	if (pick == wxNOT_FOUND)
		return;
	settings.SetBody(bodyChoice->GetString(pick));
	for (PresetRow& row : rows)
		row.categorySetByUser = false;
	StartSort();
}

void MainFrame::OnColumnClick(wxListEvent& event) {
	const int col = event.GetColumn();
	if (col < 0)
		return;
	if (col == sortColumn)
		sortAscending = !sortAscending;
	else {
		sortColumn = col;
		sortAscending = true;
	}
	presetList->ShowSortIndicator(sortColumn, sortAscending);
	SortOrder();
	FillList();
}

// Right-click: set the category of every selected CBBE preset at once.
void MainFrame::OnListContextMenu(wxContextMenuEvent&) {
	std::vector<size_t> selected;
	for (size_t index : SelectedRows())
		if (IsSortable(rows[index]))
			selected.push_back(index);
	if (selected.empty())
		return;

	wxMenu menu;
	menu.Append(wxID_NONE, wxString::Format("Set category of %zu presets:", selected.size()))->Enable(false);
	for (int i = 0; i < 9; i++)
		menu.Append(kIdCategoryFirst + i, kCategoryNames[i]);
	menu.AppendSeparator();
	menu.Append(kIdCategoryClear, "Use the sorter's category");

	const int id = presetList->GetPopupMenuSelectionFromUser(menu);
	if (id < kIdCategoryFirst || id > kIdCategoryClear)
		return;

	for (size_t index : selected) {
		PresetRow& row = rows[index];
		if (id == kIdCategoryClear) {
			row.categorySetByUser = false;
			row.category = row.sorterCategory;
		}
		else {
			row.categorySetByUser = true;
			row.category = kCategoryNames[id - kIdCategoryFirst];
		}
	}
	for (long item = 0; item < presetList->GetItemCount(); item++)
		UpdateRowItem(item, rows[static_cast<size_t>(presetList->GetItemData(item))]);
	UpdateSummary();
}

void MainFrame::OnProgressTimer(wxTimerEvent&) {
	UpdateSummary();
}

void MainFrame::UpdateRenameButton() {
	if (renameButton)
		renameButton->Enable(!folder.empty() && !rows.empty() && !sorting);
}

// SPEC.md "4. Rename": dry run first, then one Rename button; rescans afterwards.
void MainFrame::OnRename(wxCommandEvent&) {
	if (folder.empty() || sorting)
		return;
	settings.SetProjectName(projectText->GetValue().Strip(wxString::both));

	const RenamePlan plan = PlanRename(folder, rows, projectText->GetValue());
	RenameDialog dlg(this, plan);
	if (dlg.ShowModal() != wxID_OK)
		return;

	RenameOutcome outcome;
	{
		wxBusyCursor busy;
		outcome = ApplyRename(folder, plan, rows, settings.LogPath().ToStdWstring());
	}

	wxString text = wxString::Format("%d files written, %d originals sent to the Recycle Bin.", outcome.filesWritten,
									 outcome.filesRecycled);
	if (!outcome.errors.empty()) {
		text += wxString::Format("\n\n%zu files were left as they were:", outcome.errors.size());
		for (const wxString& e : outcome.errors)
			text += "\n- " + e;
	}
	wxMessageBox(text, "Rename", wxOK | (outcome.errors.empty() ? wxICON_INFORMATION : wxICON_WARNING), this);
	Scan();
}
