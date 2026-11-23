#pragma once

#include "Rename.h"

#include <wx/dialog.h>

// Dry run (SPEC.md "4. Rename"): old -> new for every file, then one Rename button.
class RenameDialog : public wxDialog {
public:
	RenameDialog(wxWindow* parent, const RenamePlan& plan);
};
