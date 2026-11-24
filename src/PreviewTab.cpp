#include "PreviewTab.h"

#include "BodyModel.h"
#include "Classify.h"
#include "GameSetup.h"
#include "PreviewView.h"
#include "VirtualList.h"

#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <set>

namespace {
const char* const kAllCategories = "All categories";
const char* const kNoCategory = "No category";
} // namespace

PreviewTab::PreviewTab(wxWindow* parent)
	: wxPanel(parent) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	auto* top = new wxBoxSizer(wxHORIZONTAL);
	top->Add(new wxStaticText(this, wxID_ANY, "Body:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	bodyChoice = new wxChoice(this, wxID_ANY);
	bodyChoice->Disable();
	top->Add(bodyChoice, 1, wxRIGHT, 12);
	top->Add(new wxStaticText(this, wxID_ANY, "Category:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	categoryFilter = new wxChoice(this, wxID_ANY);
	categoryFilter->Append(kAllCategories);
	for (const char* c : kCategoryNames)
		categoryFilter->Append(c);
	categoryFilter->Append(kNoCategory);
	categoryFilter->SetSelection(0);
	top->Add(categoryFilter, 0, wxRIGHT, 12);
	top->Add(new wxStaticText(this, wxID_ANY, "Filter:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	filterBox = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(240, -1), wxTE_PROCESS_ENTER);
	filterBox->SetHint("Preset or file name, then Enter");
	filterBox->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
		const wxString text = filterBox->GetValue().Strip(wxString::both).Lower();
		if (text == filterText)
			return;
		filterText = text;
		RefreshList();
	});
	top->Add(filterBox, 0, wxRIGHT, 12);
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
	sizer->Add(top, 0, wxEXPAND | wxALL, 6);

	auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);
	list = new VirtualList(splitter);
	list->itemText = [this](long item, long col) {
		if (!rows || item < 0 || static_cast<size_t>(item) >= shown.size())
			return wxString();
		const PresetRow& row = (*rows)[shown[item]];
		return col == 0 ? row.presetName : row.category;
	};
	list->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 220);
	list->AppendColumn("Category", wxLIST_FORMAT_LEFT, 90);

	auto* viewsPanel = new wxPanel(splitter);
	auto* viewsSizer = new wxBoxSizer(wxHORIZONTAL);
	const char* labels[2] = {"Weight 0", "Weight 100"};
	for (int i = 0; i < 2; i++) {
		auto* column = new wxBoxSizer(wxVERTICAL);
		column->Add(new wxStaticText(viewsPanel, wxID_ANY, labels[i]), 0, wxALIGN_CENTER | wxBOTTOM, 3);
		views[i] = new PreviewView(viewsPanel);
		column->Add(views[i], 1, wxEXPAND);
		viewsSizer->Add(column, 1, wxEXPAND | (i == 0 ? wxRIGHT : wxLEFT), 3);
	}
	viewsPanel->SetSizer(viewsSizer);

	splitter->SetMinimumPaneSize(150);
	splitter->SplitVertically(list, viewsPanel, 330);
	sizer->Add(splitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
	SetSizer(sizer);

	// The views move together.
	views[0]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[1]->SetCamera(c); };
	views[1]->onCameraChanged = [this](const GLSurface::CameraState& c) { views[0]->SetCamera(c); };
	for (PreviewView* v : views)
		v->onMeshesLoaded = [this]() { CallAfter(&PreviewTab::ReportWarnings); };

	categoryFilter->Bind(wxEVT_CHOICE, &PreviewTab::OnFilter, this);
	list->Bind(wxEVT_LIST_ITEM_SELECTED, &PreviewTab::OnSelected, this);
	list->Bind(wxEVT_LIST_ITEM_FOCUSED, &PreviewTab::OnSelected, this); // Shift+click and arrows move the focus
	list->Bind(wxEVT_LIST_COL_CLICK, &PreviewTab::OnColumnClick, this);
	list->Bind(wxEVT_LIST_KEY_DOWN, &PreviewTab::OnKeyDown, this);
	list->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
		if (onContextMenu && rows)
			onContextMenu(list, SelectedRows());
	});
}

void PreviewTab::SetRows(const std::vector<PresetRow>* newRows) {
	rows = newRows;
	RefreshList();
}

void PreviewTab::SetModel(std::shared_ptr<const BodyModel> newModel) {
	model = std::move(newModel);
	for (PreviewView* v : views) {
		if (model)
			v->SetBody(model);
		else
			v->ClearBody();
	}
	CallAfter([this]() {
		ShowSelected();
		ReportWarnings();
	});
}

