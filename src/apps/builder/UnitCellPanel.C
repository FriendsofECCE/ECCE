#include <cmath>
#include <fstream>
#include <memory>

#include <wx/font.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/wrapsizer.h>

#include "dsm/ICalculation.H"
#include "dsm/IPropCalculation.H"
#include "dsm/ResourceDescriptor.H"
#include "tdat/CifIO.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropValue.H"
#include "tdat/TAtm.H"
#include "util/EcceURL.H"
#include "wxgui/EnergyUnitPref.H"
#include "wxgui/LocalFileDialog.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxTextCtrl.H"

#include "CalculationFactory.H"
#include "CellStepSeries.H"
#include "OpenCalculationDialog.H"
#include "UnitCellPanel.H"

IMPLEMENT_DYNAMIC_CLASS(UnitCellPanel, PropertyPanel)

namespace {

using CellCompare::Side;

// What one drawn cell holds. Replicated cells are drawn with all their atoms,
// and an atom on a face counts with its share, as in the Periodic Builder.
bool fromFragment(Fragment& frag, Side& out)
{
  LatticeDef *lattice = frag.getLattice();
  int n1 = 1, n2 = 1, n3 = 1;
  if (lattice) {
    double a, b, c, alpha, beta, gamma;
    lattice->getLattice(a, b, c, alpha, beta, gamma);
    CellCompare::fromLengths(a, b, c, alpha, beta, gamma, out.cell);
    lattice->getReplicationFactors(n1, n2, n3);
  }
  const double reps = std::max(1.0, (double)n1 * n2 * n3);
  out.atoms.clear();
  out.mass = 0;
  for (size_t i = 0; i < frag.numAtoms(); i++) {
    TAtm *at = frag.atomRef(i);
    if (at->isNub()) continue;
    const double share = (at->occupancy() > 0 ? at->occupancy() : 1.0) / reps;
    out.atoms.push_back(std::make_pair(std::string(at->atomicSymbol()), share));
    out.mass += share * at->getMass();
  }
  return out.cell.volume > 0;
}

// The final cell of a calculation with its atoms and energy.
bool finalSide(IPropCalculation *calc, Side& out)
{
  Fragment frag;
  if (!calc || !calc->getFragment(frag)) return false;
  fromFragment(frag, out);
  const std::vector<CellCompare::Cell> cells = CellStepSeries::cells(calc);
  if (!cells.empty()) out.cell = cells.back();   // an MD box may be only here
  if (!(out.cell.volume > 0)) return false;
  TProperty *e = calc->getProperty("TE");
  PropValue *te = dynamic_cast<PropValue*>(e);
  out.hasEnergy = te && te->units() == "Hartree";
  if (out.hasEnergy) out.energy = te->value();
  out.label = calc->getURL().getFilePathTail();
  return true;
}

// The stress and the pressure of every step, below the comparison.
std::string stressText(IPropCalculation *calc)
{
  using CellCompare::number;
  const std::vector<StressTensor::Result> all = CellStepSeries::stresses(calc);
  if (all.empty()) return std::string();
  std::vector<std::vector<std::string> > rows =
      {{"Step", "p/GPa", "p/kbar", "xx", "yy", "zz", "xy", "xz", "yz"}};
  for (size_t i = 0; i < all.size(); i++) {
    const StressTensor::Result& r = all[i];
    rows.push_back({std::to_string(i + 1), number(r.pressure, 3), number(10 * r.pressure, 2)});
    for (double x : {r.sigma[0][0], r.sigma[1][1], r.sigma[2][2],
                     r.sigma[0][1], r.sigma[0][2], r.sigma[1][2]})
      rows.back().push_back(number(x, 3));
  }
  // The pressure first: the shear components may need the scroll bar.
  return "\nPressure and stress of each step\n(stress in GPa, tension positive)\n" +
         CellCompare::columns(rows, 6);
}

}


namespace {
IPropCalculation *s_answered = 0;
std::string s_answeredUrl;
}

bool UnitCellPanel::hasCell(IPropCalculation *calc)
{
  if (calc && calc == s_answered && calc->getURL().toString() == s_answeredUrl) {
    s_answered = 0;
    return true;
  }
  Side s;
  return finalSide(calc, s);
}


bool UnitCellPanel::hasCell(IPropCalculation *calc, const Fragment& loaded)
{
  s_answered = 0;
  if (!calc) return false;
  // As finalSide(): the last cell of the steps, else the structure's lattice.
  const std::vector<CellCompare::Cell> cells = CellStepSeries::cells(calc);
  bool yes = false;
  if (!cells.empty()) {
    yes = cells.back().volume > 0;
  } else if (LatticeDef *lattice = loaded.getLattice()) {
    double a, b, c, alpha, beta, gamma;
    lattice->getLattice(a, b, c, alpha, beta, gamma);
    CellCompare::Cell cell;
    CellCompare::fromLengths(a, b, c, alpha, beta, gamma, cell);
    yes = cell.volume > 0;
  }
  if (yes) {
    s_answered = calc;
    s_answeredUrl = calc->getURL().toString();
  }
  return yes;
}


