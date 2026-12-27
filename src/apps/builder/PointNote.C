#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

#include <wx/sizer.h>
#include <wx/stattext.h>

#include "dsm/BandTop.H"
#include "dsm/ICalculation.H"
#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"
#include "dsm/QstStructures.H"
#include "dsm/TaskJob.H"
#include "dsm/VDoc.H"
#include "tdat/PropVector.H"
#include "tdat/ResultsFromCalc.H"
#include "tdat/TProperty.H"
#include "Builder.H"
#include "DensityMapPanel.H"
#include "DensityProfilePanel.H"
#include "MoDiagramPanel.H"
#include "MoPanel.H"
#include "PropertyPanel.H"
#include "PointNote.H"

static const char *NOTE_NAME = "orbitalPointNote";

namespace {

// The path panel's row of the selected point, per calculation: the
// calculation holds the table index, which need not equal the row.
std::map<std::string, int>& rowOf()
{
  static std::map<std::string, int> rows;
  return rows;
}

// Through ResultsFromCalc, as the path panels read them: it puts an IRC in
// path order, so the rows are those of the panel's table.
const std::vector<double> *pathValues(IPropCalculation *calc, const char *key)
{
  PropVector *v = dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, key));
  return v && !v->values().empty() ? &v->values() : 0;
}

struct Path {
  const std::vector<double> *coord;
  bool irc;
  const std::vector<double> *band;   // the images' energies of an NEB, else 0
  int points() const { return (int)coord->size(); }
};

bool readPath(IPropCalculation *calc, Path& path)
{
  if (!calc) return false;
  path.coord = pathValues(calc, "IRCCOORD");
  path.irc = path.coord != 0;
  const TaskJob *job = dynamic_cast<TaskJob*>(calc);
  path.band = path.irc && job &&
      tsImagesOnly(job->getProp(VDoc::getEcceNamespace() + ":runtype"))
          ? pathValues(calc, "IRCENERGY") : 0;
  if (!path.irc) path.coord = pathValues(calc, "SCANCOORD");
  return path.coord != 0;
}

int tsRow(const Path& path)
{
  // An image's coordinate is its number: 0 is the reactant.
  if (path.band) return bandTopImage(*path.band);
  for (int i = 0; i < path.points(); i++)
    if ((*path.coord)[i] == 0) return i;
  return -1;
}

// ORCA prints charges, moments and orbitals once, at the TS, before it
// follows the path; the other codes leave those of the last point computed.
bool printsAtTs(IPropCalculation *calc)
{
  const TaskJob *job = dynamic_cast<TaskJob*>(calc);
  const JCode *code = job ? job->application() : 0;
  return (code && code->getCodeName() == "ORCA") || calc->orbitalsAtSomePointsOnly();
}

int selectedRow(IPropCalculation *calc, const Path& path)
{
  std::map<std::string, int>::const_iterator r =
      rowOf().find(calc->getURL().toString());
  return r != rowOf().end() && r->second < path.points() ? r->second : -1;
}

std::string pointOf(const Path& path, int row)
{
  std::string s = "oint " + std::to_string(row + 1) + " of " +
                  std::to_string(path.points());
  if (path.irc && row == tsRow(path)) s += " (transition state)";
  return s;
}

// The panels whose numbers belong to one structure.  Those with a curve or a
// table over the whole run, and run totals, have no point to name.  Energy
// gradients are left out: which point's a code prints last on an IRC varies.
bool describesOnePoint(PropertyPanel *panel)
{
  static const std::set<std::string> classes = {
      "MullikenPanel", "MomentsPanel", "QuadPolePanel", "DefaultVecPanel",
      "UvVisPanel", "NmrPanel", "EigenValPanel", "TableAtomCoords",
      "VecAtomSpectrum", "VecAtomTensor", "SpinSpin", "ThermoPanel",
      "NModePanel", "OpdosPanel"};
  const std::string name = panel->getName();
  if (name.compare(0, 15, "Energy Gradient") == 0) return false;
  return classes.count(panel->getClass()) || name == "Energies" ||
         name == "\u27e8S\u00b2\u27e9" || name.compare(0, 4, "EPR ") == 0;
}

