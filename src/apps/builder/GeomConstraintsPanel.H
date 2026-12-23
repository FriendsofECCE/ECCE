#ifndef GEOMCONSTRAINTSPANEL_HH
#define GEOMCONSTRAINTSPANEL_HH

#include <string>
#include <vector>

#include <wx/panel.h>

class Builder;
class GeomConstraint;
class wxButton;
class wxListView;
class wxListEvent;
class wxTextCtrl;

/**
 * Geometry constraints of the structure open in the Builder (#306).
 *
 * Constraints belong to the structure, not to a run type: they are defined
 * here at any time from the atoms selected in the viewer, kept with the
 * calculation, and used by the input only when its run type can (see
 * GeomConstraintUse).  A tool pane of the side column (#381): it follows
 * the selection and the structure while it is shown, and catches up when it
 * is shown again.
 */
class GeomConstraintsPanel : public wxPanel
{
public:
  GeomConstraintsPanel(Builder *builder);

  /// Redisplay for the current structure and selection.
  void refresh();
  /// Refresh and say what an edit of the structure did to the constraints.
  void structureChanged(const std::string& news);
  void clearMessage() { p_statusText.clear(); }

  /// Test hook (ECCE_BUILDER_SCRIPT): a button, without a click.
  /// @param what "constrain", "restrain" or "fix"
  /// @param confirm the answer to a "not bonded" question
  /// @return what the user would read in the status line
  std::string press(const std::string& what, bool confirm);
  /// Test hook (ECCE_BUILDER_SCRIPT): what Remove does to the row for
  /// exactly these atoms (1-based).
  /// @return the status line; starts "Removed" on success
  std::string removeAtoms(const std::vector<int>& atoms);
  /// Scan... on the selected atoms with these steps and step size (Å or
  /// degrees), as OK in its dialog would.
  /// @return the status line; starts "Added" on success
  std::string scanSelection(int steps, double step, bool confirm = false);
  std::string selectionText() const { return p_pickText; }
  std::string noteText() const;
  std::string shownText() const;
  /// One line per constraint, as listed.
  std::vector<std::string> rowTexts() const;

private:
  void OnConstrain(wxCommandEvent&);
  void OnRestrain(wxCommandEvent&);
  void OnFix(wxCommandEvent&);
  void OnScan(wxCommandEvent&);
  void OnSave(wxCommandEvent&);
  void OnRemove(wxCommandEvent&);
  void OnClearAll(wxCommandEvent&);
  void OnEdit(wxCommandEvent&);
  void OnListActivated(wxListEvent&);
  void OnListSelected(wxListEvent&);
  void OnShow(wxShowEvent&);

  std::string addFromSelection(bool restraint, bool ask, bool confirm);
  std::string fixSelection();
  /// Checks the limits the Scan dialog enforces; sets the scan on c unless null.
  /// @return the reason it was refused, or empty
  static std::string applyScan(GeomConstraint *c, int steps, double step);
  void done(const std::string& message);
  void showText();
  void updateButtons();
  void fillList();
  /// scanOn: open with Scan ticked (the Scan button).
  void editRow(long row, bool scanOn = false);

  Builder *p_builder;
  wxTextCtrl *p_text;      ///< every message of the panel
  wxListView *p_list;
  wxButton *p_constrain;
  wxButton *p_restrain;
  wxButton *p_fix;
  wxButton *p_scan;
  wxButton *p_save;
  wxButton *p_edit;
  wxButton *p_remove;
  wxButton *p_clear;
  std::string p_pickText;
  std::string p_statusText;
  std::vector<GeomConstraint*> p_rows;   ///< the constraint behind each row
};

#endif
