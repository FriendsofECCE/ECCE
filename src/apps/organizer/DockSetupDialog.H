// New Calculation > Docking (Vina) (#1298): pick a receptor and a ligand from the
// project's structures; the summary line and Create come from DockSetup/DockSetupCalc.
#ifndef DOCKSETUPDIALOG_H
#define DOCKSETUPDIALOG_H

#include <map>
#include <string>
#include <vector>
#include <wx/dialog.h>

#include "dsm/DockSetupCalc.H"

class Fragment;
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
  /// True once Open File... has written a structure into the project.
  bool storedAnything() const { return p_stored; }

  /// The Open File... button of the Receptor or Ligand picker.
  void openFile(bool receptor);
  /// File-open filter: native formats, Open Babel formats when present, All files.
  static wxString wildcard();
  /// "receptor=<name> ligand=<name> items=<N> ok=<0|1>", for the test hook.
  std::string info() const;
  /// Test hook: answer the protein-and-ligand question without asking ("yes", "no").
  void testSplitAnswer(const std::string& a) { p_splitAnswer = a; }

private:
  void OnChange(wxCommandEvent&);
  void refresh();
  void fill(const std::string& selReceptor, const std::string& selLigand);
  void fail(const std::string& why);
  bool storeFile(const std::string& origPath, bool receptor);
  bool readStructure(const std::string& path, Fragment& frag, std::string& why,
                     const std::string& type = "");

  EcceURL p_folder;
  std::vector<DockSetupCalc::Candidate> p_items;
  wxBitmapComboBox *p_receptor, *p_ligand;
  wxStaticText *p_summary;
  wxTextCtrl *p_name;
  std::string p_splitAnswer;
  bool p_stored = false;
  // Per stored structure URL: what the student must be told about the file
  // (alternate conformations dropped, a receptor that is not a protein).
  std::map<std::string, std::string> p_notes;
};

#endif
