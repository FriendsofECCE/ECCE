#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <set>

#include "dsm/IPropCalculation.H"
#include "tdat/LatticeDef.H"
#include "tdat/LigandSelect.H"
#include "tdat/PropVector.H"
#include "tdat/Residue.H"
#include "tdat/SurfaceArea.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "util/BackgroundWork.H"
#include "util/Color.H"
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoIndexedFaceSet.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoMaterialBinding.H"
#include "inv/nodes/SoNormal.H"
#include "inv/nodes/SoNormalBinding.H"
#include "inv/nodes/SoPickStyle.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoShapeHints.H"
#include "inv/nodes/SoSwitch.H"
#ifdef OIV_COIN
#include <Inventor/nodes/SoTransparencyType.h>
#endif
#include "viz/AddDipoleMomentCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxviz/SGViewer.H"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/utils.h>

#include "Builder.H"
#include "MolSurfaceView.H"

using std::string;
using std::vector;

namespace {
const char *SWITCH = "MolecularSurface";
std::set<MolSurfaceView*> views;

//  The order of the "Surface of" choice.
enum Part { ALL, SELECTED, UNSELECTED, PROTEIN };
const char *PART_NAMES[] = {"all", "selected", "unselected", "protein"};

//  Amino and nucleic acids by residue name, as Tools > Receptor Surface takes them.
bool inPolymer(TAtm *t)
{
  const Residue *r = t->getResidue();
  if (!r) return false;
  string name = r->name();
  name.erase(0, name.find_first_not_of(' '));
  name.erase(name.find_last_not_of(' ') + 1);
  return LigandSelect::residueClass(name) == LigandSelect::RES_POLYMER;
}
}

const char *MolSurfaceView::MOLECULAR = "Molecular surface";
const char *MolSurfaceView::ACCESSIBLE = "Solvent-accessible surface";

struct MolSurfaceView::Job {
  vector<double> xyz, radius;
  vector<int> element;
  vector<int> atom;               // sphere -> atom of the fragment
  int atoms = 0;                  // of the fragment; spheres add the cell's images
  int part = ALL, chosen = 0;     // chosen: the frozen selection's atoms
  bool periodic = false;          // area and volume are per cell
  MolSurface::Cell cell;
  double probe = 1.4, spacing = 0.2;
  MolSurface::Kind kind = MolSurface::EXCLUDED;
  MolSurface::Mesh mesh;
  double polar = 0;               // of the area; Angstrom^2
  bool failed = false;
  std::atomic<bool> done{false};
};

double surfaceRadius(int z)
{
  return SurfaceArea::radius(z, SurfaceArea::ECCE).value;
}

SoSeparator *surfaceMeshNode(const MolSurface::Mesh& m, const vector<SbColor>& colours,
                             float transparency)
{
  const int nv = (int)m.vertices();
  SoSeparator *sep = new SoSeparator;
  SoPickStyle *pick = new SoPickStyle;
  pick->style = SoPickStyle::UNPICKABLE;   // atoms stay selectable through it
  sep->addChild(pick);
  SoShapeHints *hints = new SoShapeHints;
  hints->vertexOrdering = SoShapeHints::COUNTERCLOCKWISE;
  hints->shapeType = SoShapeHints::SOLID;
  sep->addChild(hints);
#ifdef OIV_COIN   // the vendored Inventor has no per-node transparency type
  SoTransparencyType *tt = new SoTransparencyType;
  tt->value = SoTransparencyType::BLEND;   // screen-door stipples and leaks into the overlay text
  sep->addChild(tt);
#endif
  SoMaterial *mat = new SoMaterial;
  mat->transparency = transparency;
  mat->specularColor.setValue(0.2f, 0.2f, 0.2f);
  mat->shininess = 0.3f;
  mat->diffuseColor.setValues(0, nv, colours.data());
  sep->addChild(mat);
  SoMaterialBinding *mb = new SoMaterialBinding;
  mb->value = SoMaterialBinding::PER_VERTEX_INDEXED;
  sep->addChild(mb);
  SoNormalBinding *nb = new SoNormalBinding;
  nb->value = SoNormalBinding::PER_VERTEX_INDEXED;
  sep->addChild(nb);
  SoCoordinate3 *co = new SoCoordinate3;
  co->point.setValues(0, nv, (const SbVec3f*)m.xyz.data());
  sep->addChild(co);
  SoNormal *no = new SoNormal;
  no->vector.setValues(0, nv, (const SbVec3f*)m.normal.data());
  sep->addChild(no);
  SoIndexedFaceSet *fs = new SoIndexedFaceSet;
  vector<int32_t> idx;
  idx.reserve(4 * m.triangles());
  for (size_t t = 0; t < m.triangles(); t++) {
    for (int k = 0; k < 3; k++) idx.push_back(m.tri[3 * t + k]);
    idx.push_back(-1);
  }
  fs->coordIndex.setValues(0, (int)idx.size(), idx.data());
  sep->addChild(fs);
  return sep;
}

