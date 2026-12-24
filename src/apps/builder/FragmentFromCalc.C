#include "FragmentFromCalc.H"

#include <algorithm>
#include <cmath>
#include <memory>

#include <wx/dcbuffer.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/PropertyTask.H"
#include "dsm/ICalculation.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "tdat/DensityPlane.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"

using std::string;
using std::vector;

namespace FragmentFromCalc {

string read(const EcceURL& url, Source& src)
{
  src = Source();
  PropertyTask *calc = dynamic_cast<PropertyTask*>(EDSIFactory::getResource(url));
  if (!calc) return "That is not a calculation with a structure.";
  std::unique_ptr<Fragment> f(calc->getFragmentStep(-1));
  if (!f || f->numAtoms() == 0) return "That calculation has no structure.";
  vector<int> to(f->numAtoms(), -1);
  bool whole = true;
  double sum = 0;
  for (size_t i = 0; i < f->numAtoms(); i++) {
    const TAtm *a = f->atomRef(i);
    if (a->isNub() || a->isDummy()) continue;
    const double *c = a->coordinates();
    const double q = a->partialCharge();
    to[i] = (int)src.mol.el.size();
    src.mol.el.push_back(a->atomicSymbol());
    src.mol.xyz.push_back({c[0], c[1], c[2]});
    src.mol.charge.push_back((int)floor(q + 0.5));
    whole = whole && fabs(q - floor(q + 0.5)) < 1e-6;
    sum += q;
  }
  if (src.mol.el.empty()) return "That calculation has no structure.";
  vector<TBond*> *all = f->bonds();
  for (TBond *b : *all) {
    const int i = to[b->atom1()->index()], j = to[b->atom2()->index()];
    if (i >= 0 && j >= 0) src.mol.bonds.push_back({i, j, b->order()});
  }
  delete all;
  src.charge = f->charge();
  // Computed atom charges are not formal ones, so they are not carried over.
  src.formal = whole && fabs(sum - src.charge) < 1e-6;
  if (!src.formal) std::fill(src.mol.charge.begin(), src.mol.charge.end(), 0);
  if (ICalculation *c = dynamic_cast<ICalculation*>(calc))
    src.multiplicity = std::max(1, (int)c->spinMultiplicity());
  return "";
}


string cut(const Source& src, const string& atom, string& text, string& notes,
           vector<int> *removed, int *join)
{
  string err;
  FragGraft::Mol frag;
  vector<int> gone;
  int at = -1;
  double order = 0;
  text.clear();
  notes.clear();
  const int first = FragGraft::atomNamed(src.mol.el, atom, err);
  if (first < 0 || !FragGraft::cutGroup(src.mol, first, frag, gone, at, order, err))
    return err;
  if (removed) *removed = gone;
  if (join) *join = at;
  int q = 0;
  for (int c : frag.charge) q += c;
  auto add = [&notes](const string& s) { notes += (notes.empty() ? "" : "\n") + s; };
  char num[16];
  snprintf(num, sizeof num, "%+d", src.formal ? q : src.charge);
  if (src.formal && q != 0)
    add(string("The fragment brings a charge of ") + num + ": check the charge of the "
        "calculation.");
  else if (!src.formal && src.charge != 0)
    add(string("The calculation it comes from has the charge ") + num + ", and its atoms "
        "do not say where it sits. It is not carried over: set the charge of this "
        "calculation yourself.");
  if (src.multiplicity > 1)
    add("The calculation it comes from has unpaired electrons (spin multiplicity " +
        std::to_string(src.multiplicity) + "): check the spin multiplicity of this one.");
  if (order > 1.25)
    add("The group was held by a double or triple bond, but the fragment is joined by a "
        "single bond: check the hydrogens on the joining atom.");
  if (frag.el.size() - 1 + gone.size() < src.mol.el.size())
    add("Other molecules or ions in that calculation are left out.");
  text = FragGraft::molToText(frag);
  return "";
}


View::View(wxWindow *parent, std::function<void(int)> onPick)
  : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(430, 330), wxBORDER_SIMPLE),
    p_onPick(onPick)
{
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetToolTip("Drag to turn the molecule. Click the hydrogen, or the first atom of the "
             "group, that the new bond replaces.");
  setMol(0);
  Bind(wxEVT_PAINT, &View::paint, this);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { Refresh(); e.Skip(); });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
    p_down = p_last = e.GetPosition();
    e.Skip();
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
    if (!e.LeftIsDown()) return;
    turn(e.GetX() - p_last.x, e.GetY() - p_last.y);
    p_last = e.GetPosition();
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
    const wxPoint d = e.GetPosition() - p_down;
    const int a = abs(d.x) + abs(d.y) < 5 ? atomAt(e.GetPosition()) : -1;
    if (a >= 0) p_onPick(a);
  });
}