void UnitCellPanel::initialize()
{
  if (!GetSizer()) SetSizer(new wxBoxSizer(wxVERTICAL));
  const int mid = wxALIGN_CENTER_VERTICAL | wxALL;

  wxWrapSizer *row = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
  row->Add(new wxStaticText(this, wxID_ANY, "Reference"), 0, mid, 3);
  p_kind = new ewxChoice(this, wxID_ANY);
  for (const char *s : {"Step", "CIF file", "Another calculation", "Typed values"})
    p_kind->Append(s);
  p_kind->SetSelection(STEP);
  row->Add(p_kind, 0, mid, 3);
  p_step = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize,
                          wxSP_ARROW_KEYS, 0, 1, 1);
  row->Add(p_step, 0, mid, 3);
  p_stepNote = new wxStaticText(this, wxID_ANY, "(0 = the input structure)");
  row->Add(p_stepNote, 0, mid, 3);
  p_choose = new ewxButton(this, wxID_ANY, "Choose...");
  row->Add(p_choose, 0, mid, 3);
  p_typed = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(230, -1),
                            wxTE_PROCESS_ENTER);
  p_typed->SetToolTip(wxString::FromUTF8(
      "a b c α β γ in Å and degrees; one length for a cubic cell, "
      "three for a cell with right angles"));
  row->Add(p_typed, 0, mid, 3);
  GetSizer()->Add(row, 0, wxEXPAND);

  row = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
  row->Add(new wxStaticText(this, wxID_ANY, "Formula units in this cell"), 0, mid, 3);
  p_z = new wxSpinCtrlDouble(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize,
                             wxSP_ARROW_KEYS, 0.5, 1e6, 1, 1);
  row->Add(p_z, 0, mid, 3);
  p_zrefLabel = new wxStaticText(this, wxID_ANY, "in the typed cell");
  row->Add(p_zrefLabel, 0, mid, 3);
  p_zref = new wxSpinCtrlDouble(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize,
                                wxSP_ARROW_KEYS, 0.5, 1e6, 1, 1);
  row->Add(p_zref, 0, mid, 3);
  GetSizer()->Add(row, 0, wxEXPAND);

  p_text = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 220),
                           wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
  p_text->SetFont(wxFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE)));
  GetSizer()->Add(p_text, 1, wxEXPAND | wxALL, 3);

  p_kind->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    p_problem.clear();
    showControls();
    const int k = p_kind->GetSelection();
    if ((k == CIF && p_cif.label.empty()) || (k == CALCULATION && p_other.label.empty()))
      choose();
    show();
  });
  p_choose->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { choose(); show(); });
  p_step->Bind(wxEVT_SPINCTRL, [this](wxCommandEvent&) { show(); });
  p_typed->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { show(); });
  p_z->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxCommandEvent&) { p_zByUser = true; show(); });
  p_zref->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxCommandEvent&) { show(); });
  EnergyUnitPref::follow(this, [this] { if (p_text) show(); });

  refresh();
  p_zref->SetValue(p_z->GetValue());
  showControls();
}


void UnitCellPanel::refresh()
{
  if (!p_text) return;
  p_now = Side();
  finalSide(getCalculation(), p_now);
  const CellSites::Units u = CellSites::formulaUnits(p_now.atoms);
  if (!p_zByUser && u.whole && u.z > 0) p_z->SetValue(u.z);
  const int n = (int)CellStepSeries::cells(getCalculation()).size();
  p_step->SetRange(0, n);
  show();
}


void UnitCellPanel::showControls()
{
  const int k = p_kind->GetSelection();
  p_step->Show(k == STEP);
  p_stepNote->Show(k == STEP);
  p_choose->Show(k == CIF || k == CALCULATION);
  p_typed->Show(k == TYPED);
  p_zrefLabel->Show(k == TYPED);
  p_zref->Show(k == TYPED);
  Layout();
}


bool UnitCellPanel::readCif(const std::string& path)
{
  std::ifstream in(path.c_str());
  Fragment frag;
  Side s;
  p_problem.clear();
  if (!in || !CifIO::read(frag, in, false)) {
    p_problem = "The CIF file could not be read" +
                (in && !CifIO::lastError().empty() ? ": " + CifIO::lastError() : std::string(".")) ;
    return false;
  }
  CifIO::takeWarnings();
  if (!fromFragment(frag, s)) {
    p_problem = "The CIF file has no unit cell.";
    return false;
  }
  s.label = path.substr(path.find_last_of("/\\") + 1);
  p_cif = s;
  return true;
}


bool UnitCellPanel::readCalculation(const std::string& where)
{
  Side s;
  p_problem.clear();
  const EcceURL url(where);
  IPropCalculation *calc = CalculationFactory::canOpen(url) ? CalculationFactory::open(url) : 0;
  if (!finalSide(calc, s)) {
    p_problem = "That calculation has no unit cell.";
    return false;
  }
  p_other = s;
  return true;
}