bool MolSurfaceView::isKind(const string& name)
{
  return name == MOLECULAR || name == ACCESSIBLE;
}

MolSurfaceView::MolSurfaceView(PropertyPanel *host)
  : wxPanel(host), p_host(host), p_timer(this)
{
  p_show = new wxCheckBox(this, wxID_ANY, _("Show surface"));
  p_part = new wxChoice(this, wxID_ANY);
  p_part->Append(_("all atoms"));
  p_part->Append(_("the selected atoms"));
  p_part->Append(_("all but the selected atoms"));
  p_part->Append(_("the protein"));
  p_part->SetSelection(ALL);
  p_part->SetToolTip(_("The selected atoms are taken when chosen and kept through frame "
      "changes and later clicks; Use selection takes the selection again. "
      "The protein: the amino and nucleic acid residues"));
  p_useSelection = new wxButton(this, wxID_ANY, _("Use selection"));
  p_useSelection->Enable(false);
  p_colour = new wxChoice(this, wxID_ANY);
  p_colour->Append(_("One colour"));
  p_colour->Append(_("By element"));
  if (IPropCalculation *calc = host->getCalculation())
    p_chargeKeys = AddDipoleMomentCmd::bondChargeKeys(calc);
  for (const string& key : p_chargeKeys)
    p_colour->Append(wxString::Format(_("By charge (%s)"),
        wxString::FromUTF8(AddDipoleMomentCmd::bondChargeName(key).c_str())));
  p_colour->SetSelection(0);
  p_colour->SetToolTip(_("By charge: red negative, blue positive, white zero; "
      "the largest charge in the molecule has the full colour"));
  p_picker = new wxColourPickerCtrl(this, wxID_ANY, wxColour(120, 170, 220));
  p_probe = new wxSpinCtrlDouble(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 0.0, 5.0, 1.4, 0.1);
  p_probe->SetDigits(2);
  p_probe->SetToolTip(wxString::FromUTF8("Radius of the ball rolled over the atoms; 1.4 Å stands for water"));
  p_clear = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 0, 95, 40);
  p_text = new wxStaticText(this, wxID_ANY, wxEmptyString);

  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 5, 5);
  const int mid = wxALIGN_CENTER_VERTICAL;
  grid->Add(new wxStaticText(this, wxID_ANY, _("Surface of")), 0, mid);
  grid->Add(p_part, 0, mid);
  grid->AddSpacer(0);
  grid->Add(p_useSelection, 0, mid);
  grid->Add(p_colour, 0, mid);
  grid->Add(p_picker, 0, mid);
  grid->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Probe radius (Å)")), 0, mid);
  grid->Add(p_probe, 0, mid);
  grid->Add(new wxStaticText(this, wxID_ANY, _("See-through (%)")), 0, mid);
  grid->Add(p_clear, 0, mid);
  top->Add(p_show, 0, wxALL, 5);
  top->Add(grid, 0, wxLEFT|wxRIGHT, 5);
  top->Add(p_text, 0, wxEXPAND|wxALL, 5);
  SetSizer(top);

  p_show->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
    if (p_show->GetValue()) show(p_kind); else hide();
  });
  p_part->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { partChosen(); });
  p_useSelection->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { useSelection(); });
  p_colour->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { draw(); });
  p_picker->Bind(wxEVT_COLOURPICKER_CHANGED, [this](wxColourPickerEvent&) { draw(); });
  p_clear->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { draw(); });
  //  A new probe radius is part of atomState(), which the timer compares.
  Bind(wxEVT_TIMER, &MolSurfaceView::onTimer, this, p_timer.GetId());
  views.insert(this);
}

