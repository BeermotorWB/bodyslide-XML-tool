#include "AdjustTab.h"

#include "BodyModel.h"

#include <wx/button.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>

AdjustTab::AdjustTab(wxWindow* parent) : wxPanel(parent) {
	auto* outer = new wxBoxSizer(wxVERTICAL);
	auto* buttons = new wxBoxSizer(wxHORIZONTAL);
	auto* save = new wxButton(this, wxID_SAVE, "Save");
	auto* saveAs = new wxButton(this, wxID_SAVEAS, "Save As...");
	buttons->Add(new wxStaticText(this, wxID_ANY, "Filter:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	auto* filter = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(240, -1), wxTE_PROCESS_ENTER);
	filter->SetHint("Preset or file name, then Enter");
	filter->Bind(wxEVT_TEXT_ENTER, [this, filter](wxCommandEvent&) {
		const wxString text = filter->GetValue().Strip(wxString::both).Lower();
		if (text != filterText) {
			filterText = text;
			RefreshList();
		}
	});
	buttons->Add(filter);
	buttons->AddStretchSpacer();
	buttons->Add(save, 0, wxRIGHT, 6);
	buttons->Add(saveAs);
	outer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
	auto* split = new wxSplitterWindow(this, wxID_ANY);
	list = new wxListBox(split, wxID_ANY);
	auto* panel = new wxPanel(split);
	auto* columns = new wxBoxSizer(wxHORIZONTAL);
	for (int i = 0; i < 2; ++i) {
		auto* column = new wxBoxSizer(wxVERTICAL);
		column->Add(new wxStaticText(panel, wxID_ANY, i == 0 ? "Low Weight (Weight 0)" : "High Weight (Weight 100)"), 0, wxALIGN_CENTER | wxALL, 4);
		sliders[i] = new wxSlider(panel, wxID_ANY, i == 0 ? 0 : 100, -100, 200);
		column->Add(sliders[i], 0, wxEXPAND | wxALL, 4);
		values[i] = new wxStaticText(panel, wxID_ANY, i == 0 ? "0%" : "100%");
		column->Add(values[i], 0, wxALIGN_CENTER | wxBOTTOM, 4);
		views[i] = new PreviewView(panel);
		column->Add(views[i], 1, wxEXPAND | wxALL, 3);
		columns->Add(column, 1, wxEXPAND);
		sliders[i]->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) { dirty = true; ShowSelected(); });
	}
	panel->SetSizer(columns);
	split->SetMinimumPaneSize(150);
	split->SplitVertically(list, panel, 330);
	outer->Add(split, 1, wxEXPAND | wxALL, 6);
	SetSizer(outer);
	views[0]->onCameraChanged = [this](const GLSurface::CameraState& camera) { views[1]->SetCamera(camera); };
	views[1]->onCameraChanged = [this](const GLSurface::CameraState& camera) { views[0]->SetCamera(camera); };
	save->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Save(false); });
	saveAs->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Save(true); });
	list->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
		if (event.GetKeyCode() == WXK_DELETE) DeleteSelected();
		else event.Skip();
	});
	list->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
		if (selected < 0) return;
		wxMenu menu;
		menu.Append(wxID_SAVE, "Save");
		menu.Append(wxID_SAVEAS, "Save As...");
		menu.AppendSeparator();
		menu.Append(wxID_DELETE, "Delete\tDel");
		menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { Save(false); }, wxID_SAVE);
		menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { Save(true); }, wxID_SAVEAS);
		menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) { DeleteSelected(); }, wxID_DELETE);
		list->PopupMenu(&menu);
	});
	list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) {
		if (updating) return;
		const int next = list->GetSelection();
		if (next == selected) return;
		DiscardChanges();
		selected = next;
		if (rows && selected >= 0 && static_cast<size_t>(selected) < shown.size() && shown[selected] < rows->size()) {
			selectedFile = (*rows)[shown[selected]].fileName;
			selectedName = (*rows)[shown[selected]].presetName;
		}
		else { selectedFile.clear(); selectedName.clear(); }
		sliders[0]->SetValue(0);
		sliders[1]->SetValue(100);
		dirty = false;
		ShowSelected();
	});
}

