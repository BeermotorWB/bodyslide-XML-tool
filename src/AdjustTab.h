#pragma once

#include "PresetScan.h"
#include "PreviewView.h"

#include <wx/panel.h>

#include <functional>
#include <memory>
#include <vector>

class BodyModel;
class wxListBox;
class wxSlider;
class wxStaticText;

class AdjustTab : public wxPanel {
public:
	explicit AdjustTab(wxWindow* parent);
	void SetRows(const std::vector<PresetRow>* rows);
	void RefreshList();
	void SetModel(std::shared_ptr<const BodyModel> model);
	void SetLighting(Lighting lighting);
	void DiscardChanges();
	std::function<bool(size_t, int, int, bool)> onSave;
	std::function<void(const std::vector<size_t>&)> onDelete;

private:
	void ShowSelected();
	bool Save(bool as);
	void DeleteSelected();
	const std::vector<PresetRow>* rows = nullptr;
	std::vector<size_t> shown;
	std::shared_ptr<const BodyModel> model;
	wxListBox* list = nullptr;
	wxSlider* sliders[2] = {nullptr, nullptr};
	wxStaticText* values[2] = {nullptr, nullptr};
	PreviewView* views[2] = {nullptr, nullptr};
	int selected = -1;
	wxString selectedFile, selectedName;
	wxString filterText;
	bool dirty = false;
	bool updating = false;
	bool viewsHaveBody = false;
};