MolSurfaceView::~MolSurfaceView()
{
  p_timer.Stop();
  views.erase(this);
}

//  A panel can outlive its calculation's turn in the Builder: then this is null.
SGContainer *MolSurfaceView::scene() const
{
  Builder *b = p_host->builder();
  return b && b->shows(p_host->getCalculation()) ? b->getSG() : 0;
}

void MolSurfaceView::dropOrphan(Builder *builder)
{
  for (MolSurfaceView *v : views)
    if (v->p_show->GetValue() && v->p_host->builder() == builder && v->scene()) return;
  if (SGContainer *sg = builder->getSG())
    sg->getPropertySwitch(SWITCH)->removeAllChildren();
}

MolSurfaceView *MolSurfaceView::of(IPropCalculation *calculation)
{
  MolSurfaceView *found = 0;
  for (MolSurfaceView *v : views)
    if (v->p_host->getCalculation() == calculation && (!found || v->p_show->GetValue()))
      found = v;
  return found;
}

bool MolSurfaceView::setProbe(double angstrom)
{
  if (angstrom < p_probe->GetMin() || angstrom > p_probe->GetMax()) return false;
  p_probe->SetValue(angstrom);
  return true;
}

bool MolSurfaceView::setPart(const string& part)
{
  for (int k = ALL; k <= PROTEIN; k++)
    if (part == PART_NAMES[k]) {
      p_part->SetSelection(k);
      partChosen();
      return true;
    }
  return false;
}

//  Choosing a part with selected atoms takes them; with none selected, the
//  part taken before stays (going from "the selected" to "all but" keeps it).
void MolSurfaceView::partChosen()
{
  const int part = p_part->GetSelection();
  const bool usesSelection = part == SELECTED || part == UNSELECTED;
  p_useSelection->Enable(usesSelection);
  SGContainer *sg = scene();
  SGFragment *frag = sg ? sg->getFragment() : 0;
  if (usesSelection && frag && !frag->m_atomHighLight.empty()) p_frozen = frag->m_atomHighLight;
  if (p_show->GetValue()) start();
}

bool MolSurfaceView::setClear(int percent)
{
  if (percent < p_clear->GetMin() || percent > p_clear->GetMax()) return false;
  p_clear->SetValue(percent);
  draw();
  return true;
}

void MolSurfaceView::useSelection()
{
  SGContainer *sg = scene();
  SGFragment *frag = sg ? sg->getFragment() : 0;
  p_frozen = frag ? frag->m_atomHighLight : vector<int>();
  const int part = p_part->GetSelection();
  if (part != SELECTED && part != UNSELECTED) p_part->SetSelection(SELECTED);
  p_useSelection->Enable(true);
  if (p_show->GetValue()) start();
}

bool MolSurfaceView::setColour(const string& how, int n)
{
  int sel = -1;
  if (how == "one") sel = 0;
  else if (how == "element") sel = 1;
  else if (how == "charge" && n >= 1 && n <= (int)p_chargeKeys.size()) sel = 1 + n;
  if (sel < 0) return false;
  p_colour->SetSelection(sel);
  draw();
  return true;
}

