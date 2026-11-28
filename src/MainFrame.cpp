#include "MainFrame.h"

#include "AdjustTab.h"
#include "CleanNames.h"
#include "Duplicates.h"
#include "Undo.h"
#include "Version.h"
#include "DuplicatesTab.h"
#include "GameSetup.h"
#include "PresetFile.h"
#include "PreviewTab.h"
#include "Rename.h"
#include "RenameDialog.h"
#include "SettingsDialog.h"
#include "SortRulesDialog.h"
#include "Theme.h"
#include "VirtualList.h"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/iconbndl.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <numeric>
#include <set>

namespace {

enum Column { ColFile, ColPreset, ColBodyType, ColCategory, ColStatus, ColDetails, ColCount };

const char* const kDefaultBody = "CBBE 3BBB Body Amazing";

// Context menu ids: one per category, "use the sorter's category", then delete.
const int kIdCategoryFirst = wxID_HIGHEST + 100;
const int kIdCategoryClear = kIdCategoryFirst + 9;
const int kIdDelete = kIdCategoryFirst + 10;
const int kIdCleanFileName = kIdCategoryFirst + 11;
const int kIdPresetNameFromFile = kIdCategoryFirst + 12;
const int kIdRenameFile = kIdCategoryFirst + 13;
const int kIdSplit = kIdCategoryFirst + 14;
const int kIdBodyFirst = kIdCategoryFirst + 20; // One per body in the dropdown

enum StatusField { StatusSummary, StatusPreview, StatusGame };

} // namespace

