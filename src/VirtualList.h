#pragma once

#include <wx/listctrl.h>

#include <functional>
#include <vector>

// A report list that holds no rows of its own: it asks for the text (and colour) of the rows on screen
// only, so filling or re-sorting thousands of rows is just SetItemCount + Refresh.
class VirtualList : public wxListCtrl {
public:
	// `extraStyle`: e.g. wxLC_EDIT_LABELS (the first column can be edited in place).
	explicit VirtualList(wxWindow* parent, long extraStyle = 0)
		: wxListCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_VIRTUAL | extraStyle) {}

	std::function<wxString(long item, long column)> itemText;
	// Optional: the colours of an item, or nullptr for the list's own.
	std::function<wxItemAttr*(long item)> itemAttr;

	// Item count changed or rows changed: show the new rows.
	void Reload(long count) {
		SetItemCount(count);
		Refresh(false);
	}

	std::vector<long> SelectedItems() const {
		std::vector<long> out;
		for (long item = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); item != -1;
			 item = GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
			out.push_back(item);
		return out;
	}

	void SelectAll() {
		SetItemState(-1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED); // -1: every item (LVM_SETITEMSTATE)
	}

	void ClearSelection() {
		for (long item : SelectedItems())
			SetItemState(item, 0, wxLIST_STATE_SELECTED);
	}

protected:
	wxString OnGetItemText(long item, long column) const override { return itemText ? itemText(item, column) : wxString(); }
	wxItemAttr* OnGetItemAttr(long item) const override { return itemAttr ? itemAttr(item) : nullptr; }
};
