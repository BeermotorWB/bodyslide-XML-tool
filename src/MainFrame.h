#pragma once

#include "BodyModel.h"
#include "PresetScan.h"
#include "Settings.h"
#include "Sorter.h"
#include "Undo.h"

#include <wx/frame.h>
#include <wx/itemattr.h>
#include <wx/timer.h>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class wxButton;
class wxChoice;
class wxListEvent;
class wxStaticText;
class wxTextCtrl;

class DuplicatesTab;
class AdjustTab;
class PreviewTab;
class VirtualList;
struct DuplicateData;

// Main window, three tabs (SPEC.md): Presets (open, sort, remediate, rename), Preview, Duplicates.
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
	void OnSortDone(int generation, std::vector<SortResult> results);
	bool EnsureModel();
	void DeleteFilesOf(const std::vector<size_t>& rowIndices);
	// Duplicates (SPEC.md "6. Duplicates"): compared on worker threads after each sort.
	void StartDuplicates();
	void StopDuplicates(const wxString& why = wxString());
	void OnDuplicatesDone(int generation, std::shared_ptr<const DuplicateData> data);
	void ShowRowMenu(wxWindow* where, const std::vector<size_t>& rowIndices);
	void SetBodyOf(const std::vector<size_t>& unknownRows, const std::string& setName);
	// SPEC.md "7. Clean names": clean the file names, set the preset names from them, or split multi-preset files.
	enum class NameJob { CleanFileName, PresetNameFromFile, Split };
	void CleanNamesOf(const std::vector<size_t>& rowIndices, NameJob job);
	// Rename file: the File cell of the selected file's row edited in place (F2 / right-click).
	void StartRename();
	void OnBeginRename(wxListEvent& event);
	void OnEndRename(wxListEvent& event);
	void RenameOneFile(const wxString& oldFile, const wxString& newFile);

	// SPEC.md "8. Undo": BeginStep before an action (`files`: it may change files), EndStep after it,
	// before any rescan.
	void BeginStep(bool files);
	void EndStep(const wxString& label);
	void OnUndoRedo(bool undo);
	void UpdateUndoMenu();

	// Every list (Presets, Preview, Duplicates) after the rows changed.
	void FillList();
	// The Presets list only, e.g. after a re-sort; selects `keepRows` (row indices) again.
	void RefreshPresetList(const std::vector<size_t>& keepRows);
	wxItemAttr* RowAttr(const PresetRow& row);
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
	void OnListKeyDown(wxListEvent& event);
	void OnListActivated(wxListEvent& event);
	void OnRename(wxCommandEvent& event);
	void OnSortRules(wxCommandEvent& event);
	void OnFilter(wxCommandEvent& event);
	bool MatchesFilter(const PresetRow& row) const;
	void UpdateRenameButton();
	void OnProgressTimer(wxTimerEvent& event);
	bool SaveAdjustment(size_t index, int low, int high, bool saveAs);

	Settings settings;
	std::string resourceDir; // Built-in shaders, unpacked (GameSetup.h)
	wxString folder;
	std::vector<PresetRow> rows;
	std::vector<size_t> order; // Display order: row index per list item
	wxString filterText; // Lower case; empty shows every row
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

	VirtualList* presetList = nullptr;
	wxItemAttr attrInvalid, attrMultiBody, attrEmpty, attrSetByUser; // Row colours
	wxItemAttr attrRow; // A row colour plus the goofy-name shading, made on demand
	bool renameAllowed = false; // In-place editing only when started by F2 or the menu

	// Undo (Undo.h)
	std::vector<UndoStep> undoSteps, redoSteps;
	FolderSnapshot snapshot;	   // The folder as last read, reused so unchanged files aren't read again
	bool stepFiles = false;		   // The open step may change files
	HandCategories stepCategories; // Categories set by hand when the open step began
	const HandCategories* restoreCategories = nullptr; // Scan uses these instead of the current ones
	wxButton* rescanButton = nullptr;
	wxButton* renameButton = nullptr;
	wxButton* sortRulesButton = nullptr;
	wxTextCtrl* projectText = nullptr;
	wxTextCtrl* filterBox = nullptr;
	wxStaticText* folderLabel = nullptr;
	wxChoice* bodyChoice = nullptr;
	PreviewTab* preview = nullptr;
	AdjustTab* adjust = nullptr;
	DuplicatesTab* duplicates = nullptr;
	std::thread dupThread;
	std::atomic<bool> dupCancel{false};
	std::atomic<size_t> dupDone{0};
	size_t dupTotal = 0;
	int dupGeneration = 0;
	bool comparing = false;
};
