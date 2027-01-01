#include "SortRulesDialog.h"

#include "Sorter.h"
#include "Theme.h"

#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <functional>
#include <map>

namespace {

enum Column { ColPreset, ColBust, ColWaist, ColHips, ColThigh, ColArm, ColMuscle, ColNow, ColNew };

BodyFeatures FeaturesOf(const PresetRow& row) {
	BodyFeatures f;
	f.bust = row.measurements.bust;
	f.waist = row.measurements.waist;
	f.hips = row.measurements.hips;
	f.thigh = row.measurements.thigh;
	f.arm = row.measurements.arm;
	f.muscle = row.measurements.muscle;
	return f;
}

int CategoryIndex(const wxString& name) {
	for (int i = 0; i < 9; i++)
		if (name == kCategoryNames[i])
			return i;
	return -1;
}

} // namespace

wxSpinCtrlDouble* SortRulesDialog::AddNumber(wxWindow* parent, wxSizer* sizer, const wxString& before, double value,
											 double max, double step, int digits) {
	if (!before.empty())
		sizer->Add(new wxStaticText(parent, wxID_ANY, before), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 4);
	auto* spin = new wxSpinCtrlDouble(parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(80, -1), wxSP_ARROW_KEYS,
									  0.0, max, value, step);
	spin->SetDigits(digits);
	spin->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent&) { Recompute(); });
	sizer->Add(spin, 0, wxALIGN_CENTER_VERTICAL);
	return spin;
}

SortRulesDialog::SortRulesDialog(wxWindow* parent, const std::vector<PresetRow>& inRows, const Thresholds& t, long focusRow)
	: wxDialog(parent, wxID_ANY, "Sort rules", wxDefaultPosition, wxSize(1050, 760), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
	, rows(inRows) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);
	sizer->Add(new wxStaticText(this, wxID_ANY,
								"First match wins, top to bottom. Measurements are tape-measure girths in game units, "
								"weight 0 and 100 averaged. Categories you set by hand are kept."),
			   0, wxALL, 10);

	// The 9 rules, numbers editable; count per category "now -> with these numbers".
	auto* grid = new wxFlexGridSizer(3, 4, 14);
	grid->AddGrowableCol(1);
	auto rule = [&](int index, std::function<void(wxSizer*)> fields) {
		grid->Add(new wxStaticText(this, wxID_ANY, wxString::Format("%d. %s", index + 1, kCategoryNames[index])), 0,
				  wxALIGN_CENTER_VERTICAL);
		auto* row = new wxBoxSizer(wxHORIZONTAL);
		fields(row);
		grid->Add(row, 0, wxALIGN_CENTER_VERTICAL);
		counts[index] = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(110, -1));
		grid->Add(counts[index], 0, wxALIGN_CENTER_VERTICAL);
	};
	rule(0, [&](wxSizer* s) {
		petiteBust = AddNumber(this, s, "(waist within Slim limit or bust <=", t.petiteBust, 300.0, 0.5, 1);
		petiteHips = AddNumber(this, s, ") and hips <=", t.petiteHips, 300.0, 0.5, 1);
		petiteThigh = AddNumber(this, s, "and thigh <=", t.petiteThigh, 300.0, 0.5, 1);
	});
	rule(1, [&](wxSizer* s) {
		slimBust = AddNumber(this, s, "bust <=", t.slimBust, 300.0, 0.5, 1);
		slimHips = AddNumber(this, s, "and hips <=", t.slimHips, 300.0, 0.5, 1);
		slimWaist = AddNumber(this, s, "and waist <=", t.slimWaist, 300.0, 0.5, 1);
	});
	rule(2, [&](wxSizer* s) { muscle = AddNumber(this, s, "muscle score >=", t.muscle, 5.0, 0.01, 3); });
	rule(3, [&](wxSizer* s) { thickRatio = AddNumber(this, s, "waist / max(bust, hips) >=", t.thickWaistRatio, 2.0, 0.01, 2); });
	rule(4, [&](wxSizer* s) { buxom = AddNumber(this, s, "bust - hips >=", t.buxomBustOverHips, 100.0, 0.5, 1); });
	rule(5, [&](wxSizer* s) { pear = AddNumber(this, s, "hips - bust >=", t.pearHipsOverBust, 100.0, 0.5, 1); });
	rule(6, [&](wxSizer* s) {
		voluptuousBust = AddNumber(this, s, "bust >=", t.voluptuousBust, 300.0, 0.5, 1);
		voluptuousHips = AddNumber(this, s, "and hips >=", t.voluptuousHips, 300.0, 0.5, 1);
	});
	rule(7, [&](wxSizer* s) { hourglass = AddNumber(this, s, "waist / hips <=", t.hourglassWaistHips, 2.0, 0.01, 2); });
	rule(8, [&](wxSizer* s) { s->Add(new wxStaticText(this, wxID_ANY, "everything else"), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 4); });
	sizer->Add(grid, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

	// Every sorted CBBE preset: measurements, category now and with these numbers.
	list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
	list->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 260);
	for (const char* c : {"Bust", "Waist", "Hips", "Thigh", "Arm"})
		list->AppendColumn(c, wxLIST_FORMAT_RIGHT, 60);
	list->AppendColumn("Muscle", wxLIST_FORMAT_RIGHT, 60);
	list->AppendColumn("Now", wxLIST_FORMAT_LEFT, 110);
	list->AppendColumn("With these numbers", wxLIST_FORMAT_LEFT, 150);
	long focusItem = -1;
	for (size_t i = 0; i < rows.size(); i++) {
		const PresetRow& row = rows[i];
		if (!IsSortable(row) || !row.measurements.measured)
			continue;
		const long item = static_cast<long>(listed.size());
		list->InsertItem(item, row.presetName);
		const auto& m = row.measurements;
		list->SetItem(item, ColBust, wxString::Format("%.1f", m.bust));
		list->SetItem(item, ColWaist, wxString::Format("%.1f", m.waist));
		list->SetItem(item, ColHips, wxString::Format("%.1f", m.hips));
		list->SetItem(item, ColThigh, wxString::Format("%.1f", m.thigh));
		list->SetItem(item, ColArm, wxString::Format("%.1f", m.arm));
		list->SetItem(item, ColMuscle, wxString::Format("%.3f", m.muscle));
		list->SetItem(item, ColNow, row.categorySetByUser ? row.category + " (you)" : row.category);
		if (static_cast<long>(i) == focusRow)
			focusItem = item;
		listed.push_back(i);
	}
	sizer->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);

	auto* buttons = new wxBoxSizer(wxHORIZONTAL);
	auto* reset = new wxButton(this, wxID_ANY, "Reset to stock");
	reset->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		SetThresholds(Thresholds());
		Recompute();
	});
	buttons->Add(reset, 0);
	buttons->AddStretchSpacer();
	buttons->Add(new wxButton(this, wxID_OK, "OK"), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, wxID_CANCEL, "Cancel"), 0);
	sizer->Add(buttons, 0, wxEXPAND | wxALL, 10);
	SetSizer(sizer);
	CentreOnParent();

	Recompute();
	if (focusItem >= 0) {
		list->SetItemState(focusItem, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
		list->EnsureVisible(focusItem);
	}
}

