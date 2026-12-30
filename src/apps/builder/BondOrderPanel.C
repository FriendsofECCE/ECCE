#include <cstdio>
#include <memory>
#include <vector>
#include <wx/checkbox.h>
#include <wx/dcclient.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "dsm/IPropCalculation.H"
#include "tdat/PropTable.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "util/GLPath.H"
#include "viz/freeglut_font_data.H"
#include "viz/ViewerText.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxgui/ewxGrid.H"
#include "wxviz/WxVizToolFW.H"
#include "inv/actions/SoGLRenderAction.H"
#include "inv/nodes/SoAnnotation.H"
#include "inv/nodes/SoCallback.H"
#include "inv/nodes/SoSwitch.H"

#include "BondNumbers.H"
#include "BondOrderPanel.H"

using std::string;
using std::vector;

IMPLEMENT_DYNAMIC_CLASS(BondOrderPanel, VizPropertyPanel)

struct BondOrderScene {
  SGContainer *sg = nullptr;
  vector<BondNumbers::Pair> pairs;
  string drawn;
};

namespace {

const char *SWITCH = "BONDORDER";

bool sameStructure(const vector<BondNumbers::Pair>& pairs, SGFragment *frag)
{
  if (!frag) return false;
  std::unique_ptr<double[]> xyz(frag->coordinates());
  if (!BondNumbers::belongTo(pairs, xyz.get(), frag->numAtoms())) return false;
  for (const BondNumbers::Pair& p : pairs)
    if (frag->atomRef(p.i)->atomicSymbol() != p.a ||
        frag->atomRef(p.j)->atomicSymbol() != p.b) return false;
  return true;
}

// Window position (y upwards) of a point under the current GL matrices.
BondNumbers::Point project(const GLdouble *mv, const GLdouble *pr, const GLint *vp,
                           const double *p)
{
  double eye[4], clip[4];
  for (int r = 0; r < 4; r++)
    eye[r] = mv[r]*p[0] + mv[4 + r]*p[1] + mv[8 + r]*p[2] + mv[12 + r];
  for (int r = 0; r < 4; r++)
    clip[r] = pr[r]*eye[0] + pr[4 + r]*eye[1] + pr[8 + r]*eye[2] + pr[12 + r]*eye[3];
  BondNumbers::Point out;
  out.inView = clip[3] > 0.;
  if (!out.inView) return out;
  out.x = vp[0] + vp[2]*(clip[0]/clip[3] + 1)/2;
  out.y = vp[1] + vp[3]*(clip[1]/clip[3] + 1)/2;
  out.depth = clip[2]/clip[3];
  return out;
}

// Text with its lower left corner at (x, y) pixels of the viewport.
void textAt(double x, double y, const char *text)
{
  glRasterPos3d(x, y, 0.);
  drawViewerText(0, text);
}

void drawNumbers(void *data, SoAction *action)
{
  if (!action->isOfType(SoGLRenderAction::getClassTypeId())) return;
  BondOrderScene& scene = **static_cast<std::shared_ptr<BondOrderScene>*>(data);
  scene.drawn.clear();
  SGFragment *frag = scene.sg->getFragment();
  if (!sameStructure(scene.pairs, frag)) return;

  GLdouble mv[16], pr[16];
  GLint vp[4];
  glGetDoublev(GL_MODELVIEW_MATRIX, mv);
  glGetDoublev(GL_PROJECTION_MATRIX, pr);
  glGetIntegerv(GL_VIEWPORT, vp);
  std::unique_ptr<double[]> xyz(frag->coordinates());
  vector<BondNumbers::Point> atoms;
  for (size_t i = 0; i < (size_t)frag->numAtoms(); i++)
    atoms.push_back(project(mv, pr, vp, xyz.get() + 3*i));

  std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
  vector<BondNumbers::Label> labels;
  vector<double> values;
  for (const TBond *bond : *bonds) {
    const int i = bond->atom1()->index(), j = bond->atom2()->index();
    for (const BondNumbers::Pair& p : scene.pairs)
      if ((p.i == i && p.j == j) || (p.i == j && p.j == i)) {
        BondNumbers::Label l;
        l.i = p.i;
        l.j = p.j;
        labels.push_back(l);
        values.push_back(p.value);
        break;
      }
  }
  // Four glyphs of 9 pixels; digits are 10 high, from 3 above the bottom.
  const double px = GLPath::contentScaleFactor();
  const double w = 36*px, h = 10*px, halo = 2*px;
  BondNumbers::place(labels, atoms, w + 2*halo, h + 2*halo, 9*px);

  GLint mode;
  glGetIntegerv(GL_MATRIX_MODE, &mode);
  glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable(GL_LIGHTING);
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glPushMatrix();
  glLoadIdentity();
  glOrtho(vp[0], vp[0] + vp[2], vp[1], vp[1] + vp[3], -1., 1.);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadIdentity();
  for (size_t k = labels.size(); k-- > 0; ) {
    const BondNumbers::Label& l = labels[k];
    if (!l.shown) continue;
    char text[32];
    snprintf(text, sizeof text, "%.2f", values[k]);
    const double x = l.x - w/2, y = l.y - h/2 - 3*px;
    // The raster position takes the colour current when it is set.
    glColor3f(1.f, 1.f, 1.f);
    for (int dx = -2; dx <= 2; dx++)
      for (int dy = -2; dy <= 2; dy++)
        if ((dx || dy) && dx*dx + dy*dy <= 5) textAt(x + dx*px, y + dy*px, text);
    glColor3f(0.05f, 0.05f, 0.25f);
    textAt(x, y, text);
    char line[80];
    snprintf(line, sizeof line, "%d-%d %s at %.0f,%.0f\n", l.i + 1, l.j + 1, text,
             l.x - vp[0], l.y - vp[1]);
    scene.drawn += line;
  }
  glPopMatrix();
  glMatrixMode(GL_PROJECTION);
  glPopMatrix();
  glMatrixMode(mode);
  glPopAttrib();
}

}

