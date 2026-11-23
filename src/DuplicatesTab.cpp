#include "DuplicatesTab.h"

#include "BodyModel.h"
#include "PreviewView.h"

#include <wx/choice.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/splitter.h>
#include <wx/stattext.h>

namespace {
const int kSliderSteps = 100;
enum Column { ColName, ColCategory, ColGap };
} // namespace

DuplicatesTab::DuplicatesTab(wxWindow* parent)
	: wxPanel(parent) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	auto* top = new wxBoxSizer(wxHORIZONTAL);
	top->Add(new wxStaticText(this, wxID_ANY, "How close:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	top->Add(new wxStaticText(this, wxID_ANY, "copies"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
	slider = new wxSlider(this, wxID_ANY, 10, 0, kSliderSteps, wxDefaultPosition, wxSize(260, -1));
	top->Add(slider, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
	top->Add(new wxStaticText(this, wxID_ANY, "look-alikes"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
	sliderLabel = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(170, -1));
	top->Add(sliderLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
	const wxString weights[2] = {"Weight 0", "Weight 100"};
	weightChoice = new wxRadioBox(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 2, weights, 2,
								  wxRA_SPECIFY_COLS | wxNO_BORDER);
	weightChoice->SetSelection(1);
	top->Add(weightChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
	top->Add(new wxStaticText(this, wxID_ANY, "Lighting:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	const wxString lightings[3] = {"BodySlide", "Tweaked", "Window"};
	lightingChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, lightings);
	lightingChoice->SetSelection(0);
	lightingChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
		const Lighting l = static_cast<Lighting>(lightingChoice->GetSelection());
		SetLighting(l);
		if (onLightingChanged)
			onLightingChanged(l);
	});
	top->Add(lightingChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
	summary = new wxStaticText(this, wxID_ANY, "Open a folder to look for duplicates.");
	top->Add(summary, 1, wxALIGN_CENTER_VERTICAL);
	sizer->Add(top, 0, wxEXPAND | wxALL, 6);

	auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);
	tree = new wxTreeListCtrl(splitter, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTL_MULTIPLE);
	tree->AppendColumn("Group / Preset", 300);
	tree->AppendColumn("Category", 85);
	tree->AppendColumn("Gap", 55, wxALIGN_RIGHT);

	auto* viewsPanel = new wxPanel(splitter);
	auto* viewsSizer = new wxBoxSizer(wxHORIZONTAL);
	for (int i = 0; i < 2; i++) {
		auto* column = new wxBoxSizer(wxVERTICAL);
		viewLabels[i] = new wxStaticText(viewsPanel, wxID_ANY, i == 0 ? "Clicked preset" : "Group's first preset",
										 wxDefaultPosition, wxDefaultSize, wxALIGN_CENTRE_HORIZONTAL | wxST_ELLIPSIZE_END);
		column->Add(viewLabels[i], 0, wxEXPAND | wxBOTTOM, 3);
		views[i] = new PreviewView(viewsPanel);
		column->Add(views[i], 1, wxEXPAND);
		viewsSizer->Add(column, 1, wxEXPAND | (i == 0 ? wxRIGHT : wxLEFT), 3);
	}
	viewsPanel->SetSizer(viewsSizer);

	splitter->SetMinimumPaneSize(150);
	splitter->SplitVertically(tree, viewsPanel, 470);
	sizer->Add(splitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	SetSizer(sizer);

	views[0]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[1]->SetCamera(c); };
	views[1]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[0]->SetCamera(c); };

	slider->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) { Regroup(); });
	weightChoice->Bind(wxEVT_RADIOBOX, [this](wxCommandEvent&) {
		wxTreeListItems sel;
		tree->GetSelections(sel);
		if (!sel.empty())
			ShowItem(tree->GetSelection().IsOk() ? tree->GetSelection() : sel.back());
	});
	tree->Bind(wxEVT_TREELIST_SELECTION_CHANGED, [this](wxTreeListEvent& e) {
		// With several selected, show the one just clicked.
		if (e.GetItem().IsOk())
			ShowItem(e.GetItem());
	});
	tree->Bind(wxEVT_TREELIST_ITEM_CONTEXT_MENU, [this](wxTreeListEvent&) {
		const auto selected = SelectedPresetRows();
		if (onContextMenu && !selected.empty())
			onContextMenu(tree, selected);
	});
	// Del while the tree has the keyboard: only the selected presets, never a whole group row.
	Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
		wxWindow* focus = wxWindow::FindFocus();
		while (focus && focus != tree)
			focus = focus->GetParent();
		if (e.GetKeyCode() == WXK_DELETE && focus == tree) {
			const auto selected = SelectedPresetRows();
			if (onDelete && !selected.empty())
				onDelete(selected);
			return;
		}
		e.Skip();
	});
}

