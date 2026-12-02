// New Calculation > Docking (Vina) (#1298): pick a receptor and a ligand from the
// project's structures; the summary line and Create come from DockSetup/DockSetupCalc.
#ifndef DOCKSETUPDIALOG_H
#define DOCKSETUPDIALOG_H

#include <string>
#include <vector>
#include <wx/dialog.h>

#include "dsm/DockSetupCalc.H"

class wxBitmapComboBox;
class wxStaticText;
class wxTextCtrl;

class DockSetupDialog : public wxDialog
{
public:
  /// preselect: the selected structure's URL, taken as receptor when it looks like a protein.
  DockSetupDialog(wxWindow *parent, const EcceURL& folder, const std::string& preselect);
  std::string receptorUrl() const;
  std::string ligandUrl() const;
  std::string calcName() const;
  EcceURL folder() const { return p_folder; }

private:
  void OnChange(wxCommandEvent&);
  void refresh();

  EcceURL p_folder;
  std::vector<DockSetupCalc::Candidate> p_items;
  wxBitmapComboBox *p_receptor, *p_ligand;
  wxStaticText *p_summary;
  wxTextCtrl *p_name;
};

#endif