Thresholds SortRulesDialog::GetThresholds() const {
	Thresholds t;
	t.muscle = muscle->GetValue();
	t.thickWaistRatio = thickRatio->GetValue();
	t.petiteBust = petiteBust->GetValue();
	t.petiteHips = petiteHips->GetValue();
	t.petiteThigh = petiteThigh->GetValue();
	t.slimBust = slimBust->GetValue();
	t.slimHips = slimHips->GetValue();
	t.slimWaist = slimWaist->GetValue();
	t.buxomBustOverHips = buxom->GetValue();
	t.pearHipsOverBust = pear->GetValue();
	t.voluptuousBust = voluptuousBust->GetValue();
	t.voluptuousHips = voluptuousHips->GetValue();
	t.hourglassWaistHips = hourglass->GetValue();
	return t;
}

void SortRulesDialog::SetThresholds(const Thresholds& t) {
	muscle->SetValue(t.muscle);
	thickRatio->SetValue(t.thickWaistRatio);
	petiteBust->SetValue(t.petiteBust);
	petiteHips->SetValue(t.petiteHips);
	petiteThigh->SetValue(t.petiteThigh);
	slimBust->SetValue(t.slimBust);
	slimHips->SetValue(t.slimHips);
	slimWaist->SetValue(t.slimWaist);
	buxom->SetValue(t.buxomBustOverHips);
	pear->SetValue(t.pearHipsOverBust);
	voluptuousBust->SetValue(t.voluptuousBust);
	voluptuousHips->SetValue(t.voluptuousHips);
	hourglass->SetValue(t.hourglassWaistHips);
}

// Categories with the numbers as they stand; hand-set categories stay.
void SortRulesDialog::Recompute() {
	const Thresholds t = GetThresholds();
	int now[9] = {}, next[9] = {};
	list->Freeze();
	for (long item = 0; item < static_cast<long>(listed.size()); item++) {
		const PresetRow& row = rows[listed[item]];
		const BodyFeatures features = FeaturesOf(row);
		const wxString after = row.categorySetByUser ? row.category : wxString(Categorize(features, t));
		if (int i = CategoryIndex(row.category); i >= 0)
			now[i]++;
		if (int i = CategoryIndex(after); i >= 0)
			next[i]++;
		const bool changed = after != row.category;
		wxString label = after;
		const wxString trait = ShapeTrait(features, t);
		if (!row.categorySetByUser && trait != "Natural" && trait != after)
			label += " (" + trait + ")";
		if (changed)
			label += "  (changes)";
		list->SetItem(item, ColNew, label);
		list->SetItemTextColour(item, changed ? Theme::MultiBodyText() : list->GetTextColour());
	}
	list->Thaw();
	for (int i = 0; i < 9; i++)
		counts[i]->SetLabel(now[i] == next[i] ? wxString::Format("%d", now[i]) : wxString::Format("%d -> %d", now[i], next[i]));
}