string MolSurfaceView::info() const
{
  const int by = p_colour->GetSelection();
  const string colour = by == 0 ? "one" : by == 1 ? "element" : "charge" + std::to_string(by - 1);
  char buf[400];
  SGContainer *sg = scene();
  const int drawn = sg ? sg->getPropertySwitch(SWITCH)->getNumChildren() : 0;
  const bool have = p_mesh && !p_mesh->failed;
  snprintf(buf, sizeof buf, "shown=%d kind=%s probe=%.2f colour=%s area=%.2f volume=%.2f polar=%.2f atoms=%d of=%s selected=%d busy=%d drawn=%d controls=%d",
      p_show->GetValue() ? 1 : 0, p_kind.c_str(), p_probe->GetValue(), colour.c_str(),
      have ? p_mesh->mesh.area : 0.0, have ? p_mesh->mesh.volume : 0.0, have ? p_mesh->polar : 0.0,
      have ? p_mesh->atoms : 0, PART_NAMES[p_part->GetSelection()], (int)p_frozen.size(),
      p_job ? 1 : 0, drawn, IsShown() ? 1 : 0);
  if (have && p_mesh->periodic) {
    const size_t used = strlen(buf);
    snprintf(buf + used, sizeof buf - used, " cell=1 spheres=%d", (int)p_mesh->atom.size());
  }
  return buf;
}

void MolSurfaceView::show(const string& kind)
{
  p_kind = isKind(kind) ? kind : MOLECULAR;
  p_show->SetValue(true);
  start();
  p_timer.Start(200);
}

void MolSurfaceView::hide()
{
  p_timer.Stop();
  p_show->SetValue(false);
  p_job.reset();
  p_mesh.reset();
  p_state.clear();
  report("");
  draw();
}

//  Compared on a timer: the geometry steps, a vibration and an edit all move
//  the atoms, and none of them tells the panels.
string MolSurfaceView::atomState() const
{
  string s = p_kind + "|" + std::to_string(p_probe->GetValue()) + "|" +
      std::to_string(p_part->GetSelection()) + "|";
  for (int a : p_frozen) s.append((const char*)&a, sizeof a);
  s += "|";
  SGContainer *sg = scene();
  SGFragment *frag = sg ? sg->getFragment() : 0;
  for (int a = 0; frag && a < frag->numAtoms(); a++) {
    TAtm *t = frag->atomRef(a);
    const int z = t->atomicNumber();
    s.append((const char*)&z, sizeof z);
    s.append((const char*)t->coordinates(), 3 * sizeof(double));
  }
  MolSurface::Cell cell;
  if (cellOf(cell)) s.append((const char*)&cell, sizeof cell);
  return s;
}

bool MolSurfaceView::cellOf(MolSurface::Cell& cell) const
{
  SGContainer *sg = scene();
  SGFragment *frag = sg ? sg->getFragment() : 0;
  LatticeDef *lat = frag ? frag->getLattice() : 0;
  if (!lat) return false;
  vector<MPoint> *axes = lat->toVectors();
  const bool ok = axes && axes->size() == 3;
  if (ok) {
    MPoint corner = lat->getLatticeCorner();
    cell.origin[0] = corner.x(); cell.origin[1] = corner.y(); cell.origin[2] = corner.z();
    for (int k = 0; k < 3; k++) {
      cell.axes[3 * k] = (*axes)[k].x();
      cell.axes[3 * k + 1] = (*axes)[k].y();
      cell.axes[3 * k + 2] = (*axes)[k].z();
    }
  }
  delete axes;
  double f[3];
  return ok && cell.fractional(cell.origin, f);   // a flat cell is no cell
}

