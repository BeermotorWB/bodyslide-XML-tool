#include "DuplicatesTab.h"

#include "BodyModel.h"
#include "PreviewView.h"
#include "Theme.h"

#include <wx/listctrl.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/splitter.h>
#include <wx/stattext.h>

namespace {
const int kSliderSteps = 100;
enum Column { ColGroup, ColPreset, ColCategory, ColGap };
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
	summary = new wxStaticText(this, wxID_ANY, "Open a folder to look for duplicates.");
	top->Add(summary, 1, wxALIGN_CENTER_VERTICAL);
	sizer->Add(top, 0, wxEXPAND | wxALL, 6);

	auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);
	list = new wxListCtrl(splitter, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT);
	list->AppendColumn("Group", wxLIST_FORMAT_RIGHT, 50);
	list->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 220);
	list->AppendColumn("Category", wxLIST_FORMAT_LEFT, 85);
	list->AppendColumn("Gap", wxLIST_FORMAT_RIGHT, 55);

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
	splitter->SplitVertically(list, viewsPanel, 430);
	sizer->Add(splitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	SetSizer(sizer);

	views[0]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[1]->SetCamera(c); };
	views[1]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[0]->SetCamera(c); };

	slider->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) { Regroup(); });
	weightChoice->Bind(wxEVT_RADIOBOX, [this](wxCommandEvent&) { ShowSelected(); });
	list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { ShowSelected(); });
	list->Bind(wxEVT_LIST_KEY_DOWN, [this](wxListEvent& e) {
		if (e.GetKeyCode() != WXK_DELETE) {
			e.Skip();
			return;
		}
		const auto selected = SelectedRows();
		if (onDelete && !selected.empty())
			onDelete(selected);
	});
	list->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
		if (onContextMenu)
			onContextMenu(list, SelectedRows());
	});
}

void DuplicatesTab::SetRows(const std::vector<PresetRow>* newRows) {
	rows = newRows;
}

void DuplicatesTab::SetModel(std::shared_ptr<const BodyModel> newModel) {
	model = std::move(newModel);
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
		groups.clear();
		items.clear();
		list->DeleteAllItems();
		summary->SetLabel(busyText);
		return;
	}
	Regroup();
}

float DuplicatesTab::Threshold() const {
	if (!data)
		return 0.0f;
	return data->sliderMax * slider->GetValue() / kSliderSteps;
}

void DuplicatesTab::Regroup() {
	const float threshold = Threshold();
	sliderLabel->SetLabel(wxString::Format("bodies up to %.2f apart", threshold));
	if (!data || !rows) {
		groups.clear();
		RefreshList();
		return;
	}
	groups = GroupDuplicates(*data, threshold);
	RefreshList();
}

void DuplicatesTab::RefreshList() {
	// Keep the focused preset when it's still listed.
	size_t keepRow = static_cast<size_t>(-1);
	const long focused = FocusedItem();
	if (data && focused >= 0 && static_cast<size_t>(focused) < items.size())
		keepRow = data->rows[items[focused].member];

	items.clear();
	list->Freeze();
	list->DeleteAllItems();
	size_t presets = 0;
	long select = -1;
	if (data && rows) {
		for (size_t g = 0; g < groups.size(); g++) {
			const size_t first = groups[g][0];
			for (size_t member : groups[g]) {
				const size_t rowIndex = data->rows[member];
				if (rowIndex >= rows->size())
					continue;
				const PresetRow& row = (*rows)[rowIndex];
				const long item = static_cast<long>(items.size());
				list->InsertItem(item, wxString::Format("%zu", g + 1));
				list->SetItem(item, ColPreset, row.presetName);
				list->SetItem(item, ColCategory, row.category);
				list->SetItem(item, ColGap, member == first ? wxString("-") : wxString::Format("%.2f", data->Distance(member, first)));
				if (g % 2 == 1)
					list->SetItemBackgroundColour(item, Theme::AlternateGroupBackground());
				if (rowIndex == keepRow)
					select = item;
				items.push_back({g, member});
				presets++;
			}
		}
	}
	list->Thaw();

	if (data && rows)
		summary->SetLabel(wxString::Format("%zu groups, %zu presets (of %zu CBBE presets compared)", groups.size(), presets,
										   data->rows.size()));
	if (select < 0 && !items.empty())
		select = 0;
	if (select >= 0) {
		list->SetItemState(select, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
		list->EnsureVisible(select);
	}
	ShowSelected();
}

long DuplicatesTab::FocusedItem() const {
	const long focused = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
	if (focused >= 0 && list->GetItemState(focused, wxLIST_STATE_SELECTED))
		return focused;
	return list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

std::vector<size_t> DuplicatesTab::SelectedRows() const {
	std::vector<size_t> out;
	if (!data)
		return out;
	for (long item = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); item != -1;
		 item = list->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
		if (static_cast<size_t>(item) < items.size())
			out.push_back(data->rows[items[item].member]);
	return out;
}

// Left: the clicked preset. Right: the first preset of its group. Both at the chosen weight.
void DuplicatesTab::ShowSelected() {
	const long item = FocusedItem();
	if (!model || !rows || !data || item < 0 || static_cast<size_t>(item) >= items.size()) {
		viewLabels[0]->SetLabel("Clicked preset");
		viewLabels[1]->SetLabel("Group's first preset");
		return;
	}
	const bool big = weightChoice->GetSelection() == 1;
	const size_t shownRows[2] = {data->rows[items[item].member], data->rows[groups[items[item].group][0]]};
	for (int v = 0; v < 2; v++) {
		const PresetRow& row = (*rows)[shownRows[v]];
		std::vector<std::vector<nifly::Vector3>> verts;
		for (size_t s = 0; s < model->Shapes().size(); s++)
			verts.push_back(model->BuildShape(s, big ? row.big : row.small, big));
		views[v]->ShowShapes(verts);
		viewLabels[v]->SetLabel((v == 0 ? "Clicked: " : "Group's first: ") + row.presetName);
	}
}
