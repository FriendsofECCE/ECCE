// Receptor surface in the Builder's 3-D view (#1351).
#include "dock/MolSurface.H"
#include <cstddef>
#include "tdat/LigandSelect.H"
#include "tdat/Residue.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "util/Color.H"
#include "dock/PocketFinder.H"
#include "inv/nodes/SoSwitch.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoMaterialBinding.H"
#include "inv/nodes/SoNormalBinding.H"
#include "inv/nodes/SoNormal.H"
#include "inv/nodes/SoShapeHints.H"
#include "inv/nodes/SoPickStyle.H"
#ifdef OIV_COIN
#include <Inventor/nodes/SoTransparencyType.h>
#endif
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoIndexedFaceSet.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxviz/SGViewer.H"
#include <wx/progdlg.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/menu.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <set>
#include <thread>
#include "Builder.H"

struct MolSurfaceHolder {
  MolSurface::Mesh mesh;
  std::vector<int> fragIndex;   // mesh atom number -> fragment atom index
  int receptorAtoms = 0;
};

namespace {
std::string trimmed(std::string s)
{
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

template <class C> std::string resKey(C chain, int number, const std::string& name)
{
  return std::string(1, (char)chain) + "|" + std::to_string(number) + "|" + name;
}

// Hydrophobic tan, polar green, acidic red, basic blue, the rest grey.
void residueColour(const std::string& n, float c[3])
{
  static const std::set<std::string> hyd = {"ALA","VAL","LEU","ILE","MET","PHE","TRP","PRO","GLY","CYS"};
  static const std::set<std::string> pol = {"SER","THR","ASN","GLN","TYR"};
  c[0] = c[1] = c[2] = 0.6f;
  if (hyd.count(n)) { c[0] = 0.85f; c[1] = 0.75f; c[2] = 0.45f; }
  else if (pol.count(n)) { c[0] = 0.35f; c[1] = 0.8f; c[2] = 0.45f; }
  else if (n == "ASP" || n == "GLU") { c[0] = 0.9f; c[1] = 0.25f; c[2] = 0.25f; }
  else if (n == "LYS" || n == "ARG" || n == "HIS") { c[0] = 0.3f; c[1] = 0.4f; c[2] = 0.95f; }
}
}  // namespace

void Builder::drawReceptorSurface()
{
  SGContainer *sg = getSG();
  if (!sg) return;
  SoSwitch *sw = sg->getPropertySwitch("ReceptorSurface");
  sw->removeAllChildren();
  if (!p_surfOn || !p_surf || p_surf->mesh.vertices() == 0) {
    sw->whichChild = SO_SWITCH_NONE;
    getViewer().refreshRenderArea();
    return;
  }
  SGFragment *frag = sg->getFragment();
  const MolSurface::Mesh& m = p_surf->mesh;
  const std::size_t nv = m.vertices();

  // Colour per fragment atom, looked up through each vertex's nearest atom.
  TPerTab tpt;
  std::set<std::string> lining;
  if ((p_surfHilite || p_surfColor == "pocket") && p_pockets && p_pocketSel >= 1 &&
      p_pocketSel <= (int)p_pockets->pockets.size())
    for (const auto& l : p_pockets->pockets[p_pocketSel - 1].lining)
      lining.insert(resKey(l.chain, l.number, l.name));
  SoMaterial *mat = new SoMaterial;
  mat->transparency = p_surfTransp / 100.0f;
  mat->specularColor.setValue(0.2f, 0.2f, 0.2f);
  mat->shininess = 0.3f;
  std::vector<SbColor> cols(nv);
  for (std::size_t v = 0; v < nv; v++) {
    const int fi = p_surf->fragIndex[m.atom[v]];
    TAtm *t = frag->atomRef(fi);
    float c[3] = {0.7f, 0.7f, 0.7f};
    const Residue *r = t->getResidue();
    if (p_surfColor == "element") {
      const Color& k = tpt.color(t->atomicNumber());
      c[0] = k.red(); c[1] = k.green(); c[2] = k.blue();
      if (t->atomicNumber() == 6) { c[0] = c[1] = c[2] = 0.65f; }  // carbon: neutral, not black
    } else if (p_surfColor == "residue") {
      if (r) residueColour(trimmed(r->name()), c);
    } else if (p_surfColor == "pocket") {
      // Only the pocket: everything else pale, for a picture of the site alone.
      c[0] = c[1] = c[2] = 0.78f;
      if (r && lining.count(resKey(r->chain(), r->number(), trimmed(r->name())))) {
        c[0] = 1.0f; c[1] = 0.55f; c[2] = 0.0f;
      }
    }
    // The pocket is a TINT over whatever colouring is on, not a colouring of
    // its own: mixing toward orange keeps the element or residue underneath
    // readable, so you can see both what the site is made of and where it is.
    if (!lining.empty() && r &&
        lining.count(resKey(r->chain(), r->number(), trimmed(r->name())))) {
      const float k = 0.6f;              // how much of the tint shows
      const float o[3] = {1.0f, 0.55f, 0.0f};
      for (int j = 0; j < 3; j++) c[j] = c[j] * (1.0f - k) + o[j] * k;
    }
    cols[v].setValue(c[0], c[1], c[2]);
  }
  mat->diffuseColor.setValues(0, (int)nv, cols.data());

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
  sep->addChild(mat);
  SoMaterialBinding *mb = new SoMaterialBinding;
  mb->value = SoMaterialBinding::PER_VERTEX_INDEXED;
  sep->addChild(mb);
  SoNormalBinding *nb = new SoNormalBinding;
  nb->value = SoNormalBinding::PER_VERTEX_INDEXED;
  sep->addChild(nb);
  SoCoordinate3 *co = new SoCoordinate3;
  co->point.setValues(0, (int)nv, (const SbVec3f*)m.xyz.data());
  sep->addChild(co);
  SoNormal *no = new SoNormal;
  no->vector.setValues(0, (int)nv, (const SbVec3f*)m.normal.data());
  sep->addChild(no);
  SoIndexedFaceSet *fs = new SoIndexedFaceSet;
  const std::size_t nt = m.triangles();
  std::vector<int32_t> idx;
  idx.reserve(4 * nt);
  for (std::size_t t = 0; t < nt; t++) {
    idx.push_back(m.tri[3 * t]); idx.push_back(m.tri[3 * t + 1]);
    idx.push_back(m.tri[3 * t + 2]); idx.push_back(-1);
  }
  fs->coordIndex.setValues(0, (int)idx.size(), idx.data());
  sep->addChild(fs);
  sw->addChild(sep);
  sw->whichChild = SO_SWITCH_ALL;
  getViewer().refreshRenderArea();
}

string Builder::setReceptorSurface(bool on)
{
  SGFragment *frag = getSG()->getFragment();
  if (!on) {
    p_surfOn = false;
    drawReceptorSurface();
    syncSurfaceMenu();
    return "";
  }
  if (!frag || frag->numAtoms() == 0) return "there is no structure";
  if (p_surfBusy) return "a surface is already being computed";
  if (!p_surf || p_surfAtoms != frag->numAtoms()) {
    // The receptor is the polymer; a structure without one is all non-water.
    auto holder = std::make_shared<MolSurfaceHolder>();
    std::vector<double> xyz, rad;
    TPerTab tpt;
    bool polymer = false;
    for (int a = 0; a < frag->numAtoms() && !polymer; a++) {
      const Residue *r = frag->atomRef(a)->getResidue();
      polymer = r && LigandSelect::residueClass(trimmed(r->name())) == LigandSelect::RES_POLYMER;
    }
    for (int a = 0; a < frag->numAtoms(); a++) {
      TAtm *t = frag->atomRef(a);
      const Residue *r = t->getResidue();
      const LigandSelect::ResidueClass cls =
          r ? LigandSelect::residueClass(trimmed(r->name())) : LigandSelect::RES_POLYMER;
      if (cls == LigandSelect::RES_WATER) continue;
      if (polymer && cls != LigandSelect::RES_POLYMER) continue;
      const int z = t->atomicNumber();
      double rv = z > 0 ? tpt.vwr(z) : 0.0;   // vwr() is 0.0 for some elements
      if (!(rv > 0.0)) {
        const double cr = z > 0 ? tpt.covalentRadius(z) : 0.0;
        rv = cr > 0.0 ? cr + 0.8 : 1.8;
      }
      const double *p = t->coordinates();
      xyz.insert(xyz.end(), p, p + 3);
      rad.push_back(rv);
      holder->fragIndex.push_back(a);
    }
    if (rad.empty()) return "there is no receptor to draw";
    holder->receptorAtoms = (int)rad.size();
    p_surfBusy = true;
    std::atomic<bool> done(false);
    std::thread worker([&]() { holder->mesh = MolSurface::build(xyz, rad); done = true; });
    wxStopWatch clock;
    std::unique_ptr<wxProgressDialog> bar;
    while (!done) {
      if (!bar && clock.Time() > 500)
        bar.reset(new wxProgressDialog("Receptor surface", "Computing the molecular surface...",
                                       100, this, wxPD_APP_MODAL | wxPD_ELAPSED_TIME));
      if (bar) { bar->Pulse(); wxMilliSleep(30); }
      else wxMilliSleep(10);
    }
    worker.join();
    p_surfBusy = false;
    p_surfSeconds = holder->mesh.seconds;
    p_surf = holder;
    p_surfAtoms = frag->numAtoms();
  }
  p_surfOn = true;
  drawReceptorSurface();
  syncSurfaceMenu();
  return "";
}

void Builder::syncSurfaceMenu()
{
  if (!p_surfMenu) return;
  p_surfMenu->Check(ID_RECEPTOR_SURFACE, p_surfOn);
  const int t[4] = {0, 25, 60, 80};
  const int tid[4] = {ID_SURF_T0, ID_SURF_T25, ID_SURF_T60, ID_SURF_T80};
  for (int i = 0; i < 4; i++) if (p_surfTransp == t[i]) p_surfMenu->Check(tid[i], true);
  p_surfMenu->Check(p_surfColor == "residue" ? ID_SURF_C_RESIDUE :
                    p_surfColor == "pocket" ? ID_SURF_C_POCKET : ID_SURF_C_ELEMENT, true);
  p_surfMenu->Check(ID_SURF_HILITE, p_surfHilite);
}

// Transparency and colour from the menu: the same state the script hook sets.
void Builder::OnReceptorSurfaceStyle(wxCommandEvent& e)
{
  switch (e.GetId()) {
    case ID_SURF_T0: p_surfTransp = 0; break;
    case ID_SURF_T25: p_surfTransp = 25; break;
    case ID_SURF_T60: p_surfTransp = 60; break;
    case ID_SURF_T80: p_surfTransp = 80; break;
    case ID_SURF_C_ELEMENT: p_surfColor = "element"; break;
    case ID_SURF_C_RESIDUE: p_surfColor = "residue"; break;
    case ID_SURF_C_POCKET: p_surfColor = "pocket"; break;
    case ID_SURF_HILITE: p_surfHilite = !p_surfHilite; break;
  }
  drawReceptorSurface();
}

void Builder::OnReceptorSurface(wxCommandEvent& e)
{
  const string why = setReceptorSurface(e.IsChecked());
  if (!why.empty()) {
    syncSurfaceMenu();
    showMessage("Receptor surface: " + why + ".", true);
  }
}

// receptor surface on|off | transparency N | color element|residue|pocket | info
string Builder::receptorScriptCommand(const vector<string>& w)
{
  if (w.size() < 2 || w[1] != "surface" || w.size() < 3)
    return "FAIL: receptor surface on|off|transparency N|color element|residue|pocket|menu ITEM|info";
  const string& sub = w[2];
  if (sub == "on" || sub == "off") {
    const string why = setReceptorSurface(sub == "on");
    if (!why.empty()) return "FAIL: " + why;
  } else if (sub == "transparency" && w.size() == 4) {
    // 0 is opaque: asked for, so a receptor can be looked at as a solid
    // shape.  The pocket marker and the ligand are then behind it, which is
    // the user's choice; the surface stays unpickable either way.
    p_surfTransp = std::max(0, std::min(95, atoi(w[3].c_str())));
    drawReceptorSurface();
    syncSurfaceMenu();
  } else if (sub == "color" && w.size() == 4 &&
             (w[3] == "element" || w[3] == "residue" || w[3] == "pocket")) {
    p_surfColor = w[3];
    drawReceptorSurface();
  } else if (sub == "highlight" && w.size() == 4 &&
             (w[3] == "on" || w[3] == "off")) {
    p_surfHilite = w[3] == "on";
    drawReceptorSurface();
    syncSurfaceMenu();
  } else if (sub == "menu" && w.size() == 4) {
    // Fire the Tools > Receptor Surface menu item, as a click would.
    static const std::map<string, int> ids = {
      {"show", ID_RECEPTOR_SURFACE}, {"opaque", ID_SURF_T0}, {"solid", ID_SURF_T25},
      {"seethrough", ID_SURF_T60}, {"clear", ID_SURF_T80}, {"element", ID_SURF_C_ELEMENT},
      {"residue", ID_SURF_C_RESIDUE}, {"pocket", ID_SURF_C_POCKET},
      {"tint", ID_SURF_HILITE}};
    auto it = ids.find(w[3]);
    if (it == ids.end()) return "FAIL: menu show|opaque|solid|seethrough|clear|element|residue|pocket";
    if (it->second == ID_RECEPTOR_SURFACE) p_surfMenu->Check(it->second, !p_surfOn);
    else p_surfMenu->Check(it->second, true);
    wxCommandEvent ev(wxEVT_MENU, it->second);
    ev.SetInt(p_surfMenu->IsChecked(it->second));
    ev.SetEventObject(this);
    ProcessWindowEvent(ev);
  } else if (sub != "info") {
    return "FAIL: receptor surface on|off|transparency N|color element|residue|pocket|menu ITEM|info";
  }
  char b[256];
  snprintf(b, sizeof b, "surface=%s vertices=%d triangles=%d atoms=%d seconds=%.2f "
           "transparency=%d color=%s kind=solvent-excluded probe=1.4",
           p_surfOn ? "on" : "off", p_surf ? (int)p_surf->mesh.vertices() : 0,
           p_surf ? (int)p_surf->mesh.triangles() : 0, p_surf ? p_surf->receptorAtoms : 0,
           p_surfSeconds, p_surfTransp, p_surfColor.c_str());
  return b;
}