void MolSurfaceView::start()
{
  p_state = atomState();
  SGContainer *sg = scene();
  SGFragment *frag = sg ? sg->getFragment() : 0;
  auto job = std::make_shared<Job>();
  job->part = p_part->GetSelection();
  const int n = frag ? frag->numAtoms() : 0;
  vector<char> chosen(n, 0);
  for (int a : p_frozen)
    if (a >= 0 && a < n) chosen[a] = 1;     // an edit may have removed atoms
  job->chosen = (int)std::count(chosen.begin(), chosen.end(), 1);
  for (int a = 0; a < n; a++) {
    TAtm *t = frag->atomRef(a);
    if (t->atomicNumber() <= 0) continue;     // dummy atoms and point charges
    if ((job->part == SELECTED && !chosen[a]) || (job->part == UNSELECTED && chosen[a]) ||
        (job->part == PROTEIN && !inPolymer(t)))
      continue;
    const double *x = t->coordinates();
    job->xyz.insert(job->xyz.end(), x, x + 3);
    job->radius.push_back(surfaceRadius(t->atomicNumber()));
    job->element.push_back(t->atomicNumber());
    job->atom.push_back(a);
  }
  if (job->atom.empty()) {
    p_job.reset();
    p_mesh.reset();
    draw();
    report(job->part == SELECTED ? _("No atoms are selected: select atoms in the viewer, then press Use selection.") :
           job->part == UNSELECTED ? _("Every atom is selected: no atoms are left.") :
           job->part == PROTEIN ? _("This structure has no amino or nucleic acid residues.") :
           _("There are no atoms to draw a surface around."));
    return;
  }
  job->probe = p_probe->GetValue();
  job->kind = p_kind == ACCESSIBLE ? MolSurface::ACCESSIBLE : MolSurface::EXCLUDED;
  job->atoms = (int)job->atom.size();
  //  A crystal's atoms alone would give a molecule's surface: the solid's
  //  needs their images, and only the cell's part of it is drawn and measured.
  job->periodic = cellOf(job->cell);
  if (job->periodic) {
    const vector<double> xyz = job->xyz, radius = job->radius;
    const vector<int> element = job->element, atom = job->atom;
    vector<int> image;
    double h = 0.2;
    for (int pass = 0; pass < 2; pass++) {
      MolSurface::cellImages(xyz, radius, job->cell, job->probe, h, job->xyz, job->radius, image);
      const double fit = MolSurface::fittingSpacing(job->xyz, job->radius, job->probe);
      if (fit <= h) break;
      h = fit;                    // a coarser grid reaches further out
    }
    job->element.clear();
    job->atom.clear();
    for (int i : image) { job->element.push_back(element[i]); job->atom.push_back(atom[i]); }
    job->spacing = h;
  } else
    job->spacing = MolSurface::fittingSpacing(job->xyz, job->radius, job->probe);
  p_job = job;
  //  The surface before belongs to other atoms, another probe or another kind.
  p_mesh.reset();
  draw();
  report(_("Calculating the surface..."));
  //  Detached: closing the panel must not wait for a large molecule.
  BackgroundWork::start([job]() {
    try {
      job->mesh = job->periodic ?
          MolSurface::measuredInCell(job->xyz, job->radius, job->cell, job->kind, job->probe, job->spacing) :
          MolSurface::measured(job->xyz, job->radius, job->kind, job->probe, job->spacing);
      job->polar = SurfaceArea::shared(job->mesh, job->radius.size())
                       .of(SurfaceArea::polarAtoms(job->element, job->xyz));
    } catch (const std::exception&) { job->failed = true; }
    job->done = true;
  });
}

void MolSurfaceView::onTimer(wxTimerEvent&)
{
  if (!scene()) { hide(); return; }
  if (p_job) {
    if (!p_job->done) return;
    if (atomState() != p_state) { start(); return; }   // the atoms moved meanwhile
    p_mesh = p_job;
    p_job.reset();
    draw();
    const MolSurface::Mesh& m = p_mesh->mesh;
    if (p_mesh->failed) report(_("The surface could not be calculated: not enough memory."));
    else if (p_mesh->periodic) report(wxString::Format(wxString::FromUTF8(
        "Per cell: area %.1f Å², volume %.1f Å³\nPolar (N, O and their H) %.1f Å², apolar %.1f Å²\n"
        "%d atoms in the cell, %d with their images, probe %.2f Å, grid %.2f Å"),
        m.area, m.volume, p_mesh->polar, m.area - p_mesh->polar, p_mesh->atoms,
        (int)p_mesh->atom.size(), p_mesh->probe, p_mesh->spacing) +
        (m.triangles() == 0 ? wxString::FromUTF8(
        "\nThe probe does not get into this solid: there is no surface inside the cell, "
        "and the solid fills it. A smaller probe can show the gaps between the atoms.") : wxString()));
    else {
      const int k = p_mesh->atoms;
      const wxString of = p_mesh->part == SELECTED ? wxString::Format(_("Of %d selected atoms"), k) :
          p_mesh->part == UNSELECTED ? wxString::Format(_("Of %d atoms, all but the %d selected"), k, p_mesh->chosen) :
          p_mesh->part == PROTEIN ? wxString::Format(_("Of the protein's %d atoms"), k) :
          wxString::Format(_("%d atoms"), k);
      report(wxString::Format(wxString::FromUTF8(
          "Area %.1f Å², volume %.1f Å³\nPolar (N, O and their H) %.1f Å², apolar %.1f Å²\n"
          "%s, probe %.2f Å, grid %.2f Å"),
          m.area, m.volume, p_mesh->polar, m.area - p_mesh->polar, of, p_mesh->probe, p_mesh->spacing));
    }
  }
  if (atomState() != p_state) start();
}

