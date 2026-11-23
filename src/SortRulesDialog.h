#pragma once

#include "Classify.h"
#include "PresetScan.h"

#include <wx/dialog.h>

#include <vector>

class wxListCtrl;
class wxSpinCtrlDouble;
class wxStaticText;

// Sort rules (SPEC.md "3. Sort"): the numbers of the 9 rules, which stay in their order (first match
// wins). Shows per category how many presets land there now and with the edited numbers, and the
// measurements of every sorted CBBE preset with its category now and with the edited numbers.
class SortRulesDialog : public wxDialog {
public:
	// `focusRow`: the row to show first (e.g. the one selected in the Presets list), or -1.
	SortRulesDialog(wxWindow* parent, const std::vector<PresetRow>& rows, const Thresholds& thresholds, long focusRow);

	Thresholds GetThresholds() const;

private:
	void SetThresholds(const Thresholds& t);
	void Recompute();
	wxSpinCtrlDouble* AddNumber(wxWindow* parent, wxSizer* sizer, const wxString& before, double value, double max,
								double step, int digits);

	const std::vector<PresetRow>& rows;
	std::vector<size_t> listed; // Row index per list item

	wxSpinCtrlDouble* muscle = nullptr;
	wxSpinCtrlDouble* thickRatio = nullptr;
	wxSpinCtrlDouble* petiteBust = nullptr;
	wxSpinCtrlDouble* petiteHips = nullptr;
	wxSpinCtrlDouble* petiteThigh = nullptr;
	wxSpinCtrlDouble* slimBust = nullptr;
	wxSpinCtrlDouble* slimHips = nullptr;
	wxSpinCtrlDouble* slimWaist = nullptr;
	wxSpinCtrlDouble* buxom = nullptr;
	wxSpinCtrlDouble* pear = nullptr;
	wxSpinCtrlDouble* voluptuousBust = nullptr;
	wxSpinCtrlDouble* voluptuousHips = nullptr;
	wxSpinCtrlDouble* hourglass = nullptr;
	wxStaticText* counts[9] = {};
	wxListCtrl* list = nullptr;
};