void AdjustTab::SetRows(const std::vector<PresetRow>* newRows) { rows = newRows; RefreshList(); }

void AdjustTab::RefreshList() {
	updating = true;
	const int previous = selected;
	shown.clear();
	list->Clear();
	selected = -1;
	if (rows) for (size_t i = 0; i < rows->size(); ++i) {
		const PresetRow& row = (*rows)[i];
		if (row.status != PresetStatus::OK)
			continue;
		if (!filterText.empty() && !row.presetName.Lower().Contains(filterText) && !row.fileName.Lower().Contains(filterText))
			continue;
		if (row.fileName == selectedFile && row.presetName == selectedName)
			selected = static_cast<int>(shown.size());
		shown.push_back(i);
		list->Append(row.presetName);
	}
	if (selected < 0) {
		if (!shown.empty() && (previous >= 0 || !filterText.empty()))
			selected = std::clamp(previous, 0, static_cast<int>(shown.size()) - 1);
		sliders[0]->SetValue(0);
		sliders[1]->SetValue(100);
		dirty = false;
	}
	if (selected >= 0) {
		list->SetSelection(selected);
		selectedFile = (*rows)[shown[selected]].fileName;
		selectedName = (*rows)[shown[selected]].presetName;
	}
	else { selectedFile.clear(); selectedName.clear(); }
	updating = false;
	ShowSelected();
}

void AdjustTab::SetModel(std::shared_ptr<const BodyModel> newModel) {
	model = std::move(newModel);
	for (auto* view : views) { if (model) view->SetBody(model); else view->ClearBody(); }
	viewsHaveBody = static_cast<bool>(model);
	ShowSelected();
}

void AdjustTab::SetLighting(Lighting lighting) { for (auto* view : views) view->SetLighting(lighting); }

void AdjustTab::ShowSelected() {
	for (int i = 0; i < 2; ++i) values[i]->SetLabel(wxString::Format("%d%%", sliders[i]->GetValue()));
	if (!rows || !model || selected < 0 || static_cast<size_t>(selected) >= shown.size() || shown[selected] >= rows->size()) {
		if (viewsHaveBody) { for (auto* view : views) view->ClearBody(); viewsHaveBody = false; }
		return;
	}
	if (!viewsHaveBody) { for (auto* view : views) view->SetBody(model); viewsHaveBody = true; }
	const PresetRow& row = (*rows)[shown[selected]];
	for (int i = 0; i < 2; ++i) {
		const auto adjusted = model->ValuesAtWeight(row.small, row.big, static_cast<float>(sliders[i]->GetValue()), i == 1);
		std::vector<std::vector<nifly::Vector3>> shapes;
		for (size_t s = 0; s < model->Shapes().size(); ++s) shapes.push_back(model->BuildShape(s, adjusted, i == 1));
		views[i]->ShowShapes(shapes);
	}
}

void AdjustTab::DeleteSelected() {
	if (!onDelete || selected < 0 || static_cast<size_t>(selected) >= shown.size()) return;
	DiscardChanges();
	onDelete({shown[selected]});
}

bool AdjustTab::Save(bool as) {
	if (!onSave || selected < 0 || static_cast<size_t>(selected) >= shown.size()) return false;
	if (!onSave(shown[selected], sliders[0]->GetValue(), sliders[1]->GetValue(), as)) return false;
	dirty = false;
	sliders[0]->SetValue(0);
	sliders[1]->SetValue(100);
	ShowSelected();
	return true;
}

void AdjustTab::DiscardChanges() {
	if (!dirty) return;
	dirty = false;
	sliders[0]->SetValue(0);
	sliders[1]->SetValue(100);
	ShowSelected();
}