void View::setMol(const FragGraft::Mol *mol)
{
  p_mol = mol;
  p_removed.clear();
  p_join = -1;
  // Start face on, a little turned, so atoms behind one another are seen apart.
  double axes[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  if (mol) {
    vector<double> xyz;
    for (const FragGraft::Vec& v : mol->xyz) xyz.insert(xyz.end(), v.begin(), v.end());
    const vector<DensityPlane::Plane> flat = DensityPlane::principalPlanes(xyz);
    if (!flat.empty())
      for (int k = 0; k < 3; k++) {
        axes[0][k] = flat[0].u[k];  axes[1][k] = flat[0].v[k];
        axes[2][k] = flat[0].u[(k+1)%3] * flat[0].v[(k+2)%3] -
                     flat[0].u[(k+2)%3] * flat[0].v[(k+1)%3];
      }
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) p_rot[i][j] = axes[i][j];
  turn(20, 25);
}

void View::mark(const vector<int>& removed, int join)
{
  p_removed.assign(p_mol ? p_mol->el.size() : 0, 0);
  for (int i : removed) p_removed[i] = 1;
  p_join = join;
  Refresh();
}

void View::turn(int dx, int dy)
{
  const double a = dy * 0.01, b = dx * 0.01;
  double t[3][3];
  for (int j = 0; j < 3; j++) {
    const double x = p_rot[0][j], y = p_rot[1][j], z = p_rot[2][j];
    const double x1 = cos(b)*x + sin(b)*z, z1 = -sin(b)*x + cos(b)*z;
    t[0][j] = x1;
    t[1][j] = cos(a)*y - sin(a)*z1;
    t[2][j] = sin(a)*y + cos(a)*z1;
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) p_rot[i][j] = t[i][j];
  Refresh();
}

// Pixels (x right, y down) and a depth that grows towards the viewer.  The
// scale comes from the farthest atom, so turning does not zoom.
void View::project(vector<double>& p, double& scale) const
{
  const size_t n = p_mol->el.size();
  double c[3] = {0, 0, 0}, far = 0;
  for (const FragGraft::Vec& v : p_mol->xyz) for (int k = 0; k < 3; k++) c[k] += v[k] / n;
  for (const FragGraft::Vec& v : p_mol->xyz)
    far = std::max(far, sqrt(pow(v[0]-c[0], 2) + pow(v[1]-c[1], 2) + pow(v[2]-c[2], 2)));
  const wxSize s = GetClientSize();
  scale = std::min(s.x, s.y) / (2 * (far + 0.8));
  p.resize(3 * n);
  for (size_t i = 0; i < n; i++) {
    double q[3];
    for (int k = 0; k < 3; k++)
      q[k] = p_rot[k][0] * (p_mol->xyz[i][0]-c[0]) + p_rot[k][1] * (p_mol->xyz[i][1]-c[1]) +
             p_rot[k][2] * (p_mol->xyz[i][2]-c[2]);
    p[3*i] = s.x / 2.0 + scale * q[0];
    p[3*i+1] = s.y / 2.0 - scale * q[1];
    p[3*i+2] = q[2];
  }
}

static double ballRadius(const string& el, double scale)
{
  return std::max(7.0, std::min(24.0, scale * (el == "H" ? 0.24 : 0.36)));
}

wxPoint View::position(int atom) const
{
  vector<double> p;
  double s;
  if (!p_mol || atom < 0 || atom >= (int)p_mol->el.size()) return wxPoint(-1, -1);
  project(p, s);
  return wxPoint(wxRound(p[3*atom]), wxRound(p[3*atom+1]));
}

int View::atomAt(const wxPoint& at) const
{
  if (!p_mol || p_mol->el.empty()) return -1;
  vector<double> p;
  double s;
  project(p, s);
  int best = -1;
  for (size_t i = 0; i < p_mol->el.size(); i++) {
    const double r = ballRadius(p_mol->el[i], s) + 1;
    if (pow(p[3*i]-at.x, 2) + pow(p[3*i+1]-at.y, 2) <= r * r &&
        (best < 0 || p[3*i+2] > p[3*best+2])) best = (int)i;
  }
  return best;
}

static wxColour elementColour(const string& el)
{
  if (el == "H") return wxColour(245, 245, 245);
  if (el == "C") return wxColour(170, 170, 170);
  if (el == "N") return wxColour(130, 160, 255);
  if (el == "O") return wxColour(255, 120, 110);
  if (el == "S") return wxColour(240, 215, 80);
  if (el == "P") return wxColour(255, 175, 90);
  if (el == "F" || el == "Cl") return wxColour(130, 220, 130);
  if (el == "Br" || el == "I") return wxColour(210, 150, 190);
  return wxColour(150, 205, 215);
}

void View::paint(wxPaintEvent&)
{
  wxAutoBufferedPaintDC dc(this);
  dc.SetBackground(*wxWHITE_BRUSH);
  dc.Clear();
  if (!p_mol || p_mol->el.empty()) return;
  vector<double> p;
  double s;
  project(p, s);
  auto gone = [this](int i) { return i < (int)p_removed.size() && p_removed[i]; };
  // Back to front: a bond is drawn at the depth of its rear atom.
  vector<std::pair<double, int> > order;
  for (size_t i = 0; i < p_mol->el.size(); i++) order.push_back({p[3*i+2], (int)i});
  for (size_t b = 0; b < p_mol->bonds.size(); b++)
    order.push_back({std::min(p[3*p_mol->bonds[b].a+2], p[3*p_mol->bonds[b].b+2]) - 1e-6,
                     -1 - (int)b});
  std::sort(order.begin(), order.end());
  wxFont font = GetFont();
  font.SetPointSize(std::max(7, font.GetPointSize() - 1));
  dc.SetFont(font);
  for (const auto& o : order) {
    if (o.second < 0) {
      const FragGraft::Bond& b = p_mol->bonds[-1 - o.second];
      const bool light = gone(b.a) || gone(b.b);
      dc.SetPen(wxPen(light ? wxColour(205, 205, 205) : wxColour(90, 90, 90),
                      light ? 2 : 4, light ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID));
      dc.DrawLine(wxRound(p[3*b.a]), wxRound(p[3*b.a+1]), wxRound(p[3*b.b]), wxRound(p[3*b.b+1]));
      continue;
    }
    const int i = o.second;
    const wxPoint at(wxRound(p[3*i]), wxRound(p[3*i+1]));
    if (gone(i)) {
      dc.SetPen(wxPen(wxColour(160, 160, 160), 1, wxPENSTYLE_SHORT_DASH));
      dc.SetBrush(*wxWHITE_BRUSH);
      dc.SetTextForeground(wxColour(130, 130, 130));
    } else {
      dc.SetPen(i == p_join ? wxPen(wxColour(200, 0, 0), 3) : wxPen(wxColour(70, 70, 70), 1));
      dc.SetBrush(wxBrush(elementColour(p_mol->el[i])));
      dc.SetTextForeground(*wxBLACK);
    }
    dc.DrawCircle(at, wxRound(ballRadius(p_mol->el[i], s)));
    const wxString name = wxString::FromUTF8(p_mol->el[i].c_str()) << (i + 1);
    const wxSize ext = dc.GetTextExtent(name);
    dc.DrawText(name, at.x - ext.x / 2, at.y - ext.y / 2);
  }
}


namespace {
struct Node : public wxTreeItemData {
  explicit Node(const string& u) : url(u) {}
  string url;
  bool filled = false;
};
}

Dialog::Dialog(wxWindow *parent, const string& current)
  : wxDialog(parent, wxID_ANY, "Fragment from Another Calculation", wxDefaultPosition,
             wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    p_current(current)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_tree = new wxTreeCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(270, 330),
                          wxTR_HAS_BUTTONS | wxTR_HIDE_ROOT | wxTR_LINES_AT_ROOT | wxTR_SINGLE);
  row->Add(p_tree, 2, wxEXPAND | wxRIGHT, 6);
  p_view = new View(this, [this](int a) {
    p_atom->SetValue(wxString::FromUTF8(p_src.mol.el[a].c_str()) << (a + 1));
  });
  row->Add(p_view, 3, wxEXPAND);
  top->Add(row, 1, wxALL | wxEXPAND, 6);
  wxBoxSizer *line = new wxBoxSizer(wxHORIZONTAL);
  line->Add(new wxStaticText(this, wxID_ANY, "Hydrogen, or first atom of the group, to leave out:"),
            0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, 6);
  p_atom = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(80, -1));
  p_atom->SetToolTip("Click the atom in the picture, or type it: H5, or only 5.");
  line->Add(p_atom);
  top->Add(line, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  p_info = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 96),
                          wxTE_MULTILINE | wxTE_READONLY);
  top->Add(p_info, 0, wxLEFT | wxRIGHT | wxEXPAND, 6);
  top->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 6);
  SetSizerAndFit(top);

  // The user's own projects, and the open calculation's when it is elsewhere.
  const wxTreeItemId root = p_tree->AddRoot("");
  vector<EcceURL> tops;
  EDSIServerCentral central;
  tops.push_back(central.getDefaultUserHome());
  EcceURL folder;
  if (!current.empty()) {
    folder = EcceURL(current).getParent();
    auto under = [&folder](const EcceURL& t) {
      return folder.toString() == t.toString() || folder.isChildOf(t);
    };
    if (!under(tops[0])) {
      const EcceURL home = EDSIServerCentral::getUserHome(EcceURL(EcceURL(current).getEcceRoot()));
      tops.push_back(under(home) ? home : folder);
    }
  }
  for (const EcceURL& t : tops) {
    const wxTreeItemId id = p_tree->AppendItem(root, wxString::FromUTF8(t.getFilePathTail().c_str()),
                                               -1, -1, new Node(t.toString()));
    p_tree->SetItemHasChildren(id);
  }
  p_tree->Bind(wxEVT_TREE_ITEM_EXPANDING, [this](wxTreeEvent& e) { fill(e.GetItem()); });
  p_tree->Bind(wxEVT_TREE_SEL_CHANGED, [this](wxTreeEvent& e) {
    Node *n = e.GetItem().IsOk() ? static_cast<Node*>(p_tree->GetItemData(e.GetItem())) : 0;
    if (n && !p_tree->ItemHasChildren(e.GetItem())) choose(n->url);
  });
  p_atom->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { update(); });

  // Open the tree down to the calculation's folder.
  wxTreeItemId at = p_tree->GetLastChild(root);
  while (at.IsOk() && !current.empty()) {
    p_tree->Expand(at);
    wxTreeItemIdValue cookie;
    wxTreeItemId next;
    for (wxTreeItemId k = p_tree->GetFirstChild(at, cookie); k.IsOk();
         k = p_tree->GetNextChild(at, cookie)) {
      const string u = static_cast<Node*>(p_tree->GetItemData(k))->url;
      if (p_tree->ItemHasChildren(k) &&
          (folder.toString() == u || folder.isChildOf(EcceURL(u)))) next = k;
    }
    if (!next.IsOk()) p_tree->ScrollTo(at);
    at = next;
  }
  if (current.empty()) p_tree->Expand(p_tree->GetLastChild(root));
  update();
}

