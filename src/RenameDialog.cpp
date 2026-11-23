#include "RenameDialog.h"

#include "Theme.h"

#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

RenameDialog::RenameDialog(wxWindow* parent, const RenamePlan& plan)
	: wxDialog(parent, wxID_ANY, "Rename - check before writing", wxDefaultPosition, wxSize(1000, 650),
			   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	int renames = 0, splits = 0, drops = 0;
	for (const RenameItem& item : plan.items) {
		renames += item.action == RenameAction::Rename;
		splits += item.action == RenameAction::Split;
		drops += item.action == RenameAction::Drop;
	}
	wxString summary;
	if (plan.items.empty())
		summary = "Nothing to rename: no sorted CBBE preset that isn't named that way already.";
	else
		summary = wxString::Format("%d files change: %d renamed, %d presets split out of multi-preset files, %d non-CBBE "
								   "presets dropped. Split originals go to the Recycle Bin.",
								   plan.filesToChange, renames, splits, drops);
	sizer->Add(new wxStaticText(this, wxID_ANY, summary), 0, wxALL, 10);

	if (!plan.problems.empty()) {
		wxString text = "Can't rename until these are fixed:";
		for (const wxString& p : plan.problems)
			text += "\n  - " + p;
		auto* problems = new wxStaticText(this, wxID_ANY, text);
		problems->SetForegroundColour(Theme::ProblemText());
		sizer->Add(problems, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
	}

	auto* list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
	list->AppendColumn("Old file", wxLIST_FORMAT_LEFT, 260);
	list->AppendColumn("Preset", wxLIST_FORMAT_LEFT, 180);
	list->AppendColumn("Action", wxLIST_FORMAT_LEFT, 110);
	list->AppendColumn("New file", wxLIST_FORMAT_LEFT, 260);
	list->AppendColumn("Category", wxLIST_FORMAT_LEFT, 100);
	long index = 0;
	for (const RenameItem& item : plan.items) {
		list->InsertItem(index, item.oldFile);
		list->SetItem(index, 1, item.presetName);
		list->SetItem(index, 2, RenameActionLabel(item.action));
		list->SetItem(index, 3, item.newFile);
		list->SetItem(index, 4, item.byUser ? item.category + " (set by you)" : item.category);
		if (item.action == RenameAction::Drop || item.action == RenameAction::Recycle)
			list->SetItemTextColour(index, Theme::EmptyText());
		index++;
	}
	sizer->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);

	auto* buttons = new wxStdDialogButtonSizer;
	auto* ok = new wxButton(this, wxID_OK, "Rename");
	ok->Enable(plan.problems.empty() && !plan.items.empty());
	buttons->AddButton(ok);
	buttons->AddButton(new wxButton(this, wxID_CANCEL));
	buttons->Realize();
	sizer->Add(buttons, 0, wxEXPAND | wxALL, 10);

	SetSizer(sizer);
	CentreOnParent();
}