void MolSurfaceView::report(const wxString& text)
{
  p_text->SetLabel(text);
  if (p_host->GetSizer()) p_host->Layout();
}

void MolSurfaceView::draw()
{
  p_picker->Enable(p_colour->GetSelection() == 0);
  SGContainer *sg = scene();
  if (!sg) return;
  SoSwitch *sw = sg->getPropertySwitch(SWITCH);
  sw->removeAllChildren();
  SGFragment *frag = sg->getFragment();
  if (p_mesh && frag && p_mesh->mesh.triangles() > 0) {
    const wxColour one = p_picker->GetColour();
    const int by = p_colour->GetSelection();
    PropVector *charges = by >= 2 && p_host->getCalculation() ? dynamic_cast<PropVector*>(
        p_host->getCalculation()->getProperty(p_chargeKeys[by - 2])) : 0;
    double most = 1e-6;
    if (charges) for (double q : charges->values()) most = std::max(most, std::fabs(q));
    TPerTab tpt;
    vector<SbColor> ofAtom;
    for (int a : p_mesh->atom) {
      SbColor c(one.Red() / 255.0f, one.Green() / 255.0f, one.Blue() / 255.0f);
      if (by == 1 && a < frag->numAtoms()) {
        const int z = frag->atomRef(a)->atomicNumber();
        const Color& k = tpt.color(z);
        if (z == 6) c.setValue(0.65f, 0.65f, 0.65f);     // neutral, not black
        else c.setValue(k.red(), k.green(), k.blue());
      } else if (by >= 2) {                              // red negative, blue positive
        const double q = charges && a < (int)charges->values().size() ?
            charges->values()[a] / most : 0.0;
        const float pale = (float)(1.0 - std::fabs(q));
        if (q < 0) c.setValue(1.0f, pale, pale); else c.setValue(pale, pale, 1.0f);
      }
      ofAtom.push_back(c);
    }
    vector<SbColor> colours;
    for (int a : p_mesh->mesh.atom) colours.push_back(ofAtom[a]);
    sw->addChild(surfaceMeshNode(p_mesh->mesh, colours, p_clear->GetValue() / 100.0f));
  }
  sw->whichChild = SO_SWITCH_ALL;
  p_host->builder()->getViewer().refreshRenderArea();
}

IMPLEMENT_DYNAMIC_CLASS(SurfacesPanel, VizPropertyPanel)

bool SurfacesPanel::Create(IPropCalculation *calculation, wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name)) return false;
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  p_kind = new wxChoice(this, wxID_ANY);
  p_kind->Append(MolSurfaceView::MOLECULAR);
  p_kind->Append(MolSurfaceView::ACCESSIBLE);
  p_kind->SetSelection(0);
  p_view = new MolSurfaceView(this);
  top->Add(p_kind, 0, wxALL, 5);
  top->Add(p_view, 1, wxEXPAND);
  SetSizer(top);
  p_kind->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { select(""); });
  return true;
}

void SurfacesPanel::select(const string& kind)
{
  if (!kind.empty()) p_kind->SetStringSelection(kind);
  p_view->show(p_kind->GetStringSelection().ToStdString());
}