// Folders are read when they are opened: a whole data server can be large.
void Dialog::fill(const wxTreeItemId& item)
{
  Node *n = static_cast<Node*>(p_tree->GetItemData(item));
  if (!n || n->filled) return;
  n->filled = true;
  Resource *folder = EDSIFactory::getResource(EcceURL(n->url));
  vector<Resource*> *kids = folder ? folder->getChildren() : 0;
  for (size_t i = 0; kids && i < kids->size(); i++) {
    Resource *r = (*kids)[i];
    const ResourceDescriptor::CONTENTTYPE type = r->getContentType();
    const bool isFolder = type == ResourceDescriptor::CT_PROJECT ||
                          type == ResourceDescriptor::CT_SESSION;
    if (!isFolder && !dynamic_cast<PropertyTask*>(r)) continue;
    const string url = r->getURL().toString();
    if (url == p_current) continue;
    const wxTreeItemId id = p_tree->AppendItem(item, wxString::FromUTF8(r->getName().c_str()),
                                               -1, -1, new Node(url));
    if (isFolder) p_tree->SetItemHasChildren(id);
  }
  if (p_tree->GetChildrenCount(item, false) == 0) p_tree->SetItemHasChildren(item, false);
}

void Dialog::choose(const string& url)
{
  p_name = EcceURL(url).getFilePathTail();
  const string err = read(EcceURL(url), p_src);
  p_view->setMol(&p_src.mol);
  p_atom->ChangeValue("");
  update();
  if (!err.empty()) say(p_name + ": " + err);
}