bool BondOrderPanel::Create(IPropCalculation *calculation, wxWindow *parent,
    wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
    const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name))
    return false;
  SetSizer(new wxBoxSizer(wxVERTICAL));
  p_grid = new ewxGrid(this, wxID_ANY, wxDefaultPosition, wxSize(200, 150),
                       wxSUNKEN_BORDER|wxHSCROLL|wxVSCROLL);
  p_grid->CreateGrid(0, 0, wxGrid::wxGridSelectRows);
  p_grid->SetRowLabelSize(0);
  // A table to read: no editor, and no cursor box that looks like one.
  p_grid->EnableEditing(false);
  p_grid->SetCellHighlightPenWidth(0);
  p_grid->SetCellHighlightROPenWidth(0);
  GetSizer()->Add(p_grid, 1, wxEXPAND|wxALL, 5);
  p_show = new wxCheckBox(this, wxID_ANY, "Show on the bonds in the Viewer");
  p_show->SetToolTip("Write each bond order on its bond, with two decimals. "
      "A number that would cover an atom or another number is left out until "
      "you turn or zoom the molecule.");
  GetSizer()->Add(p_show, 0, wxLEFT|wxRIGHT|wxBOTTOM, 5);
  adoptViewerToggle(p_show);
  p_note = new wxStaticText(this, wxID_ANY, "");
  GetSizer()->Add(p_note, 0, wxLEFT|wxRIGHT|wxBOTTOM, 5);
  p_note->Hide();
  return true;
}