std::string panelPointNote(PropertyPanel *panel)
{
  IPropCalculation *calc = panel->getCalculation();
  Path path;
  if (!readPath(calc, path)) return std::string();
  const std::string cls = panel->getClass();
  const bool energies = panel->getName() == "Energies";
  // The Hessian of an IRC job is the one at its TS, whatever came after.
  const bool atTs = path.irc && !path.band && (cls == "NModePanel" || cls == "ThermoPanel" ||
                                 printsAtTs(calc));
  const int row = atTs ? tsRow(path) : propertiesPoint(calc);
  std::string s;
  if (row >= 0)
    s = "P" + pointOf(path, row) + (atTs ? "" : path.irc ? " (last computed)" : " (last point)");
  else
    s = atTs ? std::string("Transition state of the IRC") : std::string("Last computed point of the ") + (path.band ? "band" : "IRC");
  s += energies ? "." : "; not stored for the other points.";
  if (energies && path.irc && !atTs && calc->getProperty("EZEROPT"))
    s += " Zero-point and thermal terms: transition state.";
  const int sel = selectedRow(calc, path);
  if (sel >= 0 && sel != row) {
    s += " Selected: p" + pointOf(path, sel);
    const char *key = path.irc ? "IRCENERGY" : "SCANENERGY";
    const std::vector<double> *e = energies ? pathValues(calc, key) : 0;
    if (e && sel < (int)e->size())
      s += ", total energy " +
           std::string(wxString::Format("%.6f ", (*e)[sel]).utf8_str()) +
           ResultsFromCalc::property(calc, key)->units();
    s += ".";
  }
  return s;
}

void setNote(wxStaticText *note, const std::string& text)
{
  note->SetLabel(wxString::FromUTF8(text.c_str()));
  // A narrow dock would cut a line wrapped for a wide one.
  const int width = note->GetParent()->GetClientSize().x - 12;
  note->Wrap(width < 180 ? 320 : std::min(width, 480));
}

}


int propertiesPoint(IPropCalculation *calc)
{
  Path path;
  if (!readPath(calc, path)) return -1;
  if (!path.irc) return path.points() - 1;
  if (!path.band && printsAtTs(calc)) return tsRow(path);
  // The end computed last depends on the code and the directions asked for;
  // the total energy tells which.  Two equal ends (a symmetric path) do not.
  const std::vector<double> *e = pathValues(calc, "IRCENERGY");
  TProperty *te = calc->getProperty("TE");
  if (!e || !te || (int)e->size() != path.points() ||
      te->units() != ResultsFromCalc::property(calc, "IRCENERGY")->units()) return -1;
  const double last = te->scalarize();
  // Gaussian's path summary gives energies to 1e-5 hartree.
  const bool first = fabs(e->front() - last) < 2e-5;
  const bool end = fabs(e->back() - last) < 2e-5;
  if (first == end) return -1;
  return first ? 0 : path.points() - 1;
}


static bool rigidScan(IPropCalculation *calc)
{
  ICalculation *c = dynamic_cast<ICalculation*>(calc);
  return c && c->runtype().name() == "Energy";
}

std::string orbitalPointNote(IPropCalculation *calc)
{
  Path path;
  if (!readPath(calc, path)) return std::string();
  const std::string kind = path.irc ? "IRC" : "scan";
  const int sel = selectedRow(calc, path);
  if (calc->hasPointOrbitals()) {
    const bool some = calc->orbitalsAtSomePointsOnly();
    if (sel >= 0 && calc->orbitalPoint() >= 0 &&
        (!some || calc->pointHasOrbitals(calc->orbitalPoint())))
      return "Orbitals and density of " + (some ? "" : kind + " ") + "p" +
             pointOf(path, sel) + ".";
    if (some && !calc->getProperty("PTMO"))
      return "ORCA gives orbitals only at the TS of an IRC. Select the TS "
             "point in the IRC Path panel to see them; there are none for "
             "the other points.";
    if (some)
      return "ORCA gives orbitals at the TS and the two end points of an "
             "IRC. Select one of them in the IRC Path panel to see them; "
             "there are none for the other points.";
  }
  const int row = propertiesPoint(calc);
  std::string s = "Orbitals and density of the last computed point of this " + kind;
  if (row >= 0) s += " (p" + pointOf(path, row) + ")";
  if (calc->hasPointOrbitals())
    return s + ". Select a point in the " +
           (path.irc ? "IRC Path" : rigidScan(calc) ? "Rigid Scan" : "Relaxed Scan") + " panel to see its orbitals.";
  s += "; they are not stored for the other points.";
  if (sel >= 0 && sel != row) s += " Selected: p" + pointOf(path, sel) + ".";
  return s;
}