void UnitCellPanel::choose()
{
  if (p_kind->GetSelection() == CIF) {
    wxString path;
    if (ecceLocalFile(this, "Reference cell", "CIF files (*.cif)|*.cif",
                      wxFD_OPEN | wxFD_FILE_MUST_EXIST, "UnitCellReference", path))
      readCif(path.ToStdString());
  } else {
    OpenCalculationDialog dialog(this);
    if (dialog.ShowModal() != wxID_CANCEL)
      readCalculation(dialog.GetPath().ToStdString());
  }
}


void UnitCellPanel::show()
{
  const int k = p_kind->GetSelection();
  const double z = p_z->GetValue();
  const CellSites::Units u = CellSites::formulaUnits(p_now.atoms);
  Side ref;
  std::string t, why = p_problem;
  if (k == STEP) {
    const std::vector<CellCompare::Cell> cells = CellStepSeries::cells(getCalculation());
    const int step = p_step->GetValue();
    if (cells.empty()) {
      why = "The cell did not change in this calculation. Choose a CIF file, another "
            "calculation or typed values as the reference.";
    } else if (step >= 1 && step <= (int)cells.size()) {
      ref = p_now;                    // the same atoms in the cell of that step
      ref.cell = cells[step - 1];
      ref.hasEnergy = false;
      ref.label = "step " + std::to_string(step) + " of " + std::to_string(cells.size());
    } else {
      Fragment frag;
      if (getCalculation()->getFragment(frag)) fromFragment(frag, ref);
      ref.label = "the input structure";
      // An imported output is stored with its last structure, not its first.
      ICalculation *c = dynamic_cast<ICalculation*>(getCalculation());
      if (c && c->getState() == ResourceDescriptor::STATE_LOADED &&
          std::fabs(ref.cell.volume - cells.back().volume) < 1e-4 * ref.cell.volume)
        why = "This calculation was imported from an output file, so its input structure "
              "is not stored. Choose step 1 or later, a CIF file or typed values.";
    }
  } else if (k == TYPED) {
    const std::string typed(p_typed->GetValue().utf8_str());
    if (!CellCompare::parse(typed, ref.cell))
      why = "Type a b c α β γ (Å and degrees), or one length for a cubic cell.";
    ref.label = "typed values";
  } else {
    ref = k == CIF ? p_cif : p_other;
    if (ref.label.empty() && why.empty())
      why = k == CIF ? "Choose a CIF file." : "Choose a calculation.";
  }

  const bool usable = why.empty() && ref.cell.volume > 0;
  if (!u.text.empty()) t += CellCompare::wrap("Contents of the cell: " + u.text) + "\n";
  if (usable) {
    t += "Final cell against " + ref.label + "\n\n";
    t += CellCompare::format(CellCompare::compare(p_now, ref, z, p_zref->GetValue()));
  } else {
    // The cell itself is worth seeing before there is a reference.
    using CellCompare::number;
    const CellCompare::Cell& c = p_now.cell;
    t += CellCompare::wrap(why) + "\n\na, b, c (Å)   " + number(c.a, 4) + "  " + number(c.b, 4) + "  " + number(c.c, 4) +
         "\nα, β, γ (°)   " + number(c.alpha, 3) + "  " + number(c.beta, 3) + "  " +
         number(c.gamma, 3) + "\nVolume (Å³)  " + number(c.volume, 3) +
         "\nVolume per formula unit (Å³)  " + number(c.volume / z, 3) +
         "\nDensity (g/cm³)  " + number(CellCompare::density(p_now.mass, c.volume), 4) + "\n";
  }
  t += CellCompare::energyText(p_now, usable ? ref : Side(), z, EnergyUnitPref::get());
  t += stressText(getCalculation());
  p_text->SetValue(wxString::FromUTF8(t.c_str()));
  p_text->ShowPosition(0);
}


bool UnitCellPanel::set(const std::string& what)
{
  const size_t eq = what.find('=');
  if (!p_text || eq == std::string::npos) return false;
  const std::string key = what.substr(0, eq), value = what.substr(eq + 1);
  bool ok = true;
  p_problem.clear();
  if (key == "z") {
    p_z->SetValue(atof(value.c_str()));
    p_zByUser = true;
  } else if (key == "zref") {
    p_zref->SetValue(atof(value.c_str()));
  } else if (key == "step") {
    p_kind->SetSelection(STEP);
    p_step->SetValue(atoi(value.c_str()));
  } else if (key == "cif") {
    p_kind->SetSelection(CIF);
    ok = readCif(value);
  } else if (key == "calc") {
    p_kind->SetSelection(CALCULATION);
    ok = readCalculation(value);
  } else if (key == "cell") {
    p_kind->SetSelection(TYPED);
    p_typed->ChangeValue(value);      // numbers separated by commas
  } else {
    return false;
  }
  showControls();
  show();
  return ok;
}


std::string UnitCellPanel::text() const
{
  return p_text ? std::string(p_text->GetValue().utf8_str()) : std::string();
}
