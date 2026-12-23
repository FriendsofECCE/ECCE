#include "wx/wxprec.h"
#include "wx/wx.h"
#include <wx/arrstr.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/sizer.h>

#include "util/Ecce.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerCrystal.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxSpinCtrl.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "viz/PolymerCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

#include "PolymerPanel.H"

using std::string;
using std::vector;

PolymerPanel::PolymerPanel(wxWindow *parent, std::function<void(bool)> built)
  : wxPanel(parent, wxID_ANY), p_built(built)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  SetSizer(top);

  p_dir = wxString::FromUTF8(Ecce::ecceHome()) + "/data/client/polymers";
  wxArrayString names;
  names.Add(_("Structure in the window"));
  if (wxDir::Exists(p_dir)) {
    wxArrayString files;
    wxDir::GetAllFiles(p_dir, &files, "*.txt", wxDIR_FILES);
    files.Sort();
    for (const wxString& f : files) names.Add(wxFileName(f).GetName());
  }

  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxALL, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC, _("Repeat unit:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  p_ready = new ewxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
  p_ready->SetToolTip(_("A ready-made polymer, or the structure in the window with its cell"));
  p_ready->SetSelection(0);
  row->Add(p_ready, 1, wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  ewxButton *open = new ewxButton(this, wxID_ANY, _("Open..."));
  open->SetToolTip(_("Read a repeat unit from a text file or a CIF"));
  row->Add(open, 0, wxALIGN_CENTER_VERTICAL);

  p_text = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                           wxSize(-1, 130), wxTE_MULTILINE|wxTE_DONTWRAP);
  p_text->SetHint("cell 7.40 4.93 2.534 90 90 90");
  p_text->SetToolTip(wxString::FromUTF8(
      "cell a b c alpha beta gamma (Å, degrees)\n"
      "spacegroup NAME, or one line for each operation: symmetry x,y,z\n"
      "then one line for each atom: element and fractional x y z\n"
      "Empty: the structure in the window is used"));
  top->Add(p_text, 1, wxGROW|wxLEFT|wxRIGHT, 4);

  row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxALL, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC, _("Cells a, b, c:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  for (int k = 0; k < 3; k++) {
    p_cells[k] = new ewxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition,
                                 wxSize(55, -1), wxSP_ARROW_KEYS, 1, 50, 1);
    row->Add(p_cells[k], 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 3);
  }
  ewxButton *crystal = new ewxButton(this, wxID_ANY, _("Build Crystal"));
  crystal->SetToolTip(_("Replace the structure by the crystal, with whole chains"));
  row->Add(crystal, 0, wxALIGN_CENTER_VERTICAL);

  row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC, _("Repeat units:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  p_units = new ewxSpinCtrl(this, wxID_ANY, "4", wxDefaultPosition,
                            wxSize(55, -1), wxSP_ARROW_KEYS, 1, 500, 4);
  row->Add(p_units, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 3);
  ewxButton *chain = new ewxButton(this, wxID_ANY, _("Cut Out Chain"));
  chain->SetToolTip(_("Replace the structure by one chain of this length, with H at both ends"));
  row->Add(chain, 0, wxALIGN_CENTER_VERTICAL);

  p_result = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                             wxSize(-1, 95), wxTE_MULTILINE|wxTE_READONLY);
  top->Add(p_result, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 4);

  p_ready->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    choose(p_ready->GetStringSelection());
  });
  open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    wxFileDialog dlg(this, _("Open a repeat unit"), "", "",
        _("Repeat unit or CIF (*.txt;*.cif)|*.txt;*.cif|All files|*"),
        wxFD_OPEN|wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) loadFile(dlg.GetPath());
  });
  crystal->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { make(true); });
  chain->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { make(false); });
  top->SetSizeHints(this);
}


string PolymerPanel::choose(const wxString& name)
{
  const int at = p_ready->FindString(name);
  if (at == wxNOT_FOUND) return "no repeat unit " + name.ToStdString();
  if (at == 0) {
    p_text->Clear();
    p_ready->SetSelection(0);
    return "";
  }
  const string err = loadFile(p_dir + "/" + p_ready->GetString(at) + ".txt");
  p_ready->SetSelection(at);
  return err;
}