wxStaticText *addOrbitalPointNote(wxWindow *parent, wxSizer *sizer,
                                  IPropCalculation *calc)
{
  const std::string text = orbitalPointNote(calc);
  if (text.empty() || !sizer) return 0;
  // A panel that rebuilds its controls keeps its one note.  The parent
  // argument matters: FindWindowByName alone searches every window.
  if (wxStaticText *old = dynamic_cast<wxStaticText*>(
          wxWindow::FindWindowByName(NOTE_NAME, parent))) {
    setNote(old, text);
    return old;
  }
  wxStaticText *label = new wxStaticText(parent, wxID_ANY,
                                         wxString::FromUTF8(text.c_str()),
                                         wxDefaultPosition, wxDefaultSize, 0,
                                         NOTE_NAME);
  label->Wrap(480);
  sizer->Insert(0, label, 0, wxEXPAND | wxALL, 4);
  return label;
}

void updatePointNote(PropertyPanel *panel)
{
  if (!panel || !panel->getCalculation()) return;
  const bool own = describesOnePoint(panel);
  wxStaticText *note = dynamic_cast<wxStaticText*>(
      wxWindow::FindWindowByName(NOTE_NAME, panel));
  // The orbital panels place their note themselves.
  if (!own && !note) return;
  const std::string text = own ? panelPointNote(panel)
                               : orbitalPointNote(panel->getCalculation());
  if (!note) {
    wxBoxSizer *top = dynamic_cast<wxBoxSizer*>(panel->GetSizer());
    if (text.empty() || !top || top->GetOrientation() != wxVERTICAL) return;
    note = new wxStaticText(panel, wxID_ANY, wxString(), wxDefaultPosition,
                            wxDefaultSize, 0, NOTE_NAME);
    top->Insert(0, note, 0, wxEXPAND | wxALL, 4);
  }
  setNote(note, text);
  note->Show(!text.empty());
  panel->Layout();
}

void updatePointNotes(IPropCalculation *calc, const wxWindow *owner)
{
  if (!calc) return;
  for (PropertyPanel *p : PropertyPanel::getPanels(calc->getURL().toString(), "", owner))
    if (!p->needsInitialization()) updatePointNote(p);
}

void selectPathPoint(IPropCalculation *calc, int tableIndex, int row,
                     const wxWindow *owner)
{
  if (!calc) return;
  const std::string url = calc->getURL().toString();
  const bool orbitals = calc->hasPointOrbitals();
  std::map<std::string, int>::const_iterator old = rowOf().find(url);
  if (old != rowOf().end() && old->second == row &&
      (!orbitals || calc->orbitalPoint() == tableIndex)) return;
  rowOf()[url] = row;
  if (orbitals) calc->orbitalPoint(tableIndex);
  updatePointNotes(calc, owner);
  if (!orbitals) return;
  for (PropertyPanel *p : PropertyPanel::getPanels(url, "", owner)) {
    if (MoPanel *m = dynamic_cast<MoPanel*>(p)) m->orbitalPointChanged();
    else if (DensityMapPanel *d = dynamic_cast<DensityMapPanel*>(p)) d->orbitalPointChanged();
    else if (DensityProfilePanel *f = dynamic_cast<DensityProfilePanel*>(p)) f->orbitalPointChanged();
    else if (MoDiagramPanel *g = dynamic_cast<MoDiagramPanel*>(p)) g->refresh();
  }
  //  Which surfaces are offered depends on the point's orbitals.
  for (PropertyPanel *p : PropertyPanel::getPanels(url, "", owner))
    if (dynamic_cast<MoPanel*>(p)) {
      if (auto *builder = p->builder())
        builder->surfacesChanged();
      break;
    }
}
