#pragma once

#include "PresetScan.h"

#include <wx/panel.h>

#include <functional>
#include <memory>
#include <vector>

class BodyModel;
class PreviewView;
class wxChoice;
class wxListCtrl;
class wxListEvent;

// The Preview tab (SPEC.md "5. Preview & delete"): Body dropdown, a preset list (Preset, Category)
// with a Category filter, and two views, weight 0 left and weight 100 right, whose cameras move together.
class PreviewTab : public wxPanel {
public:
	explicit PreviewTab(wxWindow* parent);

	wxChoice* BodyChoice() const { return bodyChoice; }

	// The scanned rows (owned by the main window); every OK preset is listed.
	void SetRows(const std::vector<PresetRow>* rows);
	// Rebuilds the list after the rows changed; keeps the selected preset, or selects the item
	// at `fallbackPosition` when it's gone.
	void RefreshList(long fallbackPosition = -1);
	void SetModel(std::shared_ptr<const BodyModel> model);

	// Del on the list: the row to send to the Recycle Bin (its whole file).
	std::function<void(size_t row)> onDelete;
	// Preview notes for the status bar, e.g. missing textures.
	std::function<void(const wxString&)> onStatus;

private:
	void ShowSelected();
	long SelectedItem() const;
	void ReportWarnings();

	void OnFilter(wxCommandEvent& event);
	void OnSelected(wxListEvent& event);
	void OnKeyDown(wxListEvent& event);

	const std::vector<PresetRow>* rows = nullptr;
	std::vector<size_t> shown; // Row index per list item
	std::shared_ptr<const BodyModel> model;

	wxChoice* bodyChoice = nullptr;
	wxChoice* categoryFilter = nullptr;
	wxListCtrl* list = nullptr;
	PreviewView* views[2] = {nullptr, nullptr};
};
