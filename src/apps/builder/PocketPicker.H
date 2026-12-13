// The binding-pocket list (#1320): the detector finds pockets well but ranks
// them poorly, so the chemist is offered several and picks.  One panel for
// every route that opens it (Tools > Find Binding Pockets, and any set-up flow
// that needs a search box); Builder owns it and holds all the logic.
#ifndef POCKETPICKER_H
#define POCKETPICKER_H

#include <functional>
#include <string>
#include <vector>
#include <wx/dialog.h>

class wxListCtrl;
class wxListEvent;
class wxButton;
class wxStaticText;

class PocketPicker : public wxDialog
{
  public:
    struct Row { double volume; double enclosure; std::string lining; };

    /// onSelect(n) runs on a user click of row n (1 = first); onUse() on the
    /// "Use for search box" button.
    PocketPicker(wxWindow *parent, std::function<void(int)> onSelect,
                 std::function<void()> onUse);

    /// Replaces the rows; `note` says what was searched.
    void setRows(const std::vector<Row>& rows, const std::string& note);
    /// Selects row n (1 = first) without calling onSelect.
    void select(int n);
    int selected() const { return p_sel; }
    int rows() const { return p_rows; }
    /// The button is disabled, with `why` as its tip, when no box can be set.
    void setCanUse(bool can, const std::string& why);
    bool canUse() const;
    void setStatus(const std::string& text);

  private:
    void onItem(wxListEvent&);
    wxListCtrl *p_list;
    wxButton *p_use;
    wxStaticText *p_note, *p_status;
    std::function<void(int)> p_onSelect;
    int p_sel = 0, p_rows = 0;
    bool p_quiet = false;
};

#endif