void DuplicatesTab::SetRows(const std::vector<PresetRow>* newRows) {
	rows = newRows;
}

void DuplicatesTab::SetModel(std::shared_ptr<const BodyModel> newModel) {
	model = std::move(newModel);
	scaleMax = 0.0f; // Another body: other distances
	for (PreviewView* v : views) {
		if (model)
			v->SetBody(model);
		else
			v->ClearBody();
	}
}

void DuplicatesTab::SetData(std::shared_ptr<const DuplicateData> newData, const wxString& busyText) {
	data = std::move(newData);
	if (!busyText.empty()) {
		RememberFolded();
		RememberSelection();
		groups.clear();
		tree->DeleteAllItems();
		summary->SetLabel(busyText);
		return;
	}
	Regroup();
}

// The first selected item, and the first unselected preset after it (or before it, at the end).
// Kept as they are when the tree is already empty (a comparison is running).
void DuplicatesTab::RememberSelection() {
	wxTreeListItems selected;
	if (!tree->GetFirstItem().IsOk() || tree->GetSelections(selected) == 0)
		return;
	const ItemInfo* first = nullptr;
	wxTreeListItem firstItem;
	for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk() && !first; item = tree->GetNextItem(item))
		if (tree->IsSelected(item)) {
			first = Info(item);
			firstItem = item;
		}
	if (!first)
		return;
	keepKey = first->key;
	keepIsGroup = first->groupRow;
	nextKey.clear();
	wxString before;
	bool passed = false;
	for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextItem(item)) {
		const ItemInfo* info = Info(item);
		if (!info || info->groupRow || tree->IsSelected(item)) {
			if (item == firstItem)
				passed = true;
			continue;
		}
		if (passed) {
			nextKey = info->key;
			break;
		}
		before = info->key;
	}
	if (nextKey.empty())
		nextKey = before;
}

void DuplicatesTab::RememberFolded() {
	for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextSibling(item))
		if (const ItemInfo* info = Info(item); info && info->groupRow) {
			if (tree->IsExpanded(item))
				closedGroups.erase(info->key);
			else
				closedGroups.insert(info->key);
		}
}

float DuplicatesTab::Threshold() const {
	if (!data)
		return 0.0f;
	return (scaleMax > 0.0f ? scaleMax : data->sliderMax) * slider->GetValue() / kSliderSteps;
}

wxString DuplicatesTab::KeyOf(size_t member) const {
	const PresetRow& row = (*rows)[data->rows[member]];
	return row.fileName + "|" + row.presetName;
}

const DuplicatesTab::ItemInfo* DuplicatesTab::Info(wxTreeListItem item) const {
	return item.IsOk() ? static_cast<const ItemInfo*>(tree->GetItemData(item)) : nullptr;
}

void DuplicatesTab::Regroup() {
	if (data && scaleMax <= 0.0f)
		scaleMax = data->sliderMax;
	sliderLabel->SetLabel(wxString::Format("bodies up to %.2f apart", Threshold()));
	if (data && rows)
		groups = GroupDuplicates(*data, Threshold());
	else
		groups.clear();
	RefreshList();
}