void Dialog::say(const string& text)
{
  p_info->ChangeValue(wxString::FromUTF8(text.c_str()));
}

string Dialog::said() const { return string(p_info->GetValue().ToUTF8()); }

void Dialog::update()
{
  p_text.clear();
  p_notes.clear();
  vector<int> gone;
  int join = -1;
  const string atom(p_atom->GetValue().ToUTF8());
  if (p_src.mol.el.empty()) {
    say("Choose a calculation on the left. Its last geometry is shown.");
  } else if (atom.empty()) {
    say(p_name + ": click the hydrogen that the new bond replaces, or the first atom of "
        "an end group such as CH3. The rest of the molecule becomes the new group.");
  } else {
    const string err = cut(p_src, atom, p_text, p_notes, &gone, &join);
    if (!err.empty()) say(err);
    else {
      string out;
      for (int i : gone) out += " " + p_src.mol.el[i] + std::to_string(i + 1);
      say("Left out (dashed):" + out + ".\nThe new group is joined at " +
          p_src.mol.el[join] + std::to_string(join + 1) + " (red ring)." +
          (p_notes.empty() ? "" : "\n" + p_notes));
    }
  }
  p_view->mark(gone, join);
  if (wxWindow *ok = FindWindow(wxID_OK)) ok->Enable(!p_text.empty());
}

void Dialog::clickAtom(int atom)
{
  const wxPoint at = p_view->position(atom);
  for (wxEventType t : {wxEVT_LEFT_DOWN, wxEVT_LEFT_UP}) {
    wxMouseEvent e(t);
    e.SetEventObject(p_view);
    e.SetPosition(at);
    p_view->GetEventHandler()->ProcessEvent(e);
  }
}

}  // namespace FragmentFromCalc