// The preset the views show: the focused item (the one last clicked or arrowed to) when it's
// selected, otherwise the first selected one.
long PreviewTab::SelectedItem() const {
	const long focused = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
	if (focused >= 0 && list->GetItemState(focused, wxLIST_STATE_SELECTED))
		return focused;
	return list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

void PreviewTab::RefreshList(long fallbackPosition) {
	// Keep the selected preset when it's still there.
	wxString keepFile, keepPreset;
	const long sel = SelectedItem();
	if (rows && sel >= 0 && static_cast<size_t>(sel) < shown.size() && shown[sel] < rows->size()) {
		keepFile = (*rows)[shown[sel]].fileName;
		keepPreset = (*rows)[shown[sel]].presetName;
	}
	if (fallbackPosition < 0)
		fallbackPosition = sel;

	const wxString filter = categoryFilter->GetStringSelection();
	shown.clear();
	if (rows)
		for (size_t i = 0; i < rows->size(); i++) {
			const PresetRow& row = (*rows)[i];
			if (row.status != PresetStatus::OK)
				continue;
			if (filter == kNoCategory ? !row.category.empty() : (filter != kAllCategories && row.category != filter))
				continue;
			// Filter box: preset or file name contains the text, capitals ignored.
			if (!filterText.empty() && !row.presetName.Lower().Contains(filterText) &&
				!row.fileName.Lower().Contains(filterText))
				continue;
			shown.push_back(i);
		}
	SortShown();

	list->ClearSelection();
	list->Reload(static_cast<long>(shown.size()));
	long select = -1;
	if (!keepFile.empty())
		for (long item = 0; item < static_cast<long>(shown.size()); item++) {
			const PresetRow& row = (*rows)[shown[item]];
			if (row.fileName == keepFile && row.presetName == keepPreset) {
				select = item;
				break;
			}
		}

	if (select < 0 && fallbackPosition >= 0 && !shown.empty())
		select = std::min<long>(fallbackPosition, static_cast<long>(shown.size()) - 1);
	if (select >= 0) {
		list->SetItemState(select, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
		list->EnsureVisible(select);
	}
	else
		ShowSelected();
}

// Both weights of the selected preset on every shape of the body.
void PreviewTab::ShowSelected() {
	const long sel = SelectedItem();
	if (!model || !rows || sel < 0 || static_cast<size_t>(sel) >= shown.size())
		return;
	const PresetRow& row = (*rows)[shown[sel]];
	for (int w = 0; w < 2; w++) {
		std::vector<std::vector<nifly::Vector3>> verts;
		for (size_t s = 0; s < model->Shapes().size(); s++)
			verts.push_back(model->BuildShape(s, w == 0 ? row.small : row.big, w == 1));
		views[w]->ShowShapes(verts);
	}
	ReportWarnings();
}

// Missing textures aren't fatal: the body shows untextured and the status bar says which.
void PreviewTab::ReportWarnings() {
	std::set<wxString> missing;
	for (const wxString& msg : TakeLoggedWarnings())
		if (msg.Contains("not found"))
			missing.insert(msg);
	if (!onStatus || missing.empty())
		return;
	wxString text = wxString::Format("Preview: %zu texture(s) not found, shown untextured: ", missing.size());
	text += *missing.begin();
	onStatus(text);
}

void PreviewTab::OnFilter(wxCommandEvent&) {
	RefreshList();
}

void PreviewTab::OnSelected(wxListEvent&) {
	RequestShow();
}

void PreviewTab::RequestShow() {
	if (showPending)
		return;
	showPending = true;
	CallAfter([this]() {
		showPending = false;
		ShowSelected();
	});
}

void PreviewTab::SortShown() {
	if (!rows || sortColumn < 0)
		return;
	auto text = [this](size_t row) -> const wxString& {
		return sortColumn == 0 ? (*rows)[row].presetName : (*rows)[row].category;
	};
	std::stable_sort(shown.begin(), shown.end(), [&](size_t a, size_t b) {
		const wxString& ta = text(a);
		const wxString& tb = text(b);
		if (ta.empty() != tb.empty())
			return tb.empty();
		const int cmp = ta.CmpNoCase(tb);
		return sortAscending ? cmp < 0 : cmp > 0;
	});
}

// Click a column header to sort the list by it (again to reverse); the selected preset stays selected.
void PreviewTab::OnColumnClick(wxListEvent& event) {
	const int col = event.GetColumn();
	if (col < 0)
		return;
	if (col == sortColumn)
		sortAscending = !sortAscending;
	else {
		sortColumn = col;
		sortAscending = true;
	}
	list->ShowSortIndicator(sortColumn, sortAscending);
	RefreshList();
}

void PreviewTab::OnKeyDown(wxListEvent& event) {
	if (event.GetKeyCode() != WXK_DELETE) {
		event.Skip();
		return;
	}
	const std::vector<size_t> selected = SelectedRows();
	if (onDelete && rows && !selected.empty())
		onDelete(selected);
}

std::vector<size_t> PreviewTab::SelectedRows() const {
	std::vector<size_t> selected;
	for (long item = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); item != -1;
		 item = list->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
		if (static_cast<size_t>(item) < shown.size())
			selected.push_back(shown[item]);
	return selected;
}

void PreviewTab::SetLighting(Lighting lighting) {
	lightingChoice->SetSelection(static_cast<int>(lighting));
	for (PreviewView* v : views)
		v->SetLighting(lighting);
}