// Rebuilds the tree: a row per group, open unless the user folded it, its presets under it.
void DuplicatesTab::RefreshList() {
	// Remember which groups are folded and what's selected, by file + preset name (stable when rows shift).
	RememberFolded();
	RememberSelection();

	tree->Freeze();
	tree->DeleteAllItems();
	size_t presets = 0;
	wxTreeListItem select;
	if (data && rows) {
		const wxTreeListItem root = tree->GetRootItem();
		for (size_t g = 0; g < groups.size(); g++) {
			const size_t first = groups[g][0];
			float widest = 0.0f;
			for (size_t a : groups[g])
				for (size_t b : groups[g])
					widest = std::max(widest, data->Distance(a, b));
			const wxTreeListItem groupItem =
				tree->AppendItem(root, wxString::Format("Group %zu - %zu presets, up to %.2f apart", g + 1, groups[g].size(), widest),
								 wxTreeListCtrl::NO_IMAGE, wxTreeListCtrl::NO_IMAGE, new ItemInfo(g, true, first, KeyOf(first)));
			if (keepIsGroup && KeyOf(first) == keepKey)
				select = groupItem;

			for (size_t member : groups[g]) {
				const size_t rowIndex = data->rows[member];
				if (rowIndex >= rows->size())
					continue;
				const PresetRow& row = (*rows)[rowIndex];
				const wxTreeListItem item = tree->AppendItem(groupItem, row.presetName, wxTreeListCtrl::NO_IMAGE,
															 wxTreeListCtrl::NO_IMAGE, new ItemInfo(g, false, member, KeyOf(member)));
				tree->SetItemText(item, ColCategory, row.category);
				tree->SetItemText(item, ColGap, member == first ? wxString("-") : wxString::Format("%.2f", data->Distance(member, first)));
				if (!keepIsGroup && KeyOf(member) == keepKey)
					select = item;
				presets++;
			}
			if (!closedGroups.count(KeyOf(first)))
				tree->Expand(groupItem);
		}
	}
	tree->Thaw();

	// The selected preset is gone (deleted): select the one that came after it.
	if (!select.IsOk() && !nextKey.empty())
		for (wxTreeListItem item = tree->GetFirstItem(); item.IsOk(); item = tree->GetNextItem(item))
			if (const ItemInfo* info = Info(item); info && !info->groupRow && info->key == nextKey) {
				select = item;
				break;
			}

	if (data && rows)
		summary->SetLabel(wxString::Format("%zu groups, %zu presets (of %zu CBBE presets compared)", groups.size(), presets,
										   data->rows.size()));
	if (!select.IsOk())
		select = tree->GetFirstItem();
	if (select.IsOk()) {
		tree->Select(select);
		tree->EnsureVisible(select);
	}
	ShowItem(select);
}

std::vector<size_t> DuplicatesTab::SelectedPresetRows() const {
	std::vector<size_t> out;
	if (!data)
		return out;
	wxTreeListItems selected;
	tree->GetSelections(selected);
	for (const wxTreeListItem& item : selected)
		if (const ItemInfo* info = Info(item); info && !info->groupRow)
			out.push_back(data->rows[info->member]);
	return out;
}

// A preset: it on the left, its group's first on the right. A group row: its first two presets.
void DuplicatesTab::ShowItem(wxTreeListItem item) {
	const ItemInfo* info = Info(item);
	if (!model || !rows || !data || !info || info->group >= groups.size()) {
		viewLabels[0]->SetLabel("Clicked preset");
		viewLabels[1]->SetLabel("Group's first preset");
		return;
	}
	const auto& group = groups[info->group];
	const size_t left = info->groupRow ? group[1] : info->member;
	const size_t right = group[0];
	const bool big = weightChoice->GetSelection() == 1;
	const size_t shownRows[2] = {data->rows[left], data->rows[right]};
	for (int v = 0; v < 2; v++) {
		const PresetRow& row = (*rows)[shownRows[v]];
		std::vector<std::vector<nifly::Vector3>> verts;
		for (size_t s = 0; s < model->Shapes().size(); s++)
			verts.push_back(model->BuildShape(s, big ? row.big : row.small, big));
		views[v]->ShowShapes(verts);
		viewLabels[v]->SetLabel((v == 0 ? (info->groupRow ? "Second: " : "Clicked: ") : "Group's first: ") + row.presetName);
	}
}

void DuplicatesTab::SetLighting(Lighting lighting) {
	lightingChoice->SetSelection(static_cast<int>(lighting));
	for (PreviewView* v : views)
		v->SetLighting(lighting);
}
