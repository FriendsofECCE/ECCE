#include "wx/wxprec.h"
#include "wx/wx.h"
#include <wx/arrstr.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/tokenzr.h>

#include "util/Ecce.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerChain.H"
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

  row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC,
                             wxString::FromUTF8("Torsions (°):")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  p_torsions = new ewxTextCtrl(this, wxID_ANY, "180");
  p_torsions->SetToolTip(_("One torsion for each backbone bond, the bond to the "
      "next unit last. A shorter list is repeated: 180 is all trans"));
  row->Add(p_torsions, 1, wxALIGN_CENTER_VERTICAL);

  row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC,
                             wxString::FromUTF8("Density (g/cm³):")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  p_density = new ewxTextCtrl(this, wxID_ANY, "1.0", wxDefaultPosition,
                              wxSize(55, -1));
  p_density->SetToolTip(_("The size of the cell across the chains follows from it"));
  row->Add(p_density, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 6);
  wxArrayString packs;
  packs.Add(_("One chain"));
  packs.Add(_("Two chains"));
  packs.Add(_("Two, antiparallel"));
  p_chains = new ewxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, packs);
  p_chains->SetToolTip(_("Chains in the unit cell"));
  p_chains->SetSelection(0);
  row->Add(p_chains, 1, wxALIGN_CENTER_VERTICAL);

  row = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 4);
  row->Add(new ewxStaticText(this, wxID_STATIC, _("Units along c:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);
  p_along = new ewxSpinCtrl(this, wxID_ANY, "0", wxDefaultPosition,
                            wxSize(55, -1), wxSP_ARROW_KEYS, 0, 60, 0);
  p_along->SetToolTip(_("Repeat units before the chain closes. 0: found for you"));
  row->Add(p_along, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 3);
  ewxButton *twist = new ewxButton(this, wxID_ANY, _("Build From Torsions"));
  twist->SetToolTip(_("Draw one repeat unit, select the two H atoms where the "
      "next units go, and press here"));
  row->Add(twist, 0, wxALIGN_CENTER_VERTICAL);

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
  twist->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { makeFromTorsions(); });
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
  return show(made, crystal, crystal ? "Build polymer crystal"
                                     : "Cut out polymer chain", rep.text());
}


string PolymerPanel::show(const Fragment& made, bool crystal,
                          const string& name, const string& report)
{
  if (!getFW().execute(new PolymerCmd(name, &getFW().getSceneGraph(), made))) {
    const string err = "The structure could not be replaced.";
    p_result->SetValue(err);
    return err;
  }
  p_result->SetValue(wxString::FromUTF8(std::to_string(made.numAtoms()) +
                                        " atoms.\n" + report));
  if (p_built) p_built(crystal);
  return "";
}


string PolymerPanel::makeFromTorsions()
{
  wxBusyCursor busy;
  string err, note;
  polymer::ChainSpec spec;
  wxStringTokenizer words(p_torsions->GetValue(), " \t\n,;");
  while (words.HasMoreTokens() && err.empty()) {
    const wxString w = words.GetNextToken();
    double v = 0;
    if (w.ToCDouble(&v)) spec.torsions.push_back(v);
    else err = "\"" + w.utf8_string() + "\" is not a torsion in degrees.";
  }
  wxString density = p_density->GetValue();
  density.Replace(",", ".");
  if (err.empty() && !density.Trim().ToCDouble(&spec.density))
    err = "Type the density in g/cm³, such as 1.14.";
  spec.chains = p_chains->GetSelection() > 0 ? 2 : 1;
  spec.antiparallel = p_chains->GetSelection() == 2;
  spec.units = p_along->GetValue();

  SGFragment *now = getFW().getSceneGraph().getFragment();
  Fragment unit;
  if (err.empty() && now && !now->getLattice()) {
    unit = *now;
    // Two open ends show the place; a selection of two atoms goes first.
    if (now->m_atomHighLight.size() == 2 || unit.numNubs() != 2)
      spec.ends = now->m_atomHighLight;
  } else if (err.empty() && p_unit) {
    // The crystal just made is in the window: another density or torsion.
    unit = *p_unit;
    spec.ends = p_ends;
    note = "The repeat unit you drew before is used again.\n";
  } else if (err.empty()) {
    err = "The structure in the window has a cell. Draw one repeat unit first.";
  }
  Fragment made(unit);
  polymer::ChainResult chain;
  polymer::Report rep;
  if (err.empty()) {
    if (spec.ends.empty() && unit.numNubs() != 2)
      err = "Draw one repeat unit with its hydrogen atoms. Select the two "
            "hydrogen atoms where the next units go, or leave two open ends.";
    else if (polymer::buildFromTorsions(made, spec, chain, err))
      polymer::buildCrystal(made, p_cells[0]->GetValue(), p_cells[1]->GetValue(),
                            p_cells[2]->GetValue(), rep, err);
  }
  if (!err.empty()) {
    p_result->SetValue(wxString::FromUTF8(err));
    return err;
  }
  err = show(made, true, "Build polymer crystal", note + chain.text() + rep.text());
  if (!err.empty()) return err;
  if (note.empty()) p_unit.reset(new Fragment(unit));
  p_ends = spec.ends;
  // Cut Out Chain now means the new crystal, not a text typed before.
  p_text->Clear();
  p_ready->SetSelection(0);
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
  if (what == "torsions" && w.size() > 1) {
    wxString angles;
    for (size_t i = 1; i < w.size(); i++) {
      const size_t eq = w[i].find('=');
      if (eq == string::npos) { angles += wxString::FromUTF8(w[i]) + " "; continue; }
      const string key = w[i].substr(0, eq), value = w[i].substr(eq + 1);
      if (key == "density") p_density->SetValue(value);
      else if (key == "units") p_along->SetValue(atoi(value.c_str()));
      else if (key == "chains" && (value == "1" || value == "2" || value == "anti"))
        p_chains->SetSelection(value == "1" ? 0 : value == "2" ? 1 : 2);
      else return "polymer torsions: use density=D units=N chains=1|2|anti";
    }
    if (!angles.empty()) p_torsions->SetValue(angles.Trim());
    return makeFromTorsions();
  }
  if (what == "info") {
    fprintf(stderr, "POLYMER: %s\n", p_result->GetValue().utf8_string().c_str());
    return "";
  }
  return "use polymer choose|file|text|crystal NA NB NC|oligomer N|"
         "torsions T1 T2 ... [density=D] [units=N] [chains=1|2|anti]|info";
}
