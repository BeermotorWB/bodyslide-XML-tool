#pragma once

#include "Duplicates.h"
#include "PresetScan.h"
#include "PreviewView.h"

#include <wx/panel.h>
#include <wx/treelist.h>

#include <array>
#include <functional>
#include <memory>
#include <set>
#include <vector>

class BodyModel;
class wxChoice;
class PreviewView;
class wxSlider;
class wxStaticText;

// The Duplicates tab (SPEC.md "6. Duplicates"): which score to use, a how-close slider, the groups of presets
// as a tree (a group row, its presets under it), and two views of the clicked preset side by side:
// weight 0 (left) and weight 100 (right).
class DuplicatesTab : public wxPanel {
public:
	explicit DuplicatesTab(wxWindow* parent);

	void SetRows(const std::vector<PresetRow>* rows);
	void SetModel(std::shared_ptr<const BodyModel> model);
	// Preview lighting of both views (and the dropdown); onLightingChanged reports the user's pick.
	void SetLighting(Lighting lighting);
	std::function<void(Lighting)> onLightingChanged;
	// Another folder: the how-close scale is measured again from the next results.
	void ResetScale() { scaleMax.fill(0.0f); }
	// New comparison results (or none while comparing: `busyText` says so).
	void SetData(std::shared_ptr<const DuplicateData> data, const wxString& busyText = wxString());
	// Category names changed etc.; keeps groups, open/closed state and selection.
	void RefreshList();

	std::function<void(const std::vector<size_t>& rows)> onDelete;
	std::function<void(wxWindow* where, const std::vector<size_t>& rows)> onContextMenu;

private:
	// What a tree item stands for: a group row, or one preset (`member`, index into DuplicateData::rows).
	struct ItemInfo : wxClientData {
		ItemInfo(size_t g, bool isGroup, size_t m, const wxString& k)
			: group(g)
			, groupRow(isGroup)
			, member(m)
			, key(k) {}
		size_t group;
		bool groupRow;
		size_t member;
		wxString key; // File + preset name of the group's first preset (group rows), or of the preset
	};

	void Regroup();
	void RememberFolded();
	void RememberSelection();
	void ShowItem(wxTreeListItem item);
	const ItemInfo* Info(wxTreeListItem item) const;
	std::vector<size_t> SelectedPresetRows() const; // Group rows are ignored
	GapKind Kind() const;
	float Threshold() const;
	wxString KeyOf(size_t member) const; // File + preset name: stays valid when rows shift

	const std::vector<PresetRow>* rows = nullptr;
	std::shared_ptr<const BodyModel> model;
	std::shared_ptr<const DuplicateData> data;
	std::vector<std::vector<size_t>> groups;
	std::set<wxString> closedGroups; // Key of the groups the user folded away
	// The slider's scale for each GapKind, kept while the folder and body stay the same, so deleting or rescanning
	// doesn't move the groups around.
	std::array<float, kGapKinds> scaleMax{};
	// Remembered while the tree is emptied for a new comparison: the selected item, and the one after it
	// (selected instead when the selected one was deleted).
	wxString keepKey, nextKey;
	wxString filterText;
	bool keepIsGroup = false;
	bool viewsHaveBody = false;

	wxChoice* kindChoice = nullptr;
	wxSlider* slider = nullptr;
	wxStaticText* sliderLabel = nullptr;
	wxStaticText* summary = nullptr;
	wxTreeListCtrl* tree = nullptr;
	wxStaticText* viewLabels[2] = {nullptr, nullptr};
	PreviewView* views[2] = {nullptr, nullptr};
	wxChoice* lightingChoice = nullptr;
};
