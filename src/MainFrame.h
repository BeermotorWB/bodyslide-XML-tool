#pragma once

#include "BodyModel.h"
#include "PresetScan.h"
#include "Settings.h"
#include "Sorter.h"

#include <wx/frame.h>
#include <wx/timer.h>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class wxButton;
class wxChoice;
class wxListCtrl;
class wxListEvent;
class wxStaticText;
class wxTextCtrl;

// Main window: preset list on the left, body selector and the two preview views on the right.
// Milestone 2: picks the game and body, opens a preset folder, lists and sorts its presets.
class MainFrame : public wxFrame {
public:
	MainFrame();
	~MainFrame() override;

private:
	void CheckGame();
	void CheckBodySlideFolder();
	void LoadBodies();
	void OpenFolder();
	void Scan();

	// Sorting runs on worker threads; the window stays usable.
	void StartSort();
	void StopSort();
	void OnSortDone(int generation, std::shared_ptr<BodyModel> newModel, std::string newModelBody,
					std::vector<SortResult> results, std::string error);

	void FillList();
	void UpdateRowItem(long item, const PresetRow& row);
	void UpdateSummary();
	void SortOrder();
	wxString ColumnText(const PresetRow& row, int column) const;
	std::vector<size_t> SelectedRows() const;

	void OnOpenFolder(wxCommandEvent& event);
	void OnRescan(wxCommandEvent& event);
	void OnSettings(wxCommandEvent& event);
	void OnExit(wxCommandEvent& event);
	void OnBodyChanged(wxCommandEvent& event);
	void OnColumnClick(wxListEvent& event);
	void OnListContextMenu(wxContextMenuEvent& event);
	void OnRename(wxCommandEvent& event);
	void UpdateRenameButton();
	void OnProgressTimer(wxTimerEvent& event);

	Settings settings;
	wxString folder;
	std::vector<PresetRow> rows;
	std::vector<size_t> order; // Display order: row index per list item
	int sortColumn = -1;
	bool sortAscending = true;

	std::vector<BodyEntry> bodies;
	std::shared_ptr<BodyModel> model; // Loaded body, reused while the body doesn't change
	std::string modelBody;			  // Set name of `model`

	std::thread sortThread;
	std::atomic<bool> sortCancel{false};
	std::atomic<size_t> sortDone{0};
	size_t sortTotal = 0;
	int sortGeneration = 0;
	bool sorting = false;
	wxTimer progressTimer;

	wxListCtrl* presetList = nullptr;
	wxButton* rescanButton = nullptr;
	wxButton* renameButton = nullptr;
	wxTextCtrl* projectText = nullptr;
	wxStaticText* folderLabel = nullptr;
	wxChoice* bodyChoice = nullptr;
};