string PolymerPanel::loadFile(const wxString& path)
{
  wxString text;
  wxFFile file;
  {
    wxLogNull quiet;                 // the panel says it itself
    if (wxFileName::FileExists(path) && file.Open(path, "r"))
      file.ReadAll(&text, wxConvAuto(wxFONTENCODING_ISO8859_1));
  }
  if (text.empty()) {
    const wxString msg = wxString::Format(_("Could not read %s."), path);
    p_result->SetValue(msg);
    return msg.utf8_string();
  }
  p_ready->SetSelection(wxNOT_FOUND);
  p_text->SetValue(text);
  p_result->Clear();
  return "";
}


string PolymerPanel::make(bool crystal)
{
  wxBusyCursor busy;
  string err;
  vector<string> notes;
  polymer::Report rep;
  Fragment made;
  bool ok = true;
  if (p_text->GetValue().Trim().empty()) {
    SGFragment *now = getFW().getSceneGraph().getFragment();
    LatticeDef *lattice = now ? now->getLattice() : 0;
    int n[3] = {1, 1, 1};
    if (lattice) lattice->getReplicationFactors(n[0], n[1], n[2]);
    if (!lattice) {
      ok = false;
      err = "Choose or type a repeat unit first: the structure in the window "
            "has no cell.";
    } else if (n[0] * n[1] * n[2] != 1) {
      ok = false;
      err = "The structure in the window is replicated. Go back to the unit "
            "cell in the Periodic Builder first.";
    } else {
      made = *now;
    }
  } else {
    ok = polymer::readCell(p_text->GetValue().utf8_string(), made, notes, err);
  }
  if (ok)
    ok = crystal ? polymer::buildCrystal(made, p_cells[0]->GetValue(),
                       p_cells[1]->GetValue(), p_cells[2]->GetValue(), rep, err)
                 : polymer::cutOligomer(made, p_units->GetValue(), rep, err);
  if (!ok) {
    p_result->SetValue(wxString::FromUTF8(err));
    return err;
  }
  rep.warnings.insert(rep.warnings.begin(), notes.begin(), notes.end());
  const string text = std::to_string(made.numAtoms()) + " atoms.\n" + rep.text();
  if (!getFW().execute(new PolymerCmd(crystal ? "Build polymer crystal"
                                              : "Cut out polymer chain",
                                      &getFW().getSceneGraph(), made))) {
    err = "The structure could not be replaced.";
    p_result->SetValue(err);
    return err;
  }
  p_result->SetValue(wxString::FromUTF8(text));
  if (p_built) p_built(crystal);
  return "";
}


string PolymerPanel::scriptCommand(const vector<string>& w)
{
  const string what = w.empty() ? "" : w[0];
  string rest;
  for (size_t i = 1; i < w.size(); i++) rest += (i > 1 ? " " : "") + w[i];
  if (what == "choose" && w.size() > 1) return choose(wxString::FromUTF8(rest));
  if (what == "file" && w.size() > 1) return loadFile(wxString::FromUTF8(rest));
  if (what == "text" && w.size() > 1) {
    wxString text = wxString::FromUTF8(rest);
    text.Replace(";", "\n");
    p_ready->SetSelection(wxNOT_FOUND);
    p_text->SetValue(text);
    return "";
  }
  if ((what == "crystal" && w.size() == 4) || (what == "oligomer" && w.size() == 2)) {
    for (size_t i = 1; i < w.size(); i++) {
      wxSpinCtrl *spin = what == "crystal" ? p_cells[i - 1] : p_units;
      const int n = atoi(w[i].c_str());
      if (n < spin->GetMin() || n > spin->GetMax())
        return "polymer " + what + ": " + w[i] + " is out of range";
      spin->SetValue(n);
    }
    return make(what == "crystal");
  }
  if (what == "info") {
    fprintf(stderr, "POLYMER: %s\n", p_result->GetValue().utf8_string().c_str());
    return "";
  }
  return "use polymer choose|file|text|crystal NA NB NC|oligomer N|info";
}