MainFrame::MainFrame()
	: wxFrame(nullptr, wxID_ANY, "bodyslide-XML-tool " BSXT_VERSION_SHORT, wxDefaultPosition, wxSize(1400, 850))
	, progressTimer(this) {
	SetIcons(wxIconBundle("appicon", nullptr)); // Every size in res/app.ico (app.rc): title bar and taskbar
	auto* fileMenu = new wxMenu;
	fileMenu->Append(wxID_OPEN, "&Open folder...\tCtrl+O");
	fileMenu->Append(wxID_REFRESH, "&Rescan\tF5");
	fileMenu->Enable(wxID_REFRESH, false);
	fileMenu->AppendSeparator();
	fileMenu->Append(wxID_PREFERENCES, "&Settings...");
	fileMenu->AppendSeparator();
	fileMenu->Append(wxID_EXIT, "E&xit");
	auto* editMenu = new wxMenu;
	editMenu->Append(wxID_UNDO, "&Undo\tCtrl+Z");
	editMenu->Append(wxID_REDO, "&Redo\tCtrl+Y");
	auto* menuBar = new wxMenuBar;
	menuBar->Append(fileMenu, "&File");
	menuBar->Append(editMenu, "&Edit");
	SetMenuBar(menuBar);
	UpdateUndoMenu();

	// SPEC.md: two tabs. Presets: open, sort, remediate, rename. Preview: the two views.
	auto* notebook = new wxNotebook(this, wxID_ANY);
	auto* left = new wxPanel(notebook);
	auto* leftSizer = new wxBoxSizer(wxVERTICAL);

	auto* folderRow = new wxBoxSizer(wxHORIZONTAL);
	folderRow->Add(new wxButton(left, wxID_OPEN, "Open folder..."), 0, wxRIGHT, 6);
	rescanButton = new wxButton(left, wxID_REFRESH, "Rescan");
	rescanButton->Disable();
	folderRow->Add(rescanButton, 0, wxRIGHT, 6);
	folderLabel = new wxStaticText(left, wxID_ANY, "No folder open", wxDefaultPosition, wxDefaultSize,
								   wxST_ELLIPSIZE_MIDDLE);
	folderRow->Add(folderLabel, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
	folderRow->Add(new wxStaticText(left, wxID_ANY, "Body:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	bodyChoice = new wxChoice(left, wxID_ANY, wxDefaultPosition, wxSize(260, -1));
	bodyChoice->Disable();
	folderRow->Add(bodyChoice, 0);
	leftSizer->Add(folderRow, 0, wxEXPAND | wxALL, 6);

	auto* renameRow = new wxBoxSizer(wxHORIZONTAL);
	renameRow->Add(new wxStaticText(left, wxID_ANY, "Project name:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	projectText = new wxTextCtrl(left, wxID_ANY, settings.ProjectName(), wxDefaultPosition, wxSize(200, -1));
	renameRow->Add(projectText, 0, wxRIGHT, 6);
	renameButton = new wxButton(left, wxID_ANY, "Rename...");
	renameButton->Disable();
	renameRow->Add(renameButton, 0, wxRIGHT, 18);
	sortRulesButton = new wxButton(left, wxID_ANY, "Sort rules...");
	sortRulesButton->Disable();
	renameRow->Add(sortRulesButton, 0, wxRIGHT, 18);
	renameRow->Add(new wxStaticText(left, wxID_ANY, "Filter:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	filterBox = new wxTextCtrl(left, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(240, -1), wxTE_PROCESS_ENTER);
	filterBox->SetHint("Preset or file name, then Enter");
	filterBox->Bind(wxEVT_TEXT_ENTER, &MainFrame::OnFilter, this);
	renameRow->Add(filterBox, 0);
	leftSizer->Add(renameRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

	presetList = new VirtualList(left, wxLC_EDIT_LABELS); // File column renamed in place (F2)
	presetList->itemText = [this](long item, long col) {
		return item >= 0 && static_cast<size_t>(item) < order.size() ? ColumnText(rows[order[item]], static_cast<int>(col)) : wxString();
	};
	presetList->itemAttr = [this](long item) {
		return item >= 0 && static_cast<size_t>(item) < order.size() ? RowAttr(rows[order[item]]) : nullptr;
	};
	attrInvalid.SetTextColour(Theme::InvalidText());
	attrMultiBody.SetTextColour(Theme::MultiBodyText());
	attrEmpty.SetTextColour(Theme::EmptyText());
	attrSetByUser.SetTextColour(Theme::SetByUserText());
	presetList->AppendColumn("File", wxLIST_FORMAT_LEFT, 300);
	presetList->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 260);
	presetList->AppendColumn("Body type", wxLIST_FORMAT_LEFT, 75);
	presetList->AppendColumn("Category", wxLIST_FORMAT_LEFT, 85);
	presetList->AppendColumn("Status", wxLIST_FORMAT_LEFT, 75);
	presetList->AppendColumn("Details", wxLIST_FORMAT_LEFT, 400);
	leftSizer->Add(presetList, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	left->SetSizer(leftSizer);
	notebook->AddPage(left, "Presets", true);

	preview = new PreviewTab(notebook);
	preview->SetRows(&rows);
	preview->onDelete = [this](const std::vector<size_t>& selected) { DeleteFilesOf(selected); };
	preview->onContextMenu = [this](wxWindow* where, const std::vector<size_t>& selected) { ShowRowMenu(where, selected); };
	preview->onStatus = [this](const wxString& text) { SetStatusText(text, StatusPreview); };
	notebook->AddPage(preview, "Preview");

	adjust = new AdjustTab(notebook);
	adjust->SetRows(&rows);
	adjust->onSave = [this](size_t index, int low, int high, bool as) { return SaveAdjustment(index, low, high, as); };
	adjust->onDelete = [this](const std::vector<size_t>& selected) { DeleteFilesOf(selected); };
	notebook->AddPage(adjust, "Adjust");
	notebook->Bind(wxEVT_NOTEBOOK_PAGE_CHANGING, [this, notebook](wxBookCtrlEvent& event) {
		if (event.GetOldSelection() != wxNOT_FOUND && notebook->GetPage(event.GetOldSelection()) == adjust) adjust->DiscardChanges();
		event.Skip();
	});

	duplicates = new DuplicatesTab(notebook);
	duplicates->SetRows(&rows);
	duplicates->onDelete = [this](const std::vector<size_t>& selected) { DeleteFilesOf(selected); };
	duplicates->onContextMenu = [this](wxWindow* where, const std::vector<size_t>& selected) { ShowRowMenu(where, selected); };
	notebook->AddPage(duplicates, "Duplicates");

	// Preview lighting: one setting for both tabs, saved in the ini.
	const Lighting lighting = LightingFromName(settings.PreviewLighting());
	preview->SetLighting(lighting);
	adjust->SetLighting(lighting);
	duplicates->SetLighting(lighting);
	auto lightingChanged = [this](Lighting l) {
		settings.SetPreviewLighting(LightingName(l));
		preview->SetLighting(l);
		adjust->SetLighting(l);
		duplicates->SetLighting(l);
	};
	preview->onLightingChanged = lightingChanged;
	duplicates->onLightingChanged = lightingChanged;

	CreateStatusBar(3);
	const int widths[3] = {-3, -3, -2};
	SetStatusWidths(3, widths);
	SetStatusText("No folder open", StatusSummary);

	std::string error;
	resourceDir = ExtractResources(error);
	if (resourceDir.empty())
		SetStatusText("Preview shaders couldn't be unpacked: " + wxString::FromUTF8(error), StatusPreview);

	Bind(wxEVT_MENU, &MainFrame::OnOpenFolder, this, wxID_OPEN);
	Bind(wxEVT_BUTTON, &MainFrame::OnOpenFolder, this, wxID_OPEN);
	Bind(wxEVT_MENU, &MainFrame::OnRescan, this, wxID_REFRESH);
	Bind(wxEVT_BUTTON, &MainFrame::OnRescan, this, wxID_REFRESH);
	Bind(wxEVT_MENU, &MainFrame::OnSettings, this, wxID_PREFERENCES);
	Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) { OnUndoRedo(true); }, wxID_UNDO);
	Bind(wxEVT_MENU, [this](wxCommandEvent&) { OnUndoRedo(false); }, wxID_REDO);
	Bind(wxEVT_TIMER, &MainFrame::OnProgressTimer, this);
	bodyChoice->Bind(wxEVT_CHOICE, &MainFrame::OnBodyChanged, this);
	preview->BodyChoice()->Bind(wxEVT_CHOICE, &MainFrame::OnBodyChanged, this);
	presetList->Bind(wxEVT_LIST_KEY_DOWN, &MainFrame::OnListKeyDown, this);
	presetList->Bind(wxEVT_LIST_ITEM_ACTIVATED, &MainFrame::OnListActivated, this);
	presetList->Bind(wxEVT_LIST_COL_CLICK, &MainFrame::OnColumnClick, this);
	presetList->Bind(wxEVT_CONTEXT_MENU, &MainFrame::OnListContextMenu, this);
	presetList->Bind(wxEVT_LIST_BEGIN_LABEL_EDIT, &MainFrame::OnBeginRename, this);
	presetList->Bind(wxEVT_LIST_END_LABEL_EDIT, &MainFrame::OnEndRename, this);
	renameButton->Bind(wxEVT_BUTTON, &MainFrame::OnRename, this);
	sortRulesButton->Bind(wxEVT_BUTTON, &MainFrame::OnSortRules, this);

	// After the window is up, so the picker opens over it.
	CallAfter(&MainFrame::CheckGame);
}

MainFrame::~MainFrame() {
	StopSort();
	StopDuplicates();
}

// SPEC.md "Game data": the game executable is picked on first run and saved in the ini.
// The tool only reads under the game folder.
void MainFrame::CheckGame() {
	wxString exe = settings.GamePath();
	if (exe.empty() || !wxFileName::FileExists(exe)) {
		wxFileDialog dlg(this, "Choose the game executable (SkyrimSE.exe)", wxEmptyString, "SkyrimSE.exe",
						 "SkyrimSE.exe|SkyrimSE.exe|Programs (*.exe)|*.exe", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
		if (dlg.ShowModal() != wxID_OK) {
			SetStatusText("No game chosen; pick it in File > Settings", StatusGame);
			return;
		}
		exe = dlg.GetPath();
		settings.SetGamePath(exe);
	}
	CheckBodySlideFolder();
	LoadBodies();
}

void MainFrame::CheckBodySlideFolder() {
	SetStatusText("Game: " + settings.GamePath(), StatusGame);
	{
		wxBusyCursor busy;
		SetupGame(settings.GamePath(), resourceDir); // Data folder and .bsa archives for the preview
	}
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

	for (wxChoice* choice : {bodyChoice, preview->BodyChoice()}) {
		choice->Clear();
		for (const BodyEntry& body : bodies)
			choice->Append(wxString::FromUTF8(body.setName));
		choice->Enable(!bodies.empty());
	}
	if (bodies.empty()) {
		model.reset();
		modelBody.clear();
		preview->SetModel(nullptr);
		adjust->SetModel(nullptr);
		if (wxFileName::DirExists(dir))
			wxMessageBox("No slider set that builds femalebody was found.\n\nLooked in:\n" + dir + "\\SliderSets",
						 "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
		return;
	}

	int pick = bodyChoice->FindString(settings.Body(), true);
	if (pick == wxNOT_FOUND)
		pick = bodyChoice->FindString(kDefaultBody, true);
	bodyChoice->SetSelection(pick == wxNOT_FOUND ? 0 : pick);
	preview->BodyChoice()->SetSelection(bodyChoice->GetSelection());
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
	undoSteps.clear();
	redoSteps.clear();
	snapshot.clear();
	UpdateUndoMenu();
	duplicates->ResetScale();
	Scan();
}

void MainFrame::Scan() {
	if (folder.empty())
		return;
	StopSort();
	StopDuplicates("Comparing after sorting...");

	// Categories set by hand survive a Rescan while the file and preset name stay the same.
	// After an undo or redo they are the step's own instead.
	const HandCategories byUser = restoreCategories ? *restoreCategories : HandCategoriesOf(rows);
	{
		wxBusyCursor busy;
		rows = ScanFolder(folder, settings.LogPath().ToStdWstring());
		MarkNames(rows);
	}
	for (PresetRow& row : rows) {
		auto it = byUser.find({row.fileName, row.presetName});
		if (it != byUser.end() && IsSortable(row)) {
			row.categorySetByUser = true;
			row.category = it->second;
		}
	}
	SortOrder();
	StartSort(); // Fills the lists
}

// The selected body, loaded on this thread (a tenth of a second) and shared by sorting and preview.
bool MainFrame::EnsureModel() {
	const int pick = bodyChoice->GetSelection();
	if (pick == wxNOT_FOUND || pick >= static_cast<int>(bodies.size()))
		return false;
	const BodyEntry& body = bodies[pick];
	if (model && modelBody == body.setName)
		return true;

	auto loaded = std::make_shared<BodyModel>();
	std::string error;
	bool ok;
	{
		wxBusyCursor busy;
		ok = loaded->Load(std::string(settings.BodySlideDir().ToUTF8()), body, error);
	}
	if (!ok) {
		model.reset();
		modelBody.clear();
		preview->SetModel(nullptr);
		adjust->SetModel(nullptr);
		duplicates->SetModel(nullptr);
		StopDuplicates("No body loaded");
		wxMessageBox("The body could not be loaded, so nothing can be sorted or previewed.\n\n" + wxString::FromUTF8(error),
					 "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
		return false;
	}
	model = loaded;
	modelBody = body.setName;
	preview->SetModel(model);
	adjust->SetModel(model);
	duplicates->SetModel(model);
	StopDuplicates("Comparing after sorting...");
	return true;
}

void MainFrame::StartSort() {
	StopSort();

	size_t total = 0;
	for (PresetRow& row : rows) {
		row.sorterCategory.clear();
		row.measurements = PresetRow::Measurements();
		if (!row.categorySetByUser)
			row.category.clear();
		if (IsSortable(row))
			++total;
	}

	if (!EnsureModel() || total == 0) {
		FillList();
		return;
	}
	FillList();

	const int generation = ++sortGeneration;
	sortCancel = false;
	sortDone = 0;
	sortTotal = total;
	sorting = true;
	progressTimer.Start(200);
	UpdateSummary();

	sortThread = std::thread([this, generation, rowsCopy = rows, useModel = model, thresholds = settings.SortThresholds()]() {
		std::vector<SortResult> results = SortRows(*useModel, rowsCopy, sortDone, sortCancel, thresholds);
		if (sortCancel)
			return;
		CallAfter([this, generation, results]() { OnSortDone(generation, results); });
	});
}

void MainFrame::StopSort() {
	if (sortThread.joinable()) {
		sortCancel = true;
		sortThread.join();
	}
	sorting = false;
	if (!comparing)
		progressTimer.Stop();
}

void MainFrame::OnSortDone(int generation, std::vector<SortResult> results) {
	if (generation != sortGeneration)
		return; // A newer scan or sort replaced this one
	StopSort();

	for (size_t i = 0; i < rows.size() && i < results.size(); i++) {
		if (!results[i].measured)
			continue;
		rows[i].sorterCategory = results[i].category;
		if (!rows[i].categorySetByUser)
			rows[i].category = rows[i].sorterCategory;
		const BodyFeatures& f = results[i].features;
		rows[i].measurements = {true, f.bust, f.waist, f.hips, f.thigh, f.arm, f.muscle};
	}
	if (sortColumn == ColCategory)
		SortOrder();
	FillList();
	StartDuplicates();
}

void MainFrame::FillList() {
	RefreshPresetList({});
	preview->RefreshList();
	adjust->RefreshList();
	duplicates->RefreshList();
	UpdateSummary();
}

bool MainFrame::SaveAdjustment(size_t index, int low, int high, bool saveAs) {
	if (!model || index >= rows.size() || folder.empty()) return false;
	const PresetRow row = rows[index];
	std::error_code ec;
	const auto destination = std::filesystem::weakly_canonical(std::filesystem::path(folder.ToStdWstring()), ec);
	if (ec) { wxMessageBox("Cannot resolve the preset folder.", "Adjust", wxOK | wxICON_ERROR, this); return false; }
	const auto game = std::filesystem::weakly_canonical(std::filesystem::path(settings.GamePath().ToStdWstring()).parent_path(), ec);
	if (ec || settings.GamePath().empty()) { wxMessageBox("Cannot resolve the game folder.", "Adjust", wxOK | wxICON_ERROR, this); return false; }
	auto dirIt = destination.begin();
	bool withinGame = true;
	for (auto gameIt = game.begin(); gameIt != game.end(); ++gameIt, ++dirIt) {
		if (dirIt == destination.end() || wxString(dirIt->wstring()).CmpNoCase(wxString(gameIt->wstring())) != 0) { withinGame = false; break; }
	}
	if (withinGame) { wxMessageBox("The game folder is read only. Open a preset folder outside it to save adjustments.", "Adjust", wxOK | wxICON_WARNING, this); return false; }

	const auto current = ScanFile(folder, row.fileName);
	if (row.presetIndex < 0 || static_cast<size_t>(row.presetIndex) >= current.size() ||
		current[row.presetIndex].presetName != row.presetName || current[row.presetIndex].small != row.small || current[row.presetIndex].big != row.big) {
		wxMessageBox("The preset has changed on disk. Rescan before saving.", "Adjust", wxOK | wxICON_WARNING, this);
		return false;
	}
	const wxString source = wxFileName(folder, row.fileName).GetFullPath();
	wxString target = source;
	if (saveAs) {
		wxFileDialog dialog(this, "Save adjusted preset", folder, row.presetName + ".xml", "XML files (*.xml)|*.xml", wxFD_SAVE);
		if (dialog.ShowModal() != wxID_OK) return false;
		target = dialog.GetPath();
		const auto targetDir = std::filesystem::weakly_canonical(std::filesystem::path(target.ToStdWstring()).parent_path(), ec);
		if (ec || wxString(targetDir.wstring()).CmpNoCase(wxString(destination.wstring())) != 0) {
			wxMessageBox("Save As must use the open preset folder.", "Adjust", wxOK | wxICON_WARNING, this);
			return false;
		}
		if (wxFileName::FileExists(target)) { wxMessageBox("That file already exists; choose a different name.", "Adjust", wxOK | wxICON_WARNING, this); return false; }
	}
	std::string data, output, error;
	if (!ReadFileBytes(source.ToStdWstring(), data)) { wxMessageBox("Cannot read the preset file.", "Adjust", wxOK | wxICON_ERROR, this); return false; }
	const auto small = low == 0 ? row.small : model->ValuesAtWeight(row.small, row.big, static_cast<float>(low), false);
	const auto big = high == 100 ? row.big : model->ValuesAtWeight(row.small, row.big, static_cast<float>(high), true);
	if (!DataWithSliderValues(data, static_cast<size_t>(row.presetIndex), small, big, output, error)) {
		wxMessageBox(wxString::FromUTF8(error), "Adjust", wxOK | wxICON_ERROR, this); return false;
	}
	if (saveAs) {
		std::vector<PresetBlock> blocks;
		if (!FindPresetBlocks(output, blocks, error) || static_cast<size_t>(row.presetIndex) >= blocks.size()) return false;
		output = SplitFile(output, blocks, static_cast<size_t>(row.presetIndex), std::string(wxFileName(target).GetName().ToUTF8()));
		if (!VerifyPresetData(output, 1, nullptr, error)) { wxMessageBox(wxString::FromUTF8(error), "Adjust", wxOK | wxICON_ERROR, this); return false; }
	}
	StopSort();
	StopDuplicates("Comparing after sorting...");
	BeginStep(true);
	const bool written = WriteFileSafely(target.ToStdWstring(), output, !saveAs, error);
	EndStep(saveAs ? "Save adjusted preset as" : "Save adjusted preset");
	if (!written) { wxMessageBox(wxString::FromUTF8(error), "Adjust", wxOK | wxICON_ERROR, this); StartSort(); return false; }
	AppendLog(settings.LogPath().ToStdWstring(), {{std::string(folder.ToUTF8()), std::string(row.fileName.ToUTF8()), std::string(row.presetName.ToUTF8()), std::string(wxFileName(target).GetFullName().ToUTF8()), std::string(row.category.ToUTF8()), row.categorySetByUser, saveAs ? "adjust save as" : "adjust save"}});
	CallAfter(&MainFrame::Scan);
	return true;
}

// The list asks for the rows on screen only (VirtualList), so this is cheap for any number of rows.
// `keepRows`: row indices to select again (taken before re-sorting `order`).
void MainFrame::RefreshPresetList(const std::vector<size_t>& keepRows) {
	presetList->ClearSelection();
	presetList->Reload(static_cast<long>(order.size()));
	if (keepRows.empty())
		return;
	std::vector<long> itemOf(rows.size(), -1);
	for (size_t item = 0; item < order.size(); item++)
		itemOf[order[item]] = static_cast<long>(item);
	long first = -1;
	for (size_t row : keepRows)
		if (row < itemOf.size() && itemOf[row] >= 0) {
			presetList->SetItemState(itemOf[row], wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
			if (first < 0 || itemOf[row] < first)
				first = itemOf[row];
		}
	if (first >= 0) {
		presetList->SetItemState(first, wxLIST_STATE_FOCUSED, wxLIST_STATE_FOCUSED);
		presetList->EnsureVisible(first);
	}
}

wxItemAttr* MainFrame::RowAttr(const PresetRow& row) {
	wxItemAttr* text = nullptr; // The list's own colour, drawn by Windows
	if (row.status == PresetStatus::Invalid)
		text = &attrInvalid;
	else if (row.status == PresetStatus::MultiBody)
		text = &attrMultiBody;
	else if (row.status == PresetStatus::Empty)
		text = &attrEmpty;
	else if (row.categorySetByUser)
		text = &attrSetByUser;
	if (!row.goofyName)
		return text;
	// Goofy names: shaded background, the text colour still says the rest.
	attrRow = text ? *text : wxItemAttr();
	attrRow.SetBackgroundColour(Theme::AlternateGroupBackground());
	return &attrRow;
}

void MainFrame::UpdateSummary() {
	UpdateRenameButton();
	if (rows.empty() && folder.empty()) {
		SetStatusText("No folder open", StatusSummary);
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
	if (!filterText.empty())
		text += wxString::Format("  |  filter: %zu of %zu rows shown", order.size(), rows.size());
	SetStatusText(text, StatusSummary);
}

wxString MainFrame::ColumnText(const PresetRow& row, int column) const {
	switch (column) {
		case ColFile: return row.fileName;
		case ColPreset: return row.presetName;
		case ColBodyType: return BodyTypeLabel(row.bodyType);
		case ColCategory: return row.category;
		case ColStatus: return StatusLabel(row.status);
		case ColDetails: {
			wxString text = row.details;
			auto add = [&text](const char* note) { text += (text.empty() ? "" : "; ") + wxString(note); };
			if (row.presetsInFile > 1)
				text += (text.empty() ? "" : "; ") + wxString::Format("File holds %d presets", row.presetsInFile);
			if (row.goofyName)
				add("Filename has goofy chars");
			if (row.presetNameDiffers)
				add("Preset name differs from file name");
			return text;
		}
		default: return wxString();
	}
}

// Filter box: the preset name or the file name contains the text, capitals ignored.
bool MainFrame::MatchesFilter(const PresetRow& row) const {
	return filterText.empty() || row.presetName.Lower().Contains(filterText) || row.fileName.Lower().Contains(filterText);
}

// Applied on Enter only. It hides rows from this list; Rename, Sort rules and the other tabs still see every row.
void MainFrame::OnFilter(wxCommandEvent&) {
	const wxString text = filterBox->GetValue().Strip(wxString::both).Lower();
	if (text == filterText)
		return;
	const std::vector<size_t> keep = SelectedRows();
	filterText = text;
	SortOrder();
	RefreshPresetList(keep);
	UpdateSummary();
}

// Display order by the clicked column; blanks always last, ties keep file order.
void MainFrame::SortOrder() {
	order.clear();
	for (size_t i = 0; i < rows.size(); i++)
		if (MatchesFilter(rows[i]))
			order.push_back(i);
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
	for (long item : presetList->SelectedItems())
		if (static_cast<size_t>(item) < order.size())
			out.push_back(order[item]);
	return out;
}

void MainFrame::OnOpenFolder(wxCommandEvent&) {
	adjust->DiscardChanges();
	OpenFolder();
}

void MainFrame::OnRescan(wxCommandEvent&) {
	adjust->DiscardChanges();
	Scan();
}

void MainFrame::OnSettings(wxCommandEvent&) {
	adjust->DiscardChanges();
	SettingsDialog dlg(this, settings.GamePath(), settings.Appearance());
	if (dlg.ShowModal() != wxID_OK)
		return;
	if (!dlg.Appearance().IsSameAs(settings.Appearance(), false)) {
		settings.SetAppearance(dlg.Appearance());
		wxMessageBox("The new appearance takes effect the next time the tool starts.", "Settings", wxOK | wxICON_INFORMATION, this);
	}
	if (dlg.GamePath() == settings.GamePath())
		return;
	StopSort();
	settings.SetGamePath(dlg.GamePath());
	model.reset(); // Another game: its own body files
	modelBody.clear();
	CheckBodySlideFolder();
	LoadBodies();
}

void MainFrame::OnExit(wxCommandEvent&) {
	Close();
}

// Another body: every preset is sorted again and categories set by hand are dropped.
void MainFrame::OnBodyChanged(wxCommandEvent& event) {
	adjust->DiscardChanges();
	const int pick = event.GetSelection();
	if (pick == wxNOT_FOUND)
		return;
	bodyChoice->SetSelection(pick);
	preview->BodyChoice()->SetSelection(pick);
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
	// Only this list changes order; the other tabs and their bodies stay as they are.
	const std::vector<size_t> keep = SelectedRows();
	SortOrder();
	RefreshPresetList(keep);
}

// Right-click on the Presets list.
void MainFrame::OnListContextMenu(wxContextMenuEvent&) {
	ShowRowMenu(presetList, SelectedRows());
}

// The right-click menu of both tabs: set the category of the selected CBBE presets, set the body
// (writes set=) of the selected Unknown presets, or recycle the selected files.
void MainFrame::ShowRowMenu(wxWindow* where, const std::vector<size_t>& all) {
	if (all.empty())
		return;
	std::vector<size_t> sortable, unknown;
	std::set<wxString> files, multiFiles;
	for (size_t index : all) {
		if (index >= rows.size())
			continue;
		const PresetRow& row = rows[index];
		if (IsSortable(row))
			sortable.push_back(index);
		if (row.bodyType == BodyType::Unknown && row.presetIndex >= 0 &&
			(row.status == PresetStatus::OK || row.status == PresetStatus::MultiBody))
			unknown.push_back(index);
		files.insert(row.fileName);
		if (row.presetsInFile > 1)
			multiFiles.insert(row.fileName);
	}

	wxMenu menu;
	if (!sortable.empty()) {
		menu.Append(wxID_NONE, wxString::Format("Set category of %zu CBBE presets:", sortable.size()))->Enable(false);
		for (int i = 0; i < 9; i++)
			menu.Append(kIdCategoryFirst + i, kCategoryNames[i]);
		menu.AppendSeparator();
		menu.Append(kIdCategoryClear, "Use the sorter's category");
		menu.AppendSeparator();
	}
	if (!unknown.empty() && !bodies.empty()) {
		auto* bodyMenu = new wxMenu;
		for (size_t i = 0; i < bodies.size(); i++)
			bodyMenu->Append(kIdBodyFirst + static_cast<int>(i), wxString::FromUTF8(bodies[i].setName));
		menu.AppendSubMenu(bodyMenu, wxString::Format("Set body of %zu Unknown presets (writes set=)", unknown.size()));
		menu.AppendSeparator();
	}
	if (where == presetList) {
		menu.Append(kIdRenameFile, "Rename file\tF2")->Enable(files.size() == 1);
		menu.AppendSeparator();
	}
	menu.Append(kIdCleanFileName, wxString::Format("Clean file name of %zu file(s)", files.size()));
	menu.Append(kIdPresetNameFromFile, wxString::Format("Set preset name to file name in %zu file(s)", files.size()));
	menu.Append(kIdSplit, "Split multi-preset file")->Enable(!multiFiles.empty());
	menu.AppendSeparator();
	menu.Append(kIdDelete, wxString::Format("Delete %zu file(s) to the Recycle Bin\tDel", files.size()));

	const int id = where->GetPopupMenuSelectionFromUser(menu);
	if (id == kIdDelete) {
		DeleteFilesOf(all);
		return;
	}
	if (id == kIdRenameFile) {
		StartRename();
		return;
	}
	if (id == kIdCleanFileName || id == kIdPresetNameFromFile || id == kIdSplit) {
		CleanNamesOf(all, id == kIdCleanFileName	   ? NameJob::CleanFileName
						  : id == kIdPresetNameFromFile ? NameJob::PresetNameFromFile
														: NameJob::Split);
		return;
	}
	if (id >= kIdBodyFirst && id < kIdBodyFirst + static_cast<int>(bodies.size())) {
		SetBodyOf(unknown, bodies[id - kIdBodyFirst].setName);
		return;
	}
	if (id < kIdCategoryFirst || id > kIdCategoryClear)
		return;

	BeginStep(false);
	for (size_t index : sortable) {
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
	EndStep(wxString::Format("%s (%zu presets)",
							 id == kIdCategoryClear ? wxString("Use the sorter's category")
													: wxString("Set category ") + kCategoryNames[id - kIdCategoryFirst],
							 sortable.size()));
	presetList->Refresh(false);
	preview->RefreshList();
	duplicates->RefreshList();
	UpdateSummary();
}

// Writes set="<body>" into the Unknown presets' files, then rescans so they get labelled and sorted.
void MainFrame::SetBodyOf(const std::vector<size_t>& unknown, const std::string& setName) {
	if (folder.empty() || unknown.empty())
		return;
	StopSort();
	BeginStep(true);
	int written = 0;
	std::vector<wxString> errors;
	{
		wxBusyCursor busy;
		errors = WritePresetSets(folder, rows, unknown, setName, settings.LogPath().ToStdWstring(), &written);
	}
	EndStep(wxString::Format("Set body (%d files)", written));
	SetStatusText(wxString::Format("set= written in %d file(s)", written), StatusPreview);
	if (!errors.empty()) {
		wxString text = "These files were left as they were:";
		for (const wxString& e : errors)
			text += "\n- " + e;
		wxMessageBox(text, "Set body", wxOK | wxICON_WARNING, this);
	}
	Scan();
}

// SPEC.md "7. Clean names": no dry run; the rows take their new names before the Rescan,
// so categories set by hand carry over.
void MainFrame::CleanNamesOf(const std::vector<size_t>& selected, NameJob job) {
	if (folder.empty() || selected.empty())
		return;
	StopSort();
	BeginStep(true);
	const std::wstring logPath = settings.LogPath().ToStdWstring();
	CleanOutcome outcome;
	{
		wxBusyCursor busy;
		switch (job) {
			case NameJob::CleanFileName: outcome = CleanFileNames(folder, rows, selected, logPath); break;
			case NameJob::PresetNameFromFile: outcome = SetPresetNamesFromFile(folder, rows, selected, logPath); break;
			case NameJob::Split: outcome = SplitPresetFiles(folder, rows, selected, logPath); break;
		}
	}
	for (PresetRow& row : rows) {
		auto preset = outcome.newPreset.find({row.fileName, row.presetName});
		if (preset != outcome.newPreset.end())
			row.presetName = preset->second;
		auto split = outcome.splitTo.find({row.fileName, row.presetIndex});
		if (split != outcome.splitTo.end()) {
			row.fileName = split->second;
			continue;
		}
		auto file = outcome.newFile.find(row.fileName);
		if (file != outcome.newFile.end())
			row.fileName = file->second;
	}

	const char* title = job == NameJob::CleanFileName		 ? "Clean file name"
						: job == NameJob::PresetNameFromFile ? "Set preset name to file name"
															 : "Split multi-preset file";
	const char* done = job == NameJob::CleanFileName		? "%d file name(s) cleaned"
					   : job == NameJob::PresetNameFromFile ? "Preset names set in %d file(s)"
															: "%d file(s) split";
	EndStep(wxString::Format("%s (%d files)", title, outcome.changed));
	SetStatusText(wxString::Format(done, outcome.changed), StatusPreview);
	if (!outcome.errors.empty()) {
		wxString text = "These files were left as they were:";
		for (const wxString& e : outcome.errors)
			text += "\n- " + e;
		wxMessageBox(text, title, wxOK | wxICON_WARNING, this);
	}
	Scan();
}

// SPEC.md "7. Clean names", Rename file: the File cell becomes a text box (F2 or the right-click item
// only; a slow second click does nothing). Only the part before the extension is selected.
void MainFrame::StartRename() {
	if (folder.empty())
		return;
	const std::vector<long> items = presetList->SelectedItems();
	if (items.empty())
		return;
	std::set<wxString> files;
	for (long item : items)
		files.insert(rows[order[item]].fileName);
	if (files.size() != 1)
		return;
	long item = presetList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
	if (item < 0 || !presetList->GetItemState(item, wxLIST_STATE_SELECTED))
		item = items.front();

	renameAllowed = true;
	wxTextCtrl* edit = presetList->EditLabel(item);
	renameAllowed = false;
	if (!edit)
		return;
	const wxString name = rows[order[item]].fileName;
	const wxString ext = wxFileName(name).GetExt();
	const long stemLength = static_cast<long>(ext.empty() ? name.Length() : name.Length() - ext.Length() - 1);
	edit->SetSelection(0, stemLength);
}

void MainFrame::OnBeginRename(wxListEvent& event) {
	if (!renameAllowed)
		event.Veto(); // A slow second click: no editing
}

// Enter or clicking away applies, Esc cancels. The extension is put back if it was typed over.
// No checks beyond a taken name; whatever Windows refuses, its error is shown.
void MainFrame::OnEndRename(wxListEvent& event) {
	event.Veto(); // The list holds no text of its own; the rescan shows the new name
	const long item = event.GetIndex();
	if (event.IsEditCancelled() || item < 0 || static_cast<size_t>(item) >= order.size())
		return;
	const wxString oldFile = rows[order[item]].fileName;
	wxString newFile = event.GetLabel();
	const wxString ext = wxFileName(oldFile).GetExt();
	if (!ext.empty() && !newFile.Lower().EndsWith("." + ext.Lower()))
		newFile += "." + ext;
	if (newFile == oldFile || newFile.Strip(wxString::both).empty())
		return;
	CallAfter([this, oldFile, newFile]() { RenameOneFile(oldFile, newFile); });
}

void MainFrame::RenameOneFile(const wxString& oldFile, const wxString& newFile) {
	if (folder.empty())
		return;
	if (newFile.Lower() != oldFile.Lower() && wxFileName::Exists(wxFileName(folder, newFile).GetFullPath())) {
		wxMessageBox("A file with this name already exists:\n" + newFile, "Rename file", wxOK | wxICON_WARNING, this);
		return;
	}
	// Sorting works on copies of the rows in memory, so it can keep running until the rescan.
	BeginStep(true);
	std::string error;
	if (!MoveFileOnly(wxFileName(folder, oldFile).GetFullPath().ToStdWstring(),
					  wxFileName(folder, newFile).GetFullPath().ToStdWstring(), error)) {
		EndStep(wxString()); // Nothing changed: no step
		wxMessageBox("Windows refused the name:\n" + newFile + "\n\n" + wxString::FromUTF8(error), "Rename file",
					 wxOK | wxICON_WARNING, this);
		return;
	}
	std::vector<LogEntry> log;
	for (PresetRow& row : rows)
		if (row.fileName == oldFile) {
			log.push_back({std::string(folder.ToUTF8()), std::string(oldFile.ToUTF8()), std::string(row.presetName.ToUTF8()),
						   std::string(newFile.ToUTF8()), std::string(row.category.ToUTF8()), row.categorySetByUser,
						   "rename by hand"});
			row.fileName = newFile; // Categories set by hand carry over the rescan
		}
	AppendLog(settings.LogPath().ToStdWstring(), log);
	EndStep("Rename file " + oldFile);
	SetStatusText("Renamed to " + newFile, StatusPreview);
	Scan();
}

// SPEC.md "8. Undo". Before an action: what the folder holds (only with `files`) and the categories set by hand.
void MainFrame::BeginStep(bool files) {
	stepFiles = files && !folder.empty();
	if (stepFiles) {
		wxBusyCursor busy;
		snapshot = TakeSnapshot(folder, &snapshot); // Unchanged files come from memory
	}
	stepCategories = HandCategoriesOf(rows);
}

// After the action, before any rescan: keeps what changed as one step (nothing changed: no step).
void MainFrame::EndStep(const wxString& label) {
	UndoStep step;
	step.label = label;
	step.categoriesBefore = std::move(stepCategories);
	step.categoriesAfter = HandCategoriesOf(rows);
	if (stepFiles) {
		FolderSnapshot after;
		{
			wxBusyCursor busy;
			after = TakeSnapshot(folder, &snapshot);
		}
		step.files = DiffSnapshots(snapshot, after);
		snapshot = std::move(after);
	}
	stepFiles = false;
	stepCategories.clear();
	if (step.files.empty() && step.categoriesBefore == step.categoriesAfter)
		return;
	undoSteps.push_back(std::move(step));
	redoSteps.clear();
	UpdateUndoMenu();
}

void MainFrame::UpdateUndoMenu() {
	wxMenuBar* bar = GetMenuBar();
	if (!bar)
		return;
	bar->SetLabel(wxID_UNDO, undoSteps.empty() ? wxString("&Undo\tCtrl+Z") : "&Undo " + undoSteps.back().label + "\tCtrl+Z");
	bar->SetLabel(wxID_REDO, redoSteps.empty() ? wxString("&Redo\tCtrl+Y") : "&Redo " + redoSteps.back().label + "\tCtrl+Y");
	bar->Enable(wxID_UNDO, !undoSteps.empty());
	bar->Enable(wxID_REDO, !redoSteps.empty());
}

// Ctrl+Z / Ctrl+Y. In a text box (Filter, Project name, in-row rename) they undo the typing instead.
void MainFrame::OnUndoRedo(bool undo) {
	if (auto* text = dynamic_cast<wxTextCtrl*>(wxWindow::FindFocus())) {
		if (undo)
			text->Undo();
		else
			text->Redo();
		return;
	}
	std::vector<UndoStep>& from = undo ? undoSteps : redoSteps;
	std::vector<UndoStep>& to = undo ? redoSteps : undoSteps;
	if (folder.empty() || from.empty())
		return;
	const UndoStep& step = from.back();
	const wxString what = (undo ? "Undo " : "Redo ") + step.label;

	if (!step.files.empty()) {
		StopSort();
		wxString error;
		bool ok;
		{
			wxBusyCursor busy;
			ok = ApplyFileSide(folder, step.files, undo, error);
		}
		if (!ok) {
			wxMessageBox(what + " was not done; nothing changed.\n\n" + error, undo ? "Undo" : "Redo",
						 wxOK | wxICON_WARNING, this);
			StartSort();
			return;
		}
	}
	const HandCategories& categories = undo ? step.categoriesBefore : step.categoriesAfter;
	AppendLog(settings.LogPath().ToStdWstring(),
			  {{std::string(folder.ToUTF8()), "", "", "", "", false,
				std::string((wxString(undo ? "undo: " : "redo: ") + step.label).ToUTF8())}});

	if (!step.files.empty()) {
		restoreCategories = &categories;
		Scan();
		restoreCategories = nullptr;
	}
	else {
		// Categories only: no rescan needed.
		for (PresetRow& row : rows) {
			auto it = categories.find({row.fileName, row.presetName});
			if (it != categories.end() && IsSortable(row)) {
				row.categorySetByUser = true;
				row.category = it->second;
			}
			else if (row.categorySetByUser) {
				row.categorySetByUser = false;
				row.category = row.sorterCategory;
			}
		}
		if (sortColumn == ColCategory)
			SortOrder();
		presetList->Refresh(false);
		preview->RefreshList();
		duplicates->RefreshList();
		UpdateSummary();
	}
	to.push_back(std::move(from.back()));
	from.pop_back();
	UpdateUndoMenu();
	SetStatusText(what, StatusPreview);
}

// Double-click (or Enter): the row's file opens in the program Windows uses for .xml files.
void MainFrame::OnListActivated(wxListEvent& event) {
	const long item = event.GetIndex();
	if (folder.empty() || item < 0 || static_cast<size_t>(item) >= order.size())
		return;
	const wxString path = wxFileName(folder, rows[order[item]].fileName).GetFullPath();
	if (!wxLaunchDefaultApplication(path))
		wxMessageBox("No program could open:\n" + path, "bodyslide-XML-tool", wxOK | wxICON_WARNING, this);
}

void MainFrame::OnListKeyDown(wxListEvent& event) {
	if (event.GetKeyCode() == 'A' && wxGetKeyState(WXK_CONTROL)) {
		presetList->SelectAll(); // Only the rows shown (the filter hides the rest)
		return;
	}
	if (event.GetKeyCode() == WXK_F2) {
		StartRename();
		return;
	}
	if (event.GetKeyCode() != WXK_DELETE) {
		event.Skip();
		return;
	}
	const std::vector<size_t> all = SelectedRows();
	if (!all.empty())
		DeleteFilesOf(all);
}

// SPEC.md "5. Preview & delete": the files of these rows go to the Recycle Bin, no prompt
// (the Recycle Bin and Ctrl+Z are the undo). Their rows leave both lists; the next row gets selected.
void MainFrame::DeleteFilesOf(const std::vector<size_t>& rowIndices) {
	if (folder.empty() || rowIndices.empty())
		return;
	std::error_code ec;
	const auto presetDir = std::filesystem::weakly_canonical(std::filesystem::path(folder.ToStdWstring()), ec);
	if (ec || settings.GamePath().empty()) {
		wxMessageBox("Cannot verify the preset folder is outside the game folder.", "Delete", wxOK | wxICON_ERROR, this);
		return;
	}
	const auto gameDir = std::filesystem::weakly_canonical(std::filesystem::path(settings.GamePath().ToStdWstring()).parent_path(), ec);
	if (ec) {
		wxMessageBox("Cannot verify the game folder.", "Delete", wxOK | wxICON_ERROR, this);
		return;
	}
	auto presetIt = presetDir.begin();
	bool withinGame = true;
	for (auto gameIt = gameDir.begin(); gameIt != gameDir.end(); ++gameIt, ++presetIt) {
		if (presetIt == presetDir.end() || wxString(presetIt->wstring()).CmpNoCase(wxString(gameIt->wstring())) != 0) { withinGame = false; break; }
	}
	if (withinGame) {
		wxMessageBox("The game folder is read only. Presets there cannot be deleted.", "Delete", wxOK | wxICON_WARNING, this);
		return;
	}
	const bool wasSorting = sorting;
	StopSort();
	StopDuplicates("Comparing again...");

	std::set<wxString> files;
	for (size_t index : rowIndices)
		if (index < rows.size())
			files.insert(rows[index].fileName);

	// Where the selection was, to select the next row afterwards
	long firstItem = -1;
	for (long item = 0; static_cast<size_t>(item) < order.size(); item++)
		if (files.count(rows[order[item]].fileName)) {
			firstItem = item;
			break;
		}

	std::vector<wxString> failed;
	std::set<wxString> deleted;
	std::vector<LogEntry> log;
	const std::string folderU8{folder.ToUTF8()};
	BeginStep(true);
	for (const wxString& file : files) {
		std::string error;
		if (!RecycleFile(wxFileName(folder, file).GetFullPath().ToStdWstring(), error)) {
			failed.push_back(file + ": " + wxString::FromUTF8(error));
			continue;
		}
		deleted.insert(file);
		for (const PresetRow& row : rows)
			if (row.fileName == file)
				log.push_back({folderU8, std::string(file.ToUTF8()), std::string(row.presetName.ToUTF8()), "",
							   std::string(row.category.ToUTF8()), row.categorySetByUser, "delete"});
	}
	AppendLog(settings.LogPath().ToStdWstring(), log);

	rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const PresetRow& r) { return deleted.count(r.fileName) > 0; }),
			   rows.end());
	EndStep(wxString::Format("Delete (%zu files)", deleted.size()));
	SortOrder();
	FillList();
	if (firstItem >= 0 && presetList->GetItemCount() > 0) {
		const long item = std::min<long>(firstItem, presetList->GetItemCount() - 1);
		presetList->SetItemState(item, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
		presetList->EnsureVisible(item);
	}
	if (wasSorting)
		StartSort();
	else
		StartDuplicates();

	SetStatusText(wxString::Format("%zu file(s) sent to the Recycle Bin", deleted.size()), StatusPreview);
	if (!failed.empty()) {
		wxString text = "These files couldn't be sent to the Recycle Bin and were left as they were:";
		for (const wxString& f : failed)
			text += "\n- " + f;
		wxMessageBox(text, "Delete", wxOK | wxICON_WARNING, this);
	}
}

void MainFrame::OnProgressTimer(wxTimerEvent&) {
	UpdateSummary();
	if (comparing)
		duplicates->SetData(nullptr, wxString::Format("Comparing %zu / %zu presets...", dupDone.load(), dupTotal));
}

void MainFrame::StartDuplicates() {
	StopDuplicates();
	size_t total = 0;
	for (const PresetRow& row : rows)
		total += IsSortable(row);
	if (!model || total < 2) {
		duplicates->SetData(nullptr, !model ? wxString("No body loaded") : wxString("Fewer than 2 CBBE presets to compare"));
		return;
	}
	const int generation = ++dupGeneration;
	dupCancel = false;
	dupDone = 0;
	dupTotal = total;
	comparing = true;
	progressTimer.Start(200);
	duplicates->SetData(nullptr, wxString::Format("Comparing %zu presets...", total));

	dupThread = std::thread([this, generation, rowsCopy = rows, useModel = model]() {
		auto data = std::make_shared<DuplicateData>(FindDuplicates(*useModel, rowsCopy, dupDone, dupCancel));
		if (dupCancel)
			return;
		CallAfter([this, generation, data]() { OnDuplicatesDone(generation, data); });
	});
}

// Stops a comparison and drops the old result: its row numbers would no longer match the list.
void MainFrame::StopDuplicates(const wxString& why) {
	if (dupThread.joinable()) {
		dupCancel = true;
		dupThread.join();
	}
	comparing = false;
	++dupGeneration;
	if (duplicates)
		duplicates->SetData(nullptr, why.empty() ? wxString("Comparing...") : why);
}

void MainFrame::OnDuplicatesDone(int generation, std::shared_ptr<const DuplicateData> data) {
	if (generation != dupGeneration)
		return;
	if (dupThread.joinable())
		dupThread.join();
	comparing = false;
	if (!sorting)
		progressTimer.Stop();
	duplicates->SetData(data);
}

void MainFrame::UpdateRenameButton() {
	if (renameButton)
		renameButton->Enable(!folder.empty() && !rows.empty() && !sorting);
	if (sortRulesButton) {
		bool measured = false;
		for (const PresetRow& row : rows)
			measured |= row.measurements.measured;
		sortRulesButton->Enable(measured && !sorting);
	}
}

// SPEC.md "3. Sort": edit the rule numbers. Categories are worked out again from the stored
// measurements (no rebuilding); categories set by hand stay.
void MainFrame::OnSortRules(wxCommandEvent&) {
	if (sorting)
		return;
	const std::vector<size_t> selected = SelectedRows();
	SortRulesDialog dlg(this, rows, settings.SortThresholds(), selected.empty() ? -1 : static_cast<long>(selected.front()));
	if (dlg.ShowModal() != wxID_OK)
		return;
	const Thresholds t = dlg.GetThresholds();
	settings.SetSortThresholds(t);
	for (PresetRow& row : rows) {
		if (!row.measurements.measured)
			continue;
		BodyFeatures f;
		f.bust = row.measurements.bust;
		f.waist = row.measurements.waist;
		f.hips = row.measurements.hips;
		f.thigh = row.measurements.thigh;
		f.arm = row.measurements.arm;
		f.muscle = row.measurements.muscle;
		row.sorterCategory = Categorize(f, t);
		if (!row.categorySetByUser)
			row.category = row.sorterCategory;
	}
	if (sortColumn == ColCategory)
		SortOrder();
	FillList();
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

	BeginStep(true);
	RenameOutcome outcome;
	{
		wxBusyCursor busy;
		outcome = ApplyRename(folder, plan, rows, settings.LogPath().ToStdWstring());
	}
	EndStep(wxString::Format("Rename (%d files)", outcome.filesWritten));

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