void BondOrderPanel::fillTable()
{
  if (p_grid->GetNumberCols()) p_grid->DeleteCols(0, p_grid->GetNumberCols());
  if (p_grid->GetNumberRows()) p_grid->DeleteRows(0, p_grid->GetNumberRows());
  const set<string> names = getPropertyNames();
  PropTable *tab = names.empty() ? nullptr :
      dynamic_cast<PropTable*>(getCalculation()->getProperty(*names.begin()));
  if (!tab) return;
  const int rows = tab->rows(), cols = tab->columns();
  p_grid->InsertCols(0, cols + 1);
  p_grid->InsertRows(0, rows);
  p_grid->SetColLabelValue(0, "Atoms");
  for (int c = 0; c < cols; c++) {
    // Stored labels cannot hold a space: "Distance/Angstrom" is shown as
    // ECCE writes units elsewhere.
    wxString label = wxString::FromUTF8((*tab->colLabels())[c].c_str());
    if (label.EndsWith("/Angstrom", &label)) label += wxString(L" (\u00c5)");
    p_grid->SetColLabelValue(c + 1, label);
  }
  for (int r = 0; r < rows; r++) {
    p_grid->SetCellValue(r, 0, (*tab->rowLabels())[r].c_str());
    // The orders carry two decimals at most, the distances three.
    for (int c = 0; c < cols; c++)
      p_grid->SetCellValue(r, c + 1, wxString::Format(c == 0 ? "%.3f" : "%.2f",
                                                      tab->value(r, c)));
  }
  p_grid->AutoSize();
  p_grid->ClearSelection();
  fitColumns();
  // The table is filled before the panel is on screen: fit again once it is.
  CallAfter([this]() { if (p_grid) fitColumns(); });
}

void BondOrderPanel::fitColumns()
{
  wxClientDC dc(p_grid->GetGridWindow());
  for (int c = 0; c < p_grid->GetNumberCols(); c++) {
    dc.SetFont(p_grid->GetLabelFont());
    int need = dc.GetTextExtent(p_grid->GetColLabelValue(c)).x;
    for (int r = 0; r < p_grid->GetNumberRows(); r++) {
      dc.SetFont(p_grid->GetCellFont(r, c));
      need = wxMax(need, dc.GetTextExtent(p_grid->GetCellValue(r, c)).x);
    }
    // wxGrid's own margin.
    need += 10;
    if (p_grid->GetColSize(c) < need) {
      p_grid->SetColMinimalWidth(c, need);
      p_grid->SetColSize(c, need);
    }
  }
  p_grid->ForceRefresh();
}

void BondOrderPanel::refresh()
{
  if (!p_grid) return;
  fillTable();
  if (hasFocus()) draw();
}

void BondOrderPanel::receiveFocus()
{
  // The orders belong to the final geometry.
  selectFragStep(-1);
  draw();
}

void BondOrderPanel::loseFocus()
{
  SoSwitch *root = getFW().getSceneGraph().getPropertySwitch(SWITCH);
  root->whichChild = SO_SWITCH_NONE;
  root->removeAllChildren();
  p_scene.reset();
  if (p_note && p_note->IsShown()) {
    p_note->Hide();
    Layout();
  }
}

void BondOrderPanel::draw()
{
  SGContainer& sg = getFW().getSceneGraph();
  SoSwitch *root = sg.getPropertySwitch(SWITCH);
  root->removeAllChildren();
  p_scene = std::make_shared<BondOrderScene>();
  p_scene->sg = &sg;
  const set<string> names = getPropertyNames();
  PropTable *tab = names.empty() ? nullptr :
      dynamic_cast<PropTable*>(getCalculation()->getProperty(*names.begin()));
  for (int r = 0; tab && tab->columns() >= 2 && r < tab->rows(); r++) {
    BondNumbers::Pair p;
    if (!BondNumbers::parsePair((*tab->rowLabels())[r], p)) continue;
    p.distance = tab->value(r, 0);
    p.value = tab->value(r, 1);
    p_scene->pairs.push_back(p);
  }
  // An annotation is drawn after the molecule, so no atom covers a number.
  // The node or a copy of it can outlive the panel: its few bytes stay.
  auto *top = new SoAnnotation;
  auto *node = new SoCallback;
  node->setCallback(drawNumbers, new std::shared_ptr<BondOrderScene>(p_scene));
  top->addChild(node);
  root->addChild(top);
  root->whichChild = SO_SWITCH_ALL;

  const bool same = sameStructure(p_scene->pairs, sg.getFragment());
  p_note->SetLabel(same ? "" : "The structure in the Viewer is not the one these\n"
                               "bond orders were computed for: none are drawn.");
  p_note->Show(!same);
  Layout();
}

string BondOrderPanel::drawnText() const
{
  return p_scene ? p_scene->drawn : string();
}
