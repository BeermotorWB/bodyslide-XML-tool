#pragma once

#include "Duplicates.h"
#include "PresetScan.h"

#include <wx/panel.h>

#include <functional>
#include <memory>
#include <vector>

class BodyModel;
class PreviewView;
class wxListCtrl;
class wxListEvent;
class wxRadioBox;
class wxSlider;
class wxStaticText;

// The Duplicates tab (SPEC.md "6. Duplicates"): a how-close slider, the groups of look-alike presets,
// and two views side by side: the clicked preset (left) and its group's first preset (right).
class DuplicatesTab : public wxPanel {
public:
	explicit DuplicatesTab(wxWindow* parent);

	void SetRows(const std::vector<PresetRow>* rows);
	void SetModel(std::shared_ptr<const BodyModel> model);
	// New comparison results (or none while comparing: `busyText` says so).
	void SetData(std::shared_ptr<const DuplicateData> data, const wxString& busyText = wxString());
	// Category names changed etc.; keeps groups and selection.
	void RefreshList();

	std::function<void(const std::vector<size_t>& rows)> onDelete;
	std::function<void(wxWindow* where, const std::vector<size_t>& rows)> onContextMenu;

private:
	void Regroup();
	void ShowSelected();
	long FocusedItem() const;
	std::vector<size_t> SelectedRows() const;
	float Threshold() const;

	const std::vector<PresetRow>* rows = nullptr;
	std::shared_ptr<const BodyModel> model;
	std::shared_ptr<const DuplicateData> data;
	std::vector<std::vector<size_t>> groups;
	struct Item {
		size_t group;
		size_t member; // Index into DuplicateData::rows
	};
	std::vector<Item> items; // Per list item

	wxSlider* slider = nullptr;
	wxStaticText* sliderLabel = nullptr;
	wxRadioBox* weightChoice = nullptr;
	wxStaticText* summary = nullptr;
	wxListCtrl* list = nullptr;
	wxStaticText* viewLabels[2] = {nullptr, nullptr};
	PreviewView* views[2] = {nullptr, nullptr};
};
