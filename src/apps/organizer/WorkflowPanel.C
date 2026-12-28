#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "wx/dcbuffer.h"
#include "wx/dcgraph.h"
#include "wx/tooltip.h"

#include <algorithm>
#include <fstream>
#include <functional>
#include "wx/statline.h"
#include "wx/spinctrl.h"
#include "wx/radiobut.h"
#include "wx/checklst.h"
#include <map>
#include <sstream>

#include "tdat/Fragment.H"
#include "util/Filesystem.H"
#include "util/ResourceUtils.H"
#include "util/Preferences.H"
#include "wxgui/ewxBitmap.H"
#include "wx/toolbar.h"

#include "dsm/CodeEntry.H"
#include "dsm/CodeChoice.H"
#include "dsm/PropertyTask.H"
#include "dsm/ResourceType.H"
#include "dsm/ScanPoint.H"
#include "dsm/VDoc.H"
#include "dsm/Session.H"

#include "wxgui/ewxWindowUtils.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/WxResourceTreeItemData.H"
#include "wxgui/WxStateImageList.H"

#include "dsm/QstStructures.H"
#include "CalcMgr.H"
#include "RateBox.H"
#include "wxgui/GibbsTreatmentPref.H"
#include "RateDetailsDialog.H"
#include "FragOrbBox.H"
#include "FragOrbDetailsDialog.H"
#include <wx/weakref.h>
#include "RecipePanel.H"
#include "WorkflowLayout.H"
#include "WorkflowPanel.H"

using std::string;
using std::vector;

namespace {

const int kMargin = kWfMargin;

wxColour codeColour(const WorkflowSteps::Code *c)
{
  const CodeEntry plain;  // its colour is that of a code without one
  return c ? wxColour(c->r, c->g, c->b) : wxColour(plain.r, plain.g, plain.b);
}

/// The Organizer tree's run-state icon: the image list is indexed by the
/// state itself, so a box and the tree can never disagree.
int stateIcon(ResourceDescriptor::RUNSTATE s)
{
  return (int)s;
}

struct Seg { wxPoint a, b; };

}  // namespace


/// One box of the drawing.
struct WfBox {
  Resource *step;
  Resource *source;
  wxRect rect;
  double row;
  bool hasIn = false;
};

typedef WfLayoutLink WfLink;


class WorkflowCanvas : public wxScrolledWindow
{
public:
  WorkflowCanvas(WorkflowPanel *panel)
    : wxScrolledWindow(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxHSCROLL | wxVSCROLL | wxBORDER_SUNKEN),
      p_panel(panel)
  {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetScrollRate(10, 10);
    GibbsTreatmentPref::follow(this, [this] { relayout(); Refresh(); });
    Bind(wxEVT_PAINT, &WorkflowCanvas::OnPaint, this);
    Bind(wxEVT_LEFT_DOWN, &WorkflowCanvas::OnClick, this);
    Bind(wxEVT_MOTION, &WorkflowCanvas::OnMotion, this);
    Bind(wxEVT_LEFT_DCLICK, &WorkflowCanvas::OnDClick, this);
    Bind(wxEVT_RIGHT_DOWN, &WorkflowCanvas::OnRightDown, this);
    Bind(wxEVT_CONTEXT_MENU, &WorkflowCanvas::OnContextMenu, this);

    // The Rate box's controls sit on the canvas and scroll with it.
    p_rateTField = new wxTextCtrl(this, wxID_ANY, "298.15", wxDefaultPosition, wxSize(90, -1),
                                  wxTE_PROCESS_ENTER);
    p_rateTField->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { applyRateT(); });
    p_rateTField->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &e) { applyRateT(); e.Skip(); });
    p_rateDetails = new wxButton(this, wxID_ANY, "Temperature range...");
    p_rateDetails->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { showRateDetails(); });
    p_rateTField->Hide();
    p_rateDetails->Hide();
    p_fragDetails = new wxButton(this, wxID_ANY, "Details...");
    p_fragDetails->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { showFragDetails(); });
    p_fragDetails->Hide();
  }

  /// The Fragment orbitals box as plain lines (test hook), brought into view.
  string fragOrbText()
  {
    relayout();
    Refresh();
    if (p_hasFrag)
      Scroll(std::max(0, (p_fragRect.x - 40) / 10), std::max(0, (p_fragRect.y - 10) / 10));
    return p_frag.text();
  }

  /// Opens the Details window without blocking (test hook); null when the
  /// box has no result.
  FragOrbDetailsDialog *fragDetails()
  {
    string complex, waiting;
    vector<string> fragments, names;
    if (!fragOrbRequest(WorkflowSteps::fragmentSteps(p_panel->p_session), complex, fragments,
                        names, waiting) || !waiting.empty())
      return 0;
    return new FragOrbDetailsDialog(this, complex, fragments, names, p_frag.level);
  }

  /// The Rate box as plain lines (test hook), after setting T when given.
  string rateText(const string &T)
  {
    if (!T.empty()) p_rateTField->SetValue(T);
    applyRateT();
    if (p_hasRate)   // bring the box into view for a picture
      Scroll(std::max(0, (p_rateRect.x - 40) / 10), std::max(0, (p_rateRect.y - 10) / 10));
    return p_rate.text();
  }

  /// Opens the Temperature range window (test hook); 0 when there is no rate.
  RateDetailsDialog *rateWindow(const string &range)
  {
    if (!range.empty()) { p_rateTField->SetValue(range); applyRateT(); }
    showRateDetails();
    return p_rateWindow;
  }

  /// G of the finished steps with the shared treatment.  ecce-thermo runs only
  /// when a step or the treatment has changed: a layout happens often.
  bool keyGibbs(const vector<KeyStep> &ks, const string &treatment, vector<double> &G)
  {
    string sig = treatment;
    vector<string> urls;
    vector<double> kelvin, values;
    vector<size_t> at;
    for (size_t i = 0; i < ks.size(); i++) {
      if (!ks[i].complete || !ks[i].thermo || !ks[i].term.state.problem.empty() ||
          !ks[i].term.state.thermo) continue;
      urls.push_back(ks[i].url);
      kelvin.push_back(ks[i].term.state.temperature);
      at.push_back(i);
      sig += "|" + ks[i].url + ":" + ks[i].stamp;
    }
    if (sig != p_keyGSig) {
      p_keyGSig = sig;
      p_keyG.clear();
      if (thermoGibbs(urls, kelvin, treatment, values)) p_keyG = values;
    }
    if (p_keyG.empty()) return false;
    G.assign(ks.size(), 0);
    for (size_t i = 0; i < at.size(); i++) G[at[i]] = p_keyG[i];
    return true;
  }

  void relayout()
  {
    p_boxes.clear();
    p_links.clear();
    Session *wf = p_panel->p_session;
    vector<WorkflowSteps::Node> nodes = WorkflowSteps::tree(wf);

    std::map<const Resource*, int> index;
    for (size_t i = 0; i < nodes.size(); i++) index[nodes[i].step] = (int)i;
    vector<WfLayoutNode> ln(nodes.size());
    for (size_t i = 0; i < nodes.size(); i++) {
      ln[i].depth = nodes[i].depth;
      ln[i].source = nodes[i].source ? index[nodes[i].source] : -1;
      for (size_t k = 0; k < nodes[i].in.size(); k++)
        ln[i].in.push_back(std::make_pair(index[nodes[i].in[k].source],
            WorkflowSteps::linkLabel(nodes[i].in[k].name)));
    }
    wxClientDC dc(this);
    dc.SetFont(GetFont());
    WfLayoutResult res = layoutWorkflow(dc, ln, p_panel->p_vertical);
    for (size_t i = 0; i < nodes.size(); i++) {
      WfBox b;
      b.step = nodes[i].step; b.source = nodes[i].source;
      b.row = res.rows[i]; b.rect = res.boxes[i]; b.hasIn = !nodes[i].in.empty();
      p_boxes.push_back(b);
    }
    p_links = res.links;
    int maxX = res.maxX, maxY = res.maxY;

    // A recipe workflow ends with its key-data box, right of the last column.
    p_keyRect = wxRect();
    p_key = KeyDataResult();
    p_hasKey = !WorkflowSteps::recipeId(wf).empty() && !nodes.empty();
    const vector<KeyStep> keySteps = WorkflowSteps::keySteps(wf);
    if (p_hasKey) {
      vector<double> G;
      const string treatment = GibbsTreatmentPref::get();
      if (keyGibbs(keySteps, treatment, G))
        p_key = keyData(keySteps, G, thermoTreatmentLabel(treatment));
      else
        p_key = keyData(keySteps);
      const int lh = dc.GetTextExtent("Ag").y + 4;
      const int kw = 540;
      p_keyLines.clear();
      if (!p_key.level.empty())
        p_keyLines.push_back(std::make_pair(wxString::FromUTF8(p_key.level.c_str()), wxString()));
      for (size_t i = 0; i < p_key.rows.size(); i++)
        p_keyLines.push_back(std::make_pair(
            wxString::FromUTF8(p_key.rows[i].first.c_str()),
            wxString::FromUTF8(p_key.rows[i].second.c_str())));
      // The note wraps at the card's width.
      wxString line;
      wxArrayString words = wxSplit(wxString::FromUTF8(p_key.note.c_str()), ' ');
      for (size_t i = 0; i < words.size(); i++) {
        wxString next = line.empty() ? words[i] : line + " " + words[i];
        if (dc.GetTextExtent(next).x > kw - 28 && !line.empty()) {
          p_keyLines.push_back(std::make_pair(line, wxString()));
          next = words[i];
        }
        line = next;
      }
      if (!line.empty()) p_keyLines.push_back(std::make_pair(line, wxString()));
      p_keyNote = line.empty() ? 0 : 1;
      p_keyRect = wxRect(maxX + 60, kMargin, kw, ((int)p_keyLines.size() + 2) * lh + 20);
      if (p_panel->p_vertical)
        p_keyRect.SetPosition(wxPoint(kMargin, maxY + 60));
      maxX = std::max(maxX, p_keyRect.GetRight());
      maxY = std::max(maxY, p_keyRect.GetBottom());
    }
    layoutRate(keySteps, dc, maxX, maxY);
    layoutFragOrb(dc, maxX, maxY);
    SetVirtualSize(maxX + kMargin, maxY + kMargin);
    p_drawing = wxSize(maxX + kMargin, maxY + kMargin);
  }

  /// Height that shows the whole drawing, with the horizontal scroll bar
  /// when the drawing is wider than the canvas.
  int drawingHeight() const
  {
    const int bar = p_drawing.x > GetClientSize().x
        ? wxSystemSettings::GetMetric(wxSYS_HSCROLL_Y, this) : 0;
    return p_drawing.y + std::max(bar, 0) + 2;
  }

  /// The Fragment orbitals box (#201) under the Rate or key-data box.
  /// ecce-fragorb runs only when one of the steps has changed.
  void layoutFragOrb(wxDC &dc, int &maxX, int &maxY)
  {
    p_fragRect = wxRect();
    const vector<FragStep> steps = WorkflowSteps::fragmentSteps(p_panel->p_session);
    string complex, waiting;
    vector<string> fragments, names;
    p_hasFrag = fragOrbRequest(steps, complex, fragments, names, waiting);
    if (!p_hasFrag) {
      p_frag = FragOrbBoxResult();
      p_fragSig.clear();
      p_fragDetails->Hide();
      return;
    }
    string sig;
    for (const FragStep &s : steps)
      sig += "|" + s.url + ":" + (s.complete ? "1" : "0") + ":" + s.stamp + ":" + s.state;
    if (sig != p_fragSig) {
      p_fragSig = sig;
      p_frag = fragOrbBox(steps);
    }
    const int lh = dc.GetTextExtent("Ag").y + 4;
    const int kw = 620;
    p_fragLines.clear();
    if (!p_frag.level.empty())
      p_fragLines.push_back(std::make_pair(wxString::FromUTF8(p_frag.level.c_str()), wxString()));
    for (const auto &r : p_frag.rows)
      p_fragLines.push_back(std::make_pair(wxString::FromUTF8(r.first.c_str()),
                                           wxString::FromUTF8(r.second.c_str())));
    // the note, then the warning (if any) as its own wrapped paragraph
    for (const std::string *para : {&p_frag.note, &p_frag.warning}) {
      wxString line;
      wxArrayString words = wxSplit(wxString::FromUTF8(para->c_str()), ' ');
      for (size_t i = 0; i < words.size(); i++) {
        wxString next = line.empty() ? words[i] : line + " " + words[i];
        if (dc.GetTextExtent(next).x > kw - 28 && !line.empty()) {
          p_fragLines.push_back(std::make_pair(line, wxString()));
          next = words[i];
        }
        line = next;
      }
      if (!line.empty()) p_fragLines.push_back(std::make_pair(line, wxString()));
    }
    const wxRect above = p_hasRate ? p_rateRect : p_hasKey ? p_keyRect : wxRect();
    const int h = ((int)p_fragLines.size() + 2) * lh + 20 + 40;
    if (p_panel->p_vertical)
      p_fragRect = wxRect(kMargin, above.IsEmpty() ? maxY + 60 : above.GetBottom() + 20, kw, h);
    else
      p_fragRect = wxRect(above.IsEmpty() ? maxX + 60 : above.x,
                          above.IsEmpty() ? kMargin : above.GetBottom() + 20, kw, h);
    maxX = std::max(maxX, p_fragRect.GetRight());
    maxY = std::max(maxY, p_fragRect.GetBottom());
    int sx, sy;
    CalcScrolledPosition(p_fragRect.GetRight() - 14 - p_fragDetails->GetSize().x,
                         p_fragRect.GetBottom() - 34, &sx, &sy);
    p_fragDetails->SetPosition(wxPoint(sx, sy));
    p_fragDetails->Show();
    p_fragDetails->Enable(p_frag.ready);
  }

  wxWeakRef<FragOrbDetailsDialog> p_fragWindow;

  void showFragDetails()
  {
    FragOrbDetailsDialog *d = fragDetails();
    if (!d) return;
    // Beside the Organizer, one at a time; a new one has the newest results.
    if (p_fragWindow) p_fragWindow->Destroy();
    p_fragWindow = d;
    d->Show();
  }

  /// The Rate box (#872) under the key-data box, or at its place when there is none.
  /// ecce-rate runs only when a reactant, TS or product step, or T, has changed.
  void layoutRate(const vector<KeyStep> &ks, wxDC &dc, int &maxX, int &maxY)
  {
    p_rateRect = wxRect();
    p_hasRate = false;
    RateRequest probe;
    string waiting;
    if (!rateRequest(ks, probe, waiting)) {
      p_rate = RateBoxResult();
      p_rateSig.clear();
      p_rateTField->Hide();
      p_rateDetails->Hide();
      return;
    }
    p_hasRate = true;
    const string treatment = GibbsTreatmentPref::get();
    string sig = treatment + "|" + p_rateTField->GetValue().ToStdString();
    for (const KeyStep &s : ks)
      if (!s.keyRole.empty())
        sig += "|" + s.keyRole + ":" + s.url + ":" + (s.complete ? "1" : "0") + ":" + s.stamp;
    if (sig != p_rateSig) {
      p_rateSig = sig;
      p_rate = rateBox(ks, p_rateTField->GetValue().ToStdString(), treatment);
    }
    const int lh = dc.GetTextExtent("Ag").y + 4;
    const int kw = 540;
    p_rateLines.clear();
    if (!p_rate.level.empty())
      p_rateLines.push_back(std::make_pair(wxString::FromUTF8(p_rate.level.c_str()), wxString()));
    for (const auto &r : p_rate.rows)
      p_rateLines.push_back(std::make_pair(wxString::FromUTF8(r.first.c_str()),
                                           wxString::FromUTF8(r.second.c_str())));
    wxString line;
    wxArrayString words = wxSplit(wxString::FromUTF8(p_rate.note.c_str()), ' ');
    for (size_t i = 0; i < words.size(); i++) {
      wxString next = line.empty() ? words[i] : line + " " + words[i];
      if (dc.GetTextExtent(next).x > kw - 28 && !line.empty()) {
        p_rateLines.push_back(std::make_pair(line, wxString()));
        next = words[i];
      }
      line = next;
    }
    if (!line.empty()) p_rateLines.push_back(std::make_pair(line, wxString()));
    const int top = p_hasKey ? p_keyRect.GetBottom() + 20 : kMargin;
    const int h = ((int)p_rateLines.size() + 2) * lh + 20 + 40;
    p_rateRect = p_panel->p_vertical
        ? wxRect(kMargin, p_hasKey ? top : maxY + 60, kw, h)
        : wxRect(p_hasKey ? p_keyRect.x : maxX + 60, top, kw, h);
    maxX = std::max(maxX, p_rateRect.GetRight());
    maxY = std::max(maxY, p_rateRect.GetBottom());
    const int cy = p_rateRect.GetBottom() - 34;
    int sx, sy;
    CalcScrolledPosition(p_rateRect.x + 70, cy, &sx, &sy);
    p_rateTField->SetPosition(wxPoint(sx, sy));
    CalcScrolledPosition(p_rateRect.GetRight() - 14 - p_rateDetails->GetSize().x, cy, &sx, &sy);
    p_rateDetails->SetPosition(wxPoint(sx, sy));
    p_rateTField->Show();
    p_rateDetails->Show();
    p_rateDetails->Enable(p_rate.ready);
  }

  vector<KeyStep> KeyStepsNow() { return WorkflowSteps::keySteps(p_panel->p_session); }

  void applyRateT()
  {
    if (p_rateTField->GetValue().ToStdString() == p_rateAppliedT) return;
    p_rateAppliedT = p_rateTField->GetValue().ToStdString();
    relayout();
    Refresh();
  }

  void showRateDetails()
  {
    RateRequest req;
    req.treatment = GibbsTreatmentPref::get();
    string waiting;
    if (!rateRequest(KeyStepsNow(), req, waiting) || !waiting.empty()) return;
    req.temperatures = p_rateTField->GetValue().ToStdString();
    // Beside the Organizer, one at a time; a new one has the newest results.
    if (p_rateWindow) p_rateWindow->Destroy();
    p_rateWindow = new RateDetailsDialog(this, req);
    p_rateWindow->Show();
  }

  wxWeakRef<RateDetailsDialog> p_rateWindow;

  const WfBox *boxAt(const wxPoint &unscrolled) const
  {
    for (size_t i = 0; i < p_boxes.size(); i++)
      if (p_boxes[i].rect.Contains(unscrolled)) return &p_boxes[i];
    return 0;
  }

  /// Labels that touch a box, a line, an arrow or another label.
  int overlaps() const
  {
    WfLayoutResult res;
    for (const WfBox &b : p_boxes) res.boxes.push_back(b.rect);
    res.links = p_links;
    int n = layoutOverlaps(res);
    if (p_hasKey)
      for (const WfLink &l : p_links)
        if (l.label.Intersects(p_keyRect)) n++;
    return n;
  }

  string report() const
  {
    int boxOverlaps = 0, rankErrors = 0;
    for (size_t i = 0; i < p_boxes.size(); i++)
      for (size_t j = i + 1; j < p_boxes.size(); j++)
        if (p_boxes[i].rect.Intersects(p_boxes[j].rect)) boxOverlaps++;
    int diagonals = 0;
    for (const WfLink &l : p_links) {
      if (p_panel->p_vertical ? l.p3.y <= l.p0.y : l.p3.x <= l.p0.x)
        rankErrors++;
      const wxPoint pts[4] = {l.p0, l.p1, l.p2, l.p3};
      for (int k = 0; k < 3; k++)
        if (pts[k].x != pts[k + 1].x && pts[k].y != pts[k + 1].y) diagonals++;
    }
    std::ostringstream o;
    o << "boxes=" << p_boxes.size() << " links=" << p_links.size()
      << " label-overlaps=" << overlaps() << " keybox=" << (p_hasKey ? 1 : 0)
      << " keyshown=" << (p_hasKey && p_key.shown ? 1 : 0) << " vertical=" << p_panel->p_vertical
      << " box-overlaps=" << boxOverlaps << " rank-errors=" << rankErrors << " diagonals=" << diagonals
      << " play=" << playReport()
      << " canvas-height=" << GetSize().y << " icons=";
    for (size_t i = 0; i < p_boxes.size(); i++)
      o << (i ? "," : "") << p_boxes[i].step->getName() << ":"
        << stateIcon(WorkflowSteps::stateOf(p_boxes[i].step));
    return o.str();
  }

  /// "name: line" per box, for the test hook.
  string resultLines()
  {
    string out;
    for (const WfBox &b : p_boxes)
      out += (out.empty() ? "" : "|") + b.step->getName() + ": " +
             string(resultText(b.step).utf8_str());
    return out;
  }

  /// The play button, bottom right of a box.
  static wxRect playRect(const WfBox &b)
  {
    return wxRect(b.rect.GetRight() - 28, b.rect.GetBottom() - 28, 20, 20);
  }

  /// "" when the box's step can be launched now, otherwise why not.
  string playBlocker(const WfBox &b) const
  {
    std::map<Resource*, string> blocked = WorkflowSteps::stepBlockers(p_panel->p_session);
    auto it = blocked.find(b.step);
    return it == blocked.end() ? string() : it->second;
  }

  string playReport() const
  {
    std::map<Resource*, string> blocked = WorkflowSteps::stepBlockers(p_panel->p_session);
    string out;
    for (const WfBox &b : p_boxes) {
      auto it = blocked.find(b.step);
      out += (out.empty() ? "" : "|") + b.step->getName() + ":" +
             (it == blocked.end()
                  ? "1:" + b.step->getProp(VDoc::getEcceNamespace() +
                                           WorkflowSteps::kNotReadyProp)
                  : "0:" + it->second);
    }
    return out;
  }

  /// The steps in box order (Shift+click ranges).
  vector<EcceURL> stepOrder() const
  {
    vector<EcceURL> out;
    for (const WfBox &b : p_boxes) out.push_back(b.step->getURL());
    return out;
  }

  /// "X Y": the screen point of a plain click on that step's box (test hook).
  string boxPoint(const EcceURL &url)
  {
    const WfBox *b = boxOf(url);
    if (!b) return "";
    wxPoint at = ClientToScreen(CalcScrolledPosition(
        wxPoint(b->rect.x + b->rect.width / 4, b->rect.y + b->rect.height / 2)));
    return std::to_string(at.x) + " " + std::to_string(at.y);
  }

  const WfBox *boxOf(const EcceURL &url) const
  {
    for (size_t i = 0; i < p_boxes.size(); i++)
      if (p_boxes[i].step->getURL() == url) return &p_boxes[i];
    return 0;
  }

  /// What a right-click on the box does, without the popup when popup is
  /// false (the test hook): the menu's labels, or "error: ...".
  string rightClick(const WfBox *b, bool popup)
  {
    if (!b) return "error: no such box";
    string error = CalcMgr::guarded([&]() { select(b, true); });
    if (!error.empty()) return "error: " + error;
    return p_panel->contextMenu(popup);
  }

private:
  // A right-click selects synchronously: the menu is built from the
  // selection, and a pending event would leave it on the previous one.
  // The boxes picked are sent whole: the Organizer selects the same rows in
  // the table, which is what Energy Calculator and the other tools read (#951).
  void select(const WfBox *b, bool now = false, bool add = false, bool range = false)
  {
    if (!b) return;
    const EcceURL url = b->step->getURL();
    vector<EcceURL> &picked = p_panel->p_picked;
    if (!now)
      p_panel->pick(url, add, range);
    else if (std::find(picked.begin(), picked.end(), url) == picked.end())
      p_panel->pick(url, false);
    wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, wxID_PANEL_SELECTION);
    evt.SetString(EcceURL::toString(picked));
    evt.SetInt((int)picked.size());
    evt.SetEventObject(p_panel);
    // A Shift+click keeps the anchor; a Ctrl+click that drops a box leaves it.
    if (!range && std::find(picked.begin(), picked.end(), url) != picked.end())
      p_panel->p_selected = url;
    if (now) p_panel->GetEventHandler()->ProcessEvent(evt);
    else p_panel->AddPendingEvent(evt);
    Refresh();
  }

  void OnClick(wxMouseEvent &e)
  {
    SetFocus();
    const wxPoint at = CalcUnscrolledPosition(e.GetPosition());
    const WfBox *b = boxAt(at);
    if (b && playRect(*b).Contains(at)) {
      p_panel->playClicked(b->step->getURL());
      return;
    }
    select(b, false, e.CmdDown(), e.ShiftDown() && !e.CmdDown());
  }

  void OnMotion(wxMouseEvent &e)
  {
    const wxPoint at = CalcUnscrolledPosition(e.GetPosition());
    const WfBox *b = boxAt(at);
    wxString tip;
    if (b && playRect(*b).Contains(at)) {
      const string why = playBlocker(*b);
      // Launchable but not as it stands (no deck or no machine): say why.
      string note = b->step->getProp(VDoc::getEcceNamespace() +
                                     WorkflowSteps::kNotReadyProp);
      const string rt = WorkflowSteps::untouchedRunType(b->step);
      if (note.empty() && !rt.empty())
        note = "its run type is still " + rt + ", as it was made";
      tip = !why.empty() ? wxString::FromUTF8(("Cannot launch: " + why).c_str())
          : note.empty() ? wxString("Launch this step")
                         : wxString::FromUTF8(("Launch this step; " + note).c_str());
    }
    else if (b) {
      const string cluster = WorkflowSteps::clusterNote(b->step);
      if (!cluster.empty()) tip = wxString::FromUTF8(cluster.c_str());
    }
    if (tip != GetToolTipText()) SetToolTip(tip);
    e.Skip();
  }

  void OnDClick(wxMouseEvent &e)
  {
    const WfBox *b = boxAt(CalcUnscrolledPosition(e.GetPosition()));
    if (b) p_panel->p_calcMgr->findNode(b->step->getURL(), true);
  }

  // The menu comes from the context-menu event, not the button: handled
  // here it never reaches CalcMgr::OnContextMenu, which would show the
  // tree's menu a second time.
  void OnRightDown(wxMouseEvent &e)
  {
    SetFocus();
    e.Skip();
  }

  void OnContextMenu(wxContextMenuEvent &e)
  {
    const WfBox *b = 0;
    if (e.GetPosition() == wxDefaultPosition)      // keyboard
      b = boxOf(p_panel->p_selected);
    else
      b = boxAt(CalcUnscrolledPosition(ScreenToClient(e.GetPosition())));
    if (b) rightClick(b, true);
  }

  void OnPaint(wxPaintEvent &)
  {
    wxAutoBufferedPaintDC pdc(this);
    DoPrepareDC(pdc);
    pdc.SetBackground(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
    pdc.Clear();
    wxGCDC dc(pdc);
    const wxColour text = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
    const wxColour dim = wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT);
    wxFont base = GetFont();
    wxFont bold = base; bold.SetWeight(wxFONTWEIGHT_BOLD);

    // Lines first, so a box never has one across it.
    dc.SetPen(wxPen(dim, 2));
    dc.SetBrush(wxBrush(dim));
    for (const WfLink &l : p_links) {
      dc.DrawLine(l.p0, l.p1);
      dc.DrawLine(l.p1, l.p2);
      dc.DrawLine(l.p2, p_panel->p_vertical ? wxPoint(l.p3.x, l.p3.y - 8)
                                          : wxPoint(l.p3.x - 8, l.p3.y));
      wxPoint head[3] = {l.p3, wxPoint(l.p3.x - 9, l.p3.y - 5),
                         wxPoint(l.p3.x - 9, l.p3.y + 5)};
      if (p_panel->p_vertical) {
        head[1] = wxPoint(l.p3.x - 5, l.p3.y - 9);
        head[2] = wxPoint(l.p3.x + 5, l.p3.y - 9);
      }
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.DrawPolygon(3, head);
      dc.SetPen(wxPen(dim, 2));
      dc.SetFont(base);
      dc.SetTextForeground(dim);
      dc.DrawText(l.text, l.label.GetPosition());
    }

    const EcceURL sel = p_panel->p_selected;
    std::map<Resource*, string> blocked = WorkflowSteps::stepBlockers(p_panel->p_session);
    for (const WfBox &b : p_boxes) {
      const WorkflowSteps::Code *code = WorkflowSteps::codeOf(b.step);
      const bool isSel = (b.step->getURL() == sel) ||
          std::find(p_panel->p_picked.begin(), p_panel->p_picked.end(),
                    b.step->getURL()) != p_panel->p_picked.end();
      const wxRect &r = b.rect;
      const bool needs = WorkflowSteps::needsStructure(b.step, b.hasIn);
      dc.SetBrush(wxBrush(needs ? wxColour(0xff, 0xf3, 0xcf)
                                : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
      dc.SetPen(isSel ? wxPen(wxColour(0x1c, 0x7e, 0xd6), 4) : wxPen(dim, 2));
      dc.DrawRoundedRectangle(r, 8);
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(codeColour(code)));
      dc.DrawRoundedRectangle(wxRect(r.x + 1, r.y + 1, 8, r.height - 2), 4);

      dc.SetFont(bold);
      dc.SetTextForeground(codeColour(code));
      const wxString label = code ? code->shortLabel : "?";
      dc.DrawText(label, r.x + 18, r.y + 8);
      const string tag = WorkflowSteps::stepTag(b.step);
      if (!tag.empty()) {
        const wxSize lw = dc.GetTextExtent(label);
        const int tx = r.x + 18 + lw.x + 8;
        dc.SetFont(base);
        dc.SetTextForeground(dim);
        const wxSize ts0 = dc.GetTextExtent("Ag");
        dc.DrawText(wxControl::Ellipsize(wxString::FromUTF8(tag.c_str()), dc,
                        wxELLIPSIZE_END, std::max(20, r.GetRight() - 110 - tx)),
                    tx, r.y + 8 + (lw.y - ts0.y) / 2);
      }

      ResourceDescriptor::RUNSTATE st = WorkflowSteps::stateOf(b.step);
      string word = needs ? "needs structure" : ResourceUtils::stateToString(st);
      dc.SetFont(base);
      dc.SetTextForeground(needs ? wxColour(0x9c, 0x5a, 0x00) : dim);
      wxSize ws = dc.GetTextExtent(word);
      WxStateImageList *icons = WxStateImageList::getImageList();
      wxBitmap icon = icons->GetBitmap(stateIcon(st));
      if (!needs)
        dc.DrawBitmap(icon, r.GetRight() - 10 - icon.GetWidth(),
                      r.y + 16 - icon.GetHeight() / 2, true);
      dc.DrawText(word, r.GetRight() - (needs ? 12 : 16 + icon.GetWidth()) - ws.x,
                  r.y + 16 - ws.y / 2);

      dc.SetTextForeground(text);
      wxString name = wxControl::Ellipsize(wxString::FromUTF8(b.step->getName().c_str()),
                                           dc, wxELLIPSIZE_END, r.width - 58);
      const int lh = dc.GetTextExtent("Ag").y;
      dc.DrawText(name, r.x + 18, r.y + r.height - 8 - 2 * lh);
      const wxString res = resultText(b.step);
      if (!res.empty()) {
        dc.SetTextForeground(dim);
        dc.DrawText(wxControl::Ellipsize(res, dc, wxELLIPSIZE_END, r.width - 58),
                    r.x + 18, r.y + r.height - 8 - lh);
      }
      // Play button: coloured when the step can be launched, grey otherwise.
      const wxRect pr = playRect(b);
      const bool canPlay = blocked.find(b.step) == blocked.end();
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(canPlay ? wxColour(0x2f, 0x9e, 0x44)
                                  : wxColour(0xc8, 0xcc, 0xd0)));
      wxPoint tri[3] = {wxPoint(pr.x + 3, pr.y + 1),
                        wxPoint(pr.x + 3, pr.GetBottom() - 1),
                        wxPoint(pr.GetRight() - 1, pr.y + pr.height / 2)};
      dc.DrawPolygon(3, tri);
    }

    if (p_hasRate) {
      const wxRect &k = p_rateRect;
      const int lh = dc.GetTextExtent("Ag").y + 4;
      dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
      dc.SetPen(wxPen(dim, 2));
      dc.DrawRoundedRectangle(k, 6);
      dc.SetFont(bold);
      dc.SetTextForeground(text);
      dc.DrawText("Rate", k.x + 14, k.y + 10);
      dc.SetFont(base);
      int y = k.y + 10 + lh + 6;
      for (size_t i = 0; i < p_rateLines.size(); i++, y += lh) {
        const bool isRow = !p_rateLines[i].second.empty();
        dc.SetTextForeground(isRow ? text : dim);
        if (!isRow) {
          dc.DrawText(p_rateLines[i].first, k.x + 14, y);
          continue;
        }
        const int vw = dc.GetTextExtent(p_rateLines[i].second).x;
        dc.DrawText(p_rateLines[i].first, k.x + 14, y);
        dc.DrawText(p_rateLines[i].second, k.GetRight() - 14 - vw, y);
      }
      dc.SetTextForeground(dim);
      dc.DrawText("T / K", k.x + 14, k.GetBottom() - 30);
    }

    if (p_hasFrag) {
      const wxRect &k = p_fragRect;
      const int lh = dc.GetTextExtent("Ag").y + 4;
      dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
      dc.SetPen(wxPen(dim, 2));
      dc.DrawRoundedRectangle(k, 6);
      dc.SetFont(bold);
      dc.SetTextForeground(text);
      dc.DrawText("Fragment orbitals", k.x + 14, k.y + 10);
      dc.SetFont(base);
      int y = k.y + 10 + lh + 6;
      for (size_t i = 0; i < p_fragLines.size(); i++, y += lh) {
        const bool isRow = !p_fragLines[i].second.empty();
        dc.SetTextForeground(isRow || i == 0 ? text : dim);
        dc.DrawText(p_fragLines[i].first, k.x + 14, y);
        if (!isRow) continue;
        // Values in a column after the widest label.
        int lw = 0;
        for (const auto &l : p_fragLines)
          if (!l.second.empty()) lw = std::max(lw, dc.GetTextExtent(l.first).x);
        dc.DrawText(wxControl::Ellipsize(p_fragLines[i].second, dc, wxELLIPSIZE_END,
                                         k.width - 42 - lw),
                    k.x + 28 + lw, y);
      }
    }

    if (p_hasKey) {
      const wxRect &k = p_keyRect;
      const int lh = dc.GetTextExtent("Ag").y + 4;
      dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
      dc.SetPen(wxPen(dim, 2));
      dc.DrawRoundedRectangle(k, 6);
      dc.SetFont(bold);
      dc.SetTextForeground(text);
      dc.DrawText("Key data", k.x + 14, k.y + 10);
      dc.SetFont(base);
      int y = k.y + 10 + lh + 6;
      for (size_t i = 0; i < p_keyLines.size(); i++, y += lh) {
        const bool isRow = !p_keyLines[i].second.empty();
        dc.SetTextForeground(isRow || (int)i < (p_key.level.empty() ? 0 : 1) ? text : dim);
        if (!isRow) {
          dc.DrawText(p_keyLines[i].first, k.x + 14, y);
          continue;
        }
        const int vw = dc.GetTextExtent(p_keyLines[i].second).x;
        dc.DrawText(wxControl::Ellipsize(p_keyLines[i].first, dc, wxELLIPSIZE_END,
                                         k.width - 40 - vw),
                    k.x + 14, y);
        dc.DrawText(p_keyLines[i].second, k.GetRight() - 14 - vw, y);
      }
    }
  }

public:
  /// A progress message or state change for a step: drop its cached line.
  void resultsChanged(const EcceURL &url)
  {
    p_results.erase(url.toString());
    for (const WfBox &b : p_boxes)
      if (b.step->getURL() == url) { Refresh(); return; }
  }

private:
  // The result line of a step, kept until its state or its snapshot changes,
  // so a paint reads no files.
  wxString resultText(Resource *step)
  {
    CalcMgr *mgr = p_panel->p_calcMgr;
    const string key = step->getURL().toString();
    const ResourceDescriptor::RUNSTATE st = WorkflowSteps::stateOf(step);
    const string ecce = VDoc::getEcceNamespace();
    string progress;
    if (st == ResourceDescriptor::STATE_RUNNING) {
      double at;
      if (!mgr || !mgr->liveProgress(step->getURL(), progress, at))
        progress = step->getProp(ecce + ":progress");
    }
    const string stamp = progress + "|" + step->getProp(ecce + ":completiondate") +
                         "|" + step->getProp(ecce + ":runStatusReason");
    auto it = p_results.find(key);
    if (it == p_results.end() || it->second.state != st || it->second.stamp != stamp) {
      CachedResult c;
      c.state = st;
      c.stamp = stamp;
      string error = CalcMgr::guarded([&]() {
        c.text = wxString::FromUTF8(WorkflowSteps::resultLine(step, progress).c_str());
      });
      if (!error.empty()) c.text.clear();
      it = p_results.insert(std::make_pair(key, c)).first;
      it->second = c;
    }
    return it->second.text;
  }

  struct CachedResult {
    ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_ILLEGAL;
    string stamp;
    wxString text;
  };
  std::map<string, CachedResult> p_results;

  WorkflowPanel *p_panel;
  vector<WfBox> p_boxes;
  vector<WfLink> p_links;
  KeyDataResult p_key;
  string p_keyGSig;          ///< steps and treatment p_keyG was computed for
  vector<double> p_keyG;
  wxRect p_keyRect;
  wxSize p_drawing;          ///< the drawing's extent, from relayout
  bool p_hasKey = false;
  int p_keyNote = 0;
  vector<std::pair<wxString, wxString> > p_keyLines;
  RateBoxResult p_rate;
  wxRect p_rateRect;
  bool p_hasRate = false;
  string p_rateSig, p_rateAppliedT = "298.15";
  vector<std::pair<wxString, wxString> > p_rateLines;
  wxTextCtrl *p_rateTField = 0;
  wxButton *p_rateDetails = 0;
  FragOrbBoxResult p_frag;
  wxRect p_fragRect;
  bool p_hasFrag = false;
  string p_fragSig;
  vector<std::pair<wxString, wxString> > p_fragLines;
  wxButton *p_fragDetails = 0;
};


namespace {

/// A code of the bar, drawn in its colour.
class CodeButton : public wxControl
{
public:
  CodeButton(wxWindow *parent, const WorkflowSteps::Code &code,
             std::function<void()> onClick)
    : wxControl(parent, wxID_ANY, wxDefaultPosition, wxSize(70, 28),
                wxBORDER_NONE), p_code(code), p_click(onClick)
  {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(70, 28));
    SetToolTip(wxString("New ") + code.shortLabel + " step from the selected box");
    Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
      wxAutoBufferedPaintDC pdc(this);
      pdc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
      pdc.Clear();
      wxGCDC dc(pdc);
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(codeColour(&p_code)));
      dc.DrawRoundedRectangle(wxRect(GetClientSize()).Deflate(1), 6);
      dc.SetTextForeground(*wxWHITE);
      wxSize ts = dc.GetTextExtent(p_code.shortLabel);
      dc.DrawText(p_code.shortLabel, (GetClientSize().x - ts.x) / 2,
                  (GetClientSize().y - ts.y) / 2);
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) { p_click(); });
  }

private:
  WorkflowSteps::Code p_code;
  std::function<void()> p_click;
};

}  // namespace


WorkflowPanel::WorkflowPanel(CalcMgr *calcMgr, WxResourceTreeItemData *node,
                             wxWindow *parent)
  : ewxPanel(parent, wxID_ANY), p_calcMgr(calcMgr),
    p_session(dynamic_cast<Session*>(node->getResource())),
    p_canvas(0), p_help(0), p_status(0), p_launch(0), p_autorun(0), p_apply(0), p_empty(0),
    p_left(0), p_top(0), p_recipe(0), p_vertical(false),
    p_toolbar(0), p_orientationId(wxWindow::NewControlId())
{
  Preferences prefs("Organizer");
  prefs.getBool("Organizer.Workflow.Vertical", p_vertical);
  createControls();
  Bind(wxEVT_MENU, [this](wxCommandEvent &) { recipeFromHere(); }, recipeHereId());
}


void WorkflowPanel::createControls()
{
  wxBoxSizer *top = new wxBoxSizer(wxHORIZONTAL);
  SetSizer(top);
  p_top = top;

  wxBoxSizer *left = new wxBoxSizer(wxVERTICAL);
  p_left = left;
  p_toolbar = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                            wxTB_HORIZONTAL | wxTB_NODIVIDER);
  p_toolbar->AddTool(p_orientationId, "Orientation",
      ewxBitmap(p_vertical ? "vtree16.xpm" : "htree16.xpm"),
      "Change tree orientation");
  p_toolbar->Realize();
  p_toolbar->Bind(wxEVT_TOOL, [this](wxCommandEvent &) {
    setVertical(!p_vertical);
  }, p_orientationId);
  left->Add(p_toolbar, 0, wxEXPAND);
  p_canvas = new WorkflowCanvas(this);
  left->Add(p_canvas, 1, wxEXPAND);

  // An empty workflow offers its two ways to start.
  p_empty = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SUNKEN);
  wxBoxSizer *es = new wxBoxSizer(wxVERTICAL);
  wxStaticText *et = new wxStaticText(p_empty, wxID_ANY, "This workflow is empty.");
  wxFont ef = et->GetFont(); ef.SetWeight(wxFONTWEIGHT_BOLD); ef.SetPointSize(ef.GetPointSize() + 3);
  et->SetFont(ef);
  wxButton *eApply = new wxButton(p_empty, wxID_ANY, "Apply Recipe...");
  wxButton *eStep = new wxButton(p_empty, wxID_ANY, "New Step...");
  eApply->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { openRecipe(); });
  eStep->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    say("Pick a code on the right to add the first step.");
  });
  wxBoxSizer *eb = new wxBoxSizer(wxHORIZONTAL);
  eb->Add(eApply, 0, wxRIGHT, 10);
  eb->Add(eStep, 0);
  es->AddStretchSpacer(1);
  es->Add(et, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 14);
  es->Add(eb, 0, wxALIGN_CENTER_HORIZONTAL);
  es->AddStretchSpacer(1);
  p_empty->SetSizer(es);
  left->Add(p_empty, 1, wxEXPAND);

  // The instructions have a panel of their own, never among the controls.
  wxPanel *notes = new wxPanel(this, wxID_ANY, wxDefaultPosition,
                               wxDefaultSize, wxBORDER_SIMPLE);
  // Text on its own full-width row, the buttons in a row under it.
  wxBoxSizer *noteSizer = new wxBoxSizer(wxVERTICAL);
  wxBoxSizer *btnRow = new wxBoxSizer(wxHORIZONTAL);
  // A read-only text control wraps itself at any width; a wrapped
  // wxStaticText kept its first, too-narrow line breaks under GTK3.
  p_help = new wxTextCtrl(notes, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP |
                          wxBORDER_NONE);
  p_help->SetBackgroundColour(notes->GetBackgroundColour());
  p_help->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
  p_help->SetMinSize(wxSize(1, p_help->GetCharHeight() * 4 + 8));
  p_status = new wxStaticText(notes, wxID_ANY, "");
  p_status->Hide();   // an empty line until there is something to say
  wxBoxSizer *texts = new wxBoxSizer(wxVERTICAL);
  texts->Add(p_help, 0, wxALL | wxEXPAND, 6);
  texts->Add(p_status, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  p_launch = new wxButton(notes, wxID_ANY, "Launch Ready Steps");
  p_launch->SetToolTip("Launch every step that has not been launched and whose "
                       "source step is Complete");
  p_launch->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { launchReadyClicked(); });
  p_apply = new wxButton(notes, wxID_ANY, "Apply Recipe...");
  p_apply->SetToolTip("Add the steps of a recipe, after the selected box if there is one");
  p_apply->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { openRecipe(); });
  wxButton *saveRecipe = new wxButton(notes, wxID_ANY, "Save as Recipe...");
  saveRecipe->SetToolTip("Save this workflow's steps, settings and links as a recipe");
  saveRecipe->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    wxTextEntryDialog dlg(this, "Title of the recipe:", "Save Workflow as Recipe",
                          wxString::FromUTF8(p_session->getName().c_str()));
    if (dlg.ShowModal() != wxID_OK) return;
    const string title = string(dlg.GetValue().ToUTF8());
    string id;
    for (size_t i = 0; i < title.size(); i++)
      id += isalnum((unsigned char)title[i]) ? (char)tolower(title[i]) : '-';
    const string got = saveAsRecipe(id, title);
    say(got.compare(0, 3, "ok ") == 0 ? "Saved as a recipe: " + got.substr(3) : got);
  });
  noteSizer->Add(texts, 0, wxEXPAND);
  btnRow->Add(saveRecipe, 0, wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxLEFT, 8);
  btnRow->Add(p_apply, 0, wxALIGN_CENTER_VERTICAL | wxBOTTOM | wxLEFT, 8);
  btnRow->AddStretchSpacer(1);
  p_autorun = new wxCheckBox(notes, wxID_ANY, "Run the remaining steps automatically");
  p_autorun->SetToolTip("Arms auto-run: once Launch Ready Steps has been pressed, each "
                        "further step is launched when the step it starts from is "
                        "Complete. Ticking launches nothing. Works while the Organizer is open.");
  p_autorun->SetValue(WorkflowSteps::autoRun(p_session));
  // Only stores the setting: launching starts with Launch Ready Steps (#926).
  p_autorun->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
    WorkflowSteps::setAutoRun(p_session, p_autorun->GetValue());
  });
  wxBoxSizer *launchCol = new wxBoxSizer(wxVERTICAL);
  launchCol->Add(p_launch, 0, wxALIGN_RIGHT);
  launchCol->Add(p_autorun, 0, wxALIGN_RIGHT | wxTOP, 4);
  btnRow->Add(launchCol, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT | wxBOTTOM, 8);
  noteSizer->Add(btnRow, 0, wxEXPAND);
  notes->SetSizer(noteSizer);
  notes->Bind(wxEVT_SIZE, [this](wxSizeEvent &e) {
    e.Skip();
    CallAfter([this]() { rewrapHelp(); });
  });
  left->Add(notes, 0, wxEXPAND | wxTOP, 4);
  top->Add(left, 1, wxEXPAND);
  // The divider moving changes only this panel's height, not the notes'.
  Bind(wxEVT_SIZE, [this](wxSizeEvent &e) {
    e.Skip();
    CallAfter([this]() { rewrapHelp(); });
  });

  p_codeBar = new wxBoxSizer(wxVERTICAL);
  rebuildCodeBar();
  top->Add(p_codeBar, 0, wxEXPAND | wxALL, 4);

  p_canvas->SetMinSize(wxSize(1, 120));
  p_canvas->relayout();
  updateTexts();
  smallestHeight();
  Layout();
}


int WorkflowPanel::smallestHeight()
{
  // Asked again at each use: GTK settles the controls' heights only when they
  // are shown, and the code bar changes with the codes ticked in Preferences.
  // The instructions give way to the canvas (rewrapHelp), so they do not count.
  if (!p_recipe) {
    p_help->GetParent()->InvalidateBestSize();
    const int help = p_help->IsShown() ? p_help->GetMinSize().y + 12 : 0;
    SetMinSize(wxSize(1, std::max(p_left->CalcMin().y - help,
                                  p_codeBar->CalcMin().y + 8)));
  }
  return GetMinSize().y;
}


void WorkflowPanel::setVertical(bool vertical)
{
  p_vertical = vertical;
  p_toolbar->SetToolNormalBitmap(p_orientationId,
      ewxBitmap(p_vertical ? "vtree16.xpm" : "htree16.xpm"));
  Preferences prefs("Organizer");
  prefs.setBool("Organizer.Workflow.Vertical", p_vertical);
  prefs.saveFile();
  p_canvas->Scroll(0, 0);
  p_canvas->relayout();
  rewrapHelp();   // the other orientation is drawn at another height
  p_canvas->Refresh();
}


// The code buttons for the codes ticked in Preferences > Codes, then a
// "+N hidden" button when some are not (#1049).  Rebuilt when the choice
// changes, so ticking a code needs no restart.
void WorkflowPanel::rebuildCodeBar()
{
  const vector<WorkflowSteps::Code> &codes = WorkflowSteps::codes();
  const int hidden = CodeChoice::hiddenCount();
  string sig = std::to_string(hidden);
  for (const string &s : CodeChoice::shownCodes()) sig += "," + s;
  if (sig == p_codeSig) return;
  p_codeSig = sig;
  p_codeBar->Clear(true);
  vector<wxWindow*> buttons;
  for (size_t i = 0; i < codes.size(); i++) {
    if (!CodeChoice::typeNameShown(codes[i].typeName)) continue;
    buttons.push_back(new CodeButton(this, codes[i], [this, i]() { codeClicked(i); }));
  }
  if (hidden > 0) {
    wxButton *more = new wxButton(this, wxID_ANY,
        wxString::FromUTF8(CodeChoice::barLabel(hidden).c_str()),
        wxDefaultPosition, wxSize(70, 28));
    more->SetName("more_codes");
    more->SetToolTip(wxString::FromUTF8(CodeChoice::moreTip(hidden).c_str()));
    more->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      wxCommandEvent ev(wxEVT_MENU, CalcMgrGUI::wxID_MORE_CODES);
      wxWindow *frame = wxGetTopLevelParent(this);
      if (frame) frame->GetEventHandler()->ProcessEvent(ev);
    });
    buttons.push_back(more);
  }
  // The bar sets this panel's smallest height: one long column of all codes
  // leaves the table below it too few rows, so it goes on in a next column.
  const size_t perColumn = 8;
  wxBoxSizer *columns = new wxBoxSizer(wxHORIZONTAL), *column = 0;
  for (size_t i = 0; i < buttons.size(); i++) {
    if (i % perColumn == 0) {
      column = new wxBoxSizer(wxVERTICAL);
      columns->Add(column, 0);
    }
    column->Add(buttons[i], 0, wxALL, 2);
  }
  p_codeBar->Add(columns, 0);
  p_codeBar->Add(new wxStaticText(this, wxID_ANY, "new step"), 0,
                 wxALIGN_CENTER_HORIZONTAL | wxTOP, 4);
  Layout();
}


void WorkflowPanel::updateTexts()
{
  if (p_codeBar) rebuildCodeBar();
  if (p_autorun) p_autorun->SetValue(WorkflowSteps::autoRun(p_session));
  if (p_left && !p_recipe) {
    const bool empty = p_session->numMembers() == 0;
    p_left->Show(p_canvas, !empty);
    p_left->Show(p_empty, empty);
  }
  if (p_session->numMembers() == 0)
    p_help->ChangeValue(p_helpRaw = "Pick a code on the right to add the first step.  "
                     "Its structure is set in the Builder.");
  else if (!WorkflowSteps::recipeId(p_session).empty())
    p_help->ChangeValue(p_helpRaw =
      "Build the first molecule in Builder; open its editor, save and launch.\n"
      "After a source is Complete, open the next editor to load its structure.\n"
      "Check its settings, save and launch.\n"
      "Launch Ready Steps launches all steps whose sources are Complete.");
  else
    p_help->ChangeValue(p_helpRaw =
      "Select a box, then a code on the right: the new step starts from that "
      "box's final structure, charge and multiplicity. Several new steps from "
      "one box make branches. To search for a transition state between two or "
      "three boxes, Ctrl-click them, then pick a code that offers this search. "
      "Launch Ready Steps runs every step whose sources are Complete.");
  rewrapHelp();
}


// Lines the text takes when wrapped at that width, as the text control does.
static int wrappedLines(const wxWindow *w, const wxString &text, int width)
{
  int lines = 0;
  const wxArrayString paras = wxSplit(text, '\n', 0);
  for (size_t p = 0; p < paras.size(); p++) {
    const wxArrayString words = wxSplit(paras[p], ' ', 0);
    wxString line;
    lines++;
    for (size_t i = 0; i < words.size(); i++) {
      const wxString next = line.empty() ? words[i] : line + " " + words[i];
      if (!line.empty() && w->GetTextExtent(next).x > width) {
        lines++;
        line = words[i];
      } else {
        line = next;
      }
    }
  }
  return std::max(lines, 1);
}


// The boxes come first (#1572): the canvas keeps what its drawing needs, at
// least its floor, and the instructions get what is left of the column, down
// to two lines; below that they are hidden. They are also never given more
// height than their text takes.
void WorkflowPanel::rewrapHelp()
{
  if (!p_help || !p_help->GetParent()) return;
  wxWindow *notes = p_help->GetParent();
  notes->InvalidateBestSize();   // the status line may have come or gone
  if (p_recipe || !p_left) {
    notes->Layout();
    return;
  }
  const int line = p_help->GetCharHeight();
  // 6 px border on each side, and the text view's own margins.
  const int width = notes->GetClientSize().x - 12 - 8;
  const int full = (width > 20 ? wrappedLines(p_help, p_helpRaw, width) : 4) * line + 8;
  const bool boxes = p_canvas->IsShown();
  const int least = boxes ? p_canvas->GetMinSize().y : p_empty->GetEffectiveMinSize().y;
  const int want = boxes ? std::max(least, p_canvas->drawingHeight()) : least;
  const int help = p_help->IsShown() ? p_help->GetMinSize().y + 12 : 0;
  const int others = p_left->CalcMin().y - help - least;
  int h = std::min(full, GetClientSize().y - others - want - 12);
  const bool show = h >= 2 * line + 8;
  if (show == p_help->IsShown() && (!show || h == p_help->GetMinSize().y)) return;
  if (show) p_help->SetMinSize(wxSize(1, h));
  p_help->Show(show);
  notes->InvalidateBestSize();
  notes->Layout();
  Layout();
}

int WorkflowPanel::helpHeight() const
{
  return p_help && p_help->IsShown() ? p_help->GetSize().y : 0;
}


void WorkflowPanel::say(const string &text)
{
  if (p_status) {
    p_status->SetLabel(wxString::FromUTF8(text.c_str()));
    p_status->Show(!text.empty());
  }
  Layout();
  rewrapHelp();
}


void WorkflowPanel::refresh()
{
  p_canvas->relayout();
  updateTexts();
  Layout();
  p_canvas->Refresh();
}


RecipePanel *WorkflowPanel::openRecipe()
{
  if (p_recipe) return 0;
  Resource *after = 0;
  vector<Resource*> picked = pickedSteps();
  if (picked.size() == 1) after = picked[0];
  p_recipe = new RecipePanel(this, this, p_session, after);
  p_left->Show(false);
  p_top->Insert(0, p_recipe, 1, wxEXPAND);
  Layout();
  return p_recipe;
}


void WorkflowPanel::closeRecipe()
{
  if (!p_recipe) return;
  p_top->Detach(p_recipe);
  p_recipe->Destroy();
  p_recipe = 0;
  p_left->Show(true);
  updateTexts();
  Layout();
}


string WorkflowPanel::recipeCreate(const Recipe &recipe, const RecipeVariant &variant,
                                   const WorkflowSteps::Levels &levels, Resource *after,
                                   bool autorun)
{
  string outcome;
  vector<Resource*> made = p_calcMgr->newRecipeSteps(p_session, recipe, variant, levels,
                                                     after, &outcome);
  if (made.empty()) return outcome.empty() ? "Nothing was created." : outcome;
  if (autorun) WorkflowSteps::setAutoRun(p_session, true);
  closeRecipe();
  refresh();
  return "";
}


string WorkflowPanel::saveAsRecipe(const string &id, const string &title)
{
  Recipe r;
  string why;
  if (!WorkflowSteps::toRecipe(p_session, id, title, r, why)) return "error: " + why;
  const string dir = WorkflowSteps::userRecipeDir();
  std::error_code ec;
  ecce::fs::create_directories(dir, ec);
  if (ec) return "error: cannot make " + dir;
  const string file = dir + "/" + id + ".recipe";
  std::ofstream f(file.c_str());
  f << recipeText(r);
  f.close();
  return f ? "ok " + file : "error: cannot write " + file;
}


string WorkflowPanel::rateText(const string& T)
{
  return p_canvas->rateText(T);
}


RateDetailsDialog *WorkflowPanel::rateWindow(const string& range)
{
  return p_canvas->rateWindow(range);
}


string WorkflowPanel::fragOrbText()
{
  return p_canvas->fragOrbText();
}


FragOrbDetailsDialog *WorkflowPanel::fragOrbDetails()
{
  return p_canvas->fragDetails();
}


string WorkflowPanel::keyDataText()
{
  if (WorkflowSteps::recipeId(p_session).empty()) return "";
  return keyData(WorkflowSteps::keySteps(p_session)).text();
}


void WorkflowPanel::resultsChanged(const EcceURL &url)
{
  p_canvas->resultsChanged(url);
}


string WorkflowPanel::resultLines()
{
  return p_canvas->resultLines();
}


void WorkflowPanel::selectResource(const EcceURL &url)
{
  if (url != p_selected || p_picked.size() > 1) p_picked.assign(1, url);
  p_selected = url;
  p_canvas->Refresh();
}


void WorkflowPanel::setPicked(const vector<EcceURL> &urls)
{
  p_picked = urls;
  if (!urls.empty() && std::find(urls.begin(), urls.end(), p_selected) == urls.end())
    p_selected = urls[0];
  p_canvas->Refresh();
}


string WorkflowPanel::boxPoint(const EcceURL &url)
{
  return p_canvas->boxPoint(url);
}


void WorkflowPanel::loseFocus()
{
  p_canvas->Refresh();
}


void WorkflowPanel::pick(const EcceURL &step, bool add, bool range)
{
  if (range && p_selected != EcceURL()) {
    const vector<EcceURL> order = p_canvas->stepOrder();
    auto a = std::find(order.begin(), order.end(), p_selected);
    auto b = std::find(order.begin(), order.end(), step);
    if (a != order.end() && b != order.end()) {
      if (b < a) std::swap(a, b);
      p_picked.assign(a, b + 1);
      return;
    }
  }
  if (!add) {
    p_picked.assign(1, step);
    return;
  }
  if (p_picked.empty() && p_selected != EcceURL()) p_picked.push_back(p_selected);
  vector<EcceURL>::iterator it = std::find(p_picked.begin(), p_picked.end(), step);
  if (it == p_picked.end()) p_picked.push_back(step);
  else p_picked.erase(it);
}


vector<Resource*> WorkflowPanel::pickedSteps() const
{
  vector<Resource*> out;
  vector<Resource*> members = p_session->getMembers();
  const vector<EcceURL> urls = p_picked.size() > 1
      ? p_picked : vector<EcceURL>(1, p_selected);
  for (size_t k = 0; k < urls.size(); k++)
    for (size_t i = 0; i < members.size(); i++)
      if (members[i]->getURL() == urls[k]) out.push_back(members[i]);
  return out;
}


void WorkflowPanel::codeClicked(size_t code)
{
  const WorkflowSteps::Code &c = WorkflowSteps::codes()[code];
  ResourceDescriptor &rd = ResourceDescriptor::getResourceDescriptor();
  ResourceType *rt = 0;
  vector<ResourceType*> types = rd.getResourceTypes();
  for (size_t i = 0; i < types.size() && !rt; i++)
    if (types[i]->getName() == c.typeName) rt = types[i];
  if (!rt) { say(string("This installation has no ") + c.shortLabel + "."); return; }

  Resource *source = 0;
  if (p_session->numMembers() > 0) {
    vector<Resource*> picked = pickedSteps();
    if (picked.size() > 1) {
      if (!WorkflowSteps::canJoin(c)) {
        say(WorkflowSteps::joinCodesText());
        return;
      }
      say("");
      joinClicked(c, rt, picked);
      return;
    }
    if (!picked.empty()) source = picked[0];
    if (!source) { say("Select the box the new step starts from first."); return; }
  }
  say("");
  p_calcMgr->newWorkflowStep(p_session, rt, source, true, 0);
}


void WorkflowPanel::launchReadyClicked()
{
  say("");
  p_calcMgr->launchReadySteps(p_session, true, 0, "");
}


void WorkflowPanel::clickAutoRun(bool on)
{
  p_autorun->SetValue(on);
  wxCommandEvent evt(wxEVT_CHECKBOX, p_autorun->GetId());
  evt.SetEventObject(p_autorun);
  evt.SetInt(on ? 1 : 0);
  p_autorun->GetEventHandler()->ProcessEvent(evt);
}


void WorkflowPanel::playClicked(const EcceURL &url, bool interactive)
{
  say("");
  const WfBox *b = p_canvas->boxOf(url);
  if (b) p_calcMgr->launchStep(p_session, b->step, interactive, 0);
}


string WorkflowPanel::playReport()
{
  return p_canvas->playReport();
}


void WorkflowPanel::joinClicked(const WorkflowSteps::Code &code,
                                ResourceType *rt,
                                const vector<Resource*> &sources)
{
  p_calcMgr->newWorkflowJoin(p_session, rt, WorkflowSteps::defaultRoles(sources),
                             true, 0, "");
}


int WorkflowPanel::recipeHereId()
{
  static const int id = wxNewId();
  return id;
}


// The recipe's chain is appended after the box that was right-clicked,
// which the right-click has selected.
RecipePanel *WorkflowPanel::recipeFromHere()
{
  closeRecipe();
  return openRecipe();
}


string WorkflowPanel::contextMenu(bool popup)
{
  wxMenu menu;
  string error = CalcMgr::guarded([&]() {
    p_calcMgr->getContextMenu(menu);
    menu.AppendSeparator();
    menu.Append(recipeHereId(), "Apply Recipe from here...");
    if (popup) ewxPopupMenu(this, menu);
  });
  if (!error.empty()) {
    p_calcMgr->setMessage("The menu for this box could not be made: " + error,
                          WxFeedback::ERROR);
    return "error: " + error;
  }
  string labels;
  wxMenuItemList &items = menu.GetMenuItems();
  for (wxMenuItemList::iterator it = items.begin(); it != items.end(); ++it)
    if (!(*it)->IsSeparator())
      labels += (labels.empty() ? "" : "|") +
                (*it)->GetItemLabelText().ToStdString();
  return labels;
}


string WorkflowPanel::rightClick(const EcceURL &step, bool popup)
{
  p_canvas->relayout();
  return p_canvas->rightClick(p_canvas->boxOf(step), popup);
}


string WorkflowPanel::launchButtonReport()
{
  Layout();
  const wxRect r = p_launch->GetScreenRect();
  const wxRect mine = GetScreenRect();
  return string("label=") + p_launch->GetLabel().ToStdString() +
         " shown=" + (p_launch->IsShownOnScreen() ? "1" : "0") +
         " inside=" + (mine.Contains(r) ? "1" : "0") +
         " enabled=" + (p_launch->IsEnabled() ? "1" : "0");
}


string WorkflowPanel::layoutReport()
{
  p_canvas->relayout();
  return p_canvas->report();
}


// ---- which point of a scan ----

/// Last point, the maximum, or a numbered point of a scan or IRC.
class PointChooser : public wxPanel
{
public:
  PointChooser(wxWindow *parent, const string &initial)
    : wxPanel(parent, wxID_ANY)
  {
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    p_choice = new wxChoice(this, wxID_ANY);
    p_choice->Append("Last point");
    p_choice->Append("Maximum (highest energy)");
    p_choice->Append("Point number");
    p_number = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition,
                              wxSize(70, -1), wxSP_ARROW_KEYS, 1, 9999, 1);
    row->Add(p_choice, 0, wxALIGN_CENTER_VERTICAL);
    row->Add(p_number, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
    SetSizerAndFit(row);
    set(initial);
    p_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { sync(); });
  }

  void set(const string &spec)
  {
    if (spec == "max") p_choice->SetSelection(1);
    else if (spec.empty() || spec == "last") p_choice->SetSelection(0);
    else {
      p_choice->SetSelection(2);
      p_number->SetValue(atoi(spec.c_str()));
    }
    sync();
  }

  string spec() const
  {
    switch (p_choice->GetSelection()) {
      case 1: return "max";
      case 2: return std::to_string(p_number->GetValue());
      default: return "last";
    }
  }

private:
  void sync() { p_number->Enable(p_choice->GetSelection() == 2); }
  wxChoice *p_choice;
  wxSpinCtrl *p_number;
};


// ---- the new-step dialog ----

WorkflowStepDialog::WorkflowStepDialog(wxWindow *parent, Session *wf,
                                       const WorkflowSteps::Code &code,
                                       ResourceType *type, Resource *source)
  : wxDialog(parent, wxID_ANY, wxString("New ") + code.shortLabel + " step"),
    p_session(wf), p_type(type), p_source(source)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 8, 12);
  grid->AddGrowableCol(1);
  grid->Add(new wxStaticText(this, wxID_ANY, "Name:"), 0,
            wxALIGN_CENTER_VERTICAL);
  p_name = new wxTextCtrl(this, wxID_ANY,
                          WorkflowSteps::defaultName(wf, code),
                          wxDefaultPosition, wxSize(320, -1));
  grid->Add(p_name, 1, wxEXPAND);

  string from = "no earlier step";
  bool haveResult = false;
  if (source) {
    const WorkflowSteps::Code *sc = WorkflowSteps::codeOf(source);
    from = string(sc ? sc->shortLabel : "") + "  " + source->getName() + "   (" +
           ResourceUtils::stateToString(WorkflowSteps::stateOf(source)) + ")";
    haveResult = WorkflowSteps::hasResultGeometry(source);
  }
  grid->Add(new wxStaticText(this, wxID_ANY, "Starts from:"), 0,
            wxALIGN_CENTER_VERTICAL);
  grid->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8(from.c_str())),
            0, wxALIGN_CENTER_VERTICAL);
  top->Add(grid, 0, wxEXPAND | wxALL, 14);

  p_point = 0;
  p_geometry = 0;
  p_charge = 0;
  p_hessian = 0;
  p_best = 0;
  p_bestN = 0;
  p_method = 0;
  p_patterns = 0;
  p_wholeFrame = 0;
  p_cluster = 0;
  p_centre = 0;
  p_radius = 0;
  p_clusterInfo = 0;
  if (!source) {
    // Nothing to carry over: say so instead of showing dead checkboxes.
    top->Add(new wxStaticText(this, wxID_ANY,
        "This step has no source: it starts from its own structure."),
        0, wxLEFT | wxRIGHT, 14);
  } else {
    wxStaticText *carryLabel = new wxStaticText(this, wxID_ANY, "Carry over:");
    wxFont bold = carryLabel->GetFont(); bold.SetWeight(wxFONTWEIGHT_BOLD);
    carryLabel->SetFont(bold);
    top->Add(carryLabel, 0, wxLEFT | wxRIGHT, 14);

    if (WorkflowSteps::isScan(source)) {
      top->Add(new wxStaticText(this, wxID_ANY, "Structure of the scan:"), 0,
               wxLEFT | wxRIGHT, 14);
      p_point = new PointChooser(this, "last");
      top->Add(p_point, 0, wxLEFT | wxTOP | wxBOTTOM, 28);
    }
    p_geometry = new wxCheckBox(this, wxID_ANY,
                                p_point ? "Geometry of that point" : "Final geometry");
    p_charge = new wxCheckBox(this, wxID_ANY, "Charge and multiplicity");
    p_geometry->SetValue(true);
    p_charge->SetValue(true);
    wxCheckBox *orbitals = new wxCheckBox(this, wxID_ANY,
                             "Orbitals as the starting guess");
    p_hessian = new wxCheckBox(this, wxID_ANY,
                               "Start from the source's Hessian");
    const bool canHessian = WorkflowSteps::canCarryHessian(source, type);
    p_hessian->Enable(canHessian);
    p_hessian->SetValue(canHessian);
    p_hessian->SetToolTip(canHessian
        ? "The optimisation reads the Hessian of the source step as its "
          "initial Hessian."
        : "Needs an ORCA step with a stored Hessian as source and an ORCA "
          "step as the new one.");
    orbitals->Enable(false);
    orbitals->SetToolTip("not yet: needs orbital converters");
    p_method = new wxCheckBox(this, wxID_ANY,
                              "Method (functional, basis set, dispersion, solvent)");
    const bool canMethod = WorkflowSteps::canCarryMethod(source, type);
    p_method->Enable(canMethod);
    p_method->SetValue(canMethod);
    for (wxCheckBox *c : {p_geometry, p_charge, p_method, orbitals, p_hessian})
      top->Add(c, 0, wxLEFT | wxTOP, 28);
    const string level = WorkflowSteps::methodNote(source, type);
    if (!level.empty()) {
      wxStaticText *said = new wxStaticText(this, wxID_ANY,
                                            wxString::FromUTF8(level.c_str()));
      said->Wrap(440);
      top->Add(said, 0, wxLEFT | wxRIGHT | wxTOP, 28);
    }
    const int conformers = ScanPoint::ensembleSize(dynamic_cast<PropertyTask*>(source));
    if (conformers > 0) {
      // A CREST ensemble: one step per conformer, lowest energy first.
      p_best = new wxCheckBox(this, wxID_ANY, "From the best conformers:");
      p_bestN = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                               wxDefaultSize, wxSP_ARROW_KEYS, 1, conformers,
                               std::min(3, conformers));
      p_bestN->Enable(false);
      std::vector<ScanPoint::Pattern> pats;
      std::string patWhy;
      if (ScanPoint::ensemblePatterns(dynamic_cast<PropertyTask*>(source),
                                      pats, patWhy)) {
        p_patterns = new wxCheckBox(this, wxID_ANY,
            wxString::Format("One per coordination pattern (%d patterns, "
                             "lowest energy of each)", (int)pats.size()));
        p_patterns->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
          const bool on = p_patterns->GetValue();
          if (on) p_best->SetValue(false);
          p_best->Enable(!on);
          p_bestN->Enable(!on && p_best->GetValue());
          p_geometry->Enable(!on);
        });
      }
      p_best->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        p_bestN->Enable(p_best->GetValue());
        p_geometry->Enable(!p_best->GetValue());
      });
      wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
      row->Add(p_best, 0, wxALIGN_CENTER_VERTICAL);
      row->Add(p_bestN, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
      row->Add(new wxStaticText(this, wxID_ANY,
               wxString::Format("of %d (lowest relative energy first)",
                                conformers)),
               0, wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
      top->Add(row, 0, wxLEFT | wxTOP, 28);
      if (p_patterns) top->Add(p_patterns, 0, wxLEFT | wxTOP, 28);
    }
    if (WorkflowSteps::offersCluster(source, type)) {
      // A box of solvent is too large for a quantum step: offer the
      // neighbourhood of one atom, in whole molecules.
      top->Add(new wxStaticText(this, wxID_ANY, "Structure:"), 0,
               wxLEFT | wxTOP, 28);
      p_wholeFrame = new wxRadioButton(this, wxID_ANY, "Whole last frame",
                                       wxDefaultPosition, wxDefaultSize,
                                       wxRB_GROUP);
      p_cluster = new wxRadioButton(this, wxID_ANY, "Cluster round atom");
      p_centre = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition,
                                wxSize(90, -1), wxSP_ARROW_KEYS, 1, 1000000, 1);
      p_radius = new wxSpinCtrlDouble(this, wxID_ANY, "4", wxDefaultPosition,
                                      wxSize(90, -1), wxSP_ARROW_KEYS, 0.5,
                                      50.0, 4.0, 0.5);
      p_radius->SetDigits(1);
      p_centre->Enable(false);
      p_radius->Enable(false);
      top->Add(p_wholeFrame, 0, wxLEFT | wxTOP, 42);
      wxBoxSizer *crow = new wxBoxSizer(wxHORIZONTAL);
      crow->Add(p_cluster, 0, wxALIGN_CENTER_VERTICAL);
      crow->Add(p_centre, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
      crow->Add(new wxStaticText(this, wxID_ANY, "within"), 0,
                wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
      crow->Add(p_radius, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, 8);
      crow->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("\xc3\x85")),
                0, wxLEFT | wxALIGN_CENTER_VERTICAL, 4);
      top->Add(crow, 0, wxLEFT | wxTOP, 42);
      // Its own text area: the count and the size warning.
      p_clusterInfo = new wxStaticText(this, wxID_ANY, "");
      p_clusterInfo->Wrap(440);
      top->Add(p_clusterInfo, 0, wxLEFT | wxTOP, 42);
      auto change = [this](wxCommandEvent &) { updateCluster(); };
      p_wholeFrame->Bind(wxEVT_RADIOBUTTON, change);
      p_cluster->Bind(wxEVT_RADIOBUTTON, change);
      p_centre->Bind(wxEVT_SPINCTRL, change);
      p_centre->Bind(wxEVT_TEXT, change);
      p_radius->Bind(wxEVT_SPINCTRLDOUBLE, change);
      p_radius->Bind(wxEVT_TEXT, change);
      updateCluster();
    }
  }

  if (source && !haveResult) {
    wxStaticText *note = new wxStaticText(this, wxID_ANY,
        "The step has no result geometry yet: its input geometry is used.");
    top->Add(note, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  }
  top->Add(new wxStaticText(this, wxID_ANY,
      "Create adds the step to the drawing. Double-click its box to open it\n"
      "in the Calculation Editor, where the run type is set."),
      0, wxLEFT | wxRIGHT | wxTOP, 14);

  p_problem = new wxStaticText(this, wxID_ANY, "");
  p_problem->SetForegroundColour(wxColour(0xc9, 0x2a, 0x2a));
  top->Add(p_problem, 0, wxLEFT | wxRIGHT | wxTOP, 14);

  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  p_create = new wxButton(this, wxID_OK, "Create");
  buttons->AddButton(p_create);
  buttons->AddButton(new wxButton(this, wxID_CANCEL, "Cancel"));
  buttons->Realize();
  p_create->SetDefault();
  top->Add(buttons, 0, wxEXPAND | wxALL, 14);

  SetSizerAndFit(top);
  p_name->Bind(wxEVT_TEXT, &WorkflowStepDialog::OnName, this);
  validate();
}


string WorkflowStepDialog::name() const
{
  return string(p_name->GetValue().ToUTF8());
}


WorkflowSteps::Carry WorkflowStepDialog::carry() const
{
  WorkflowSteps::Carry c;
  if (p_geometry) c.geometry = p_geometry->GetValue();
  if (p_charge) c.chargeMult = p_charge->GetValue();
  if (p_method) c.method = p_method->GetValue();
  c.hessian = p_hessian && p_hessian->IsEnabled() && p_hessian->GetValue();
  if (p_point) c.point = p_point->spec();
  if (p_cluster && p_cluster->GetValue()) {
    c.clusterCentre = p_centre->GetValue();
    c.clusterRadius = p_radius->GetValue();
  }
  if (p_patterns && p_patterns->GetValue()) {
    c.perPattern = true;
    c.geometry = true;
  } else if (p_best && p_best->GetValue()) {
    c.best = p_bestN->GetValue();
    c.geometry = true;
  }
  return c;
}


// The whole frame of a box of solvent is thousands of atoms.
static const int kLargeQuantumStructure = 300;

void WorkflowStepDialog::updateCluster()
{
  if (!p_cluster) return;
  const bool cut = p_cluster->GetValue();
  p_centre->Enable(cut);
  p_radius->Enable(cut);
  string text;
  if (!p_frameRead) {
    p_frame.reset(WorkflowSteps::lastFrame(p_source));
    p_frameRead = true;
  }
  const int whole = p_frame ? (int)p_frame->numAtoms() : -1;
  if (whole < 0) {
    text = "The source has not run yet: the number of atoms follows when it "
           "has.";
  } else if (cut) {
    int atoms = 0, molecules = 0;
    string why;
    if (WorkflowSteps::clusterSize(*p_frame, p_centre->GetValue(),
                                   p_radius->GetValue(), atoms, molecules, why)) {
      text = std::to_string(atoms) + " atoms, " + std::to_string(molecules) +
             (molecules == 1 ? " molecule" : " molecules");
      if (atoms > kLargeQuantumStructure)
        text += ". That is a large structure for a quantum calculation; "
                "a smaller radius makes it faster.";
    } else {
      text = "No cluster: " + why + ".";
    }
  } else {
    text = std::to_string(whole) + " atoms";
    if (whole > kLargeQuantumStructure)
      text += ". That is a large structure for a quantum calculation; a "
              "cluster round one atom is usually what is meant.";
  }
  p_clusterInfo->SetLabel(wxString::FromUTF8(text.c_str()));
  p_clusterInfo->Wrap(440);
  if (GetSizer()) {
    Layout();
    Fit();
  }
}


string WorkflowStepDialog::testCluster(int centre, double radius)
{
  if (!p_cluster) return "no cluster choice";
  p_cluster->SetValue(true);
  p_centre->SetValue(centre);
  p_radius->SetValue(radius);
  updateCluster();
  const WorkflowSteps::Carry c = carry();
  char r[32];
  snprintf(r, sizeof r, "%g", c.clusterRadius);
  return "carry=" + std::to_string(c.clusterCentre) + "," + r + " info=" +
         string(p_clusterInfo->GetLabel().ToUTF8());
}


void WorkflowStepDialog::OnName(wxCommandEvent &)
{
  validate();
}


void WorkflowStepDialog::validate()
{
  string n = name();
  string problem;
  if (!p_type->isValidResourceName(n))
    problem = "A name may contain only letters, digits, '.', '_' and '-'.";
  else {
    vector<Resource*> members = p_session->getMembers();
    for (size_t i = 0; i < members.size(); i++)
      if (members[i]->getName() == n) problem = "A step has this name already.";
  }
  p_problem->SetLabel(wxString::FromUTF8(problem.c_str()));
  p_create->Enable(problem.empty());
  Layout();
}


// ---- several calculations into a workflow (#874) ----

WorkflowImportDialog::WorkflowImportDialog(
    wxWindow *parent, size_t calcs,
    const vector<WorkflowSteps::ProposedLink>& links, ResourceType *type,
    const string& newName, const string& into)
  : wxDialog(parent, wxID_ANY, into.empty() ? "Make Workflow from Selected"
                                            : "Move Selected into Workflow"),
    p_type(type), p_name(0), p_links(0)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  const string what = std::to_string(calcs) + " calculations are moved " +
      (into.empty() ? string("into a new workflow")
                    : "into the workflow " + into) +
      " as steps, with their inputs, results and job records. Nothing is "
      "run again.";
  wxStaticText *intro = new wxStaticText(this, wxID_ANY,
                                         wxString::FromUTF8(what.c_str()));
  intro->Wrap(460);
  top->Add(intro, 0, wxALL, 14);
  if (into.empty()) {
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(this, wxID_ANY, "Name:"), 0,
             wxALIGN_CENTER_VERTICAL);
    p_name = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(newName.c_str()),
                            wxDefaultPosition, wxSize(320, -1));
    row->Add(p_name, 1, wxLEFT | wxEXPAND, 8);
    top->Add(row, 0, wxLEFT | wxRIGHT | wxEXPAND, 14);
  }
  wxStaticText *head = new wxStaticText(this, wxID_ANY, "Links between the steps:");
  wxFont bold = head->GetFont(); bold.SetWeight(wxFONTWEIGHT_BOLD);
  head->SetFont(bold);
  top->Add(head, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  if (links.empty()) {
    wxStaticText *none = new wxStaticText(this, wxID_ANY,
        "None found: no calculation records another as its source, and no "
        "starting structure is another's final structure. Links can be "
        "added later by making new steps from these.");
    none->Wrap(460);
    top->Add(none, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  } else {
    wxArrayString items;
    for (const WorkflowSteps::ProposedLink& l : links) {
      items.Add(wxString::FromUTF8(shortLabel(l).c_str()));
      p_reasons.push_back(wxString::FromUTF8(label(l).c_str()));
    }
    p_links = new wxCheckListBox(this, wxID_ANY, wxDefaultPosition,
                                 wxSize(-1, std::min<int>(links.size(), 10) * 24 + 8),
                                 items);
    for (unsigned i = 0; i < items.size(); i++) p_links->Check(i, true);
    // The full reason is the tooltip of the entry under the pointer.
    p_links->Bind(wxEVT_MOTION, [this](wxMouseEvent &e) {
      const int i = p_links->HitTest(e.GetPosition());
      const wxString tip = i >= 0 && i < (int)p_reasons.size() ? p_reasons[i]
                                                               : wxString();
      if (tip != p_links->GetToolTipText()) p_links->SetToolTip(tip);
      e.Skip();
    });
    top->Add(p_links, 1, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, 14);
    wxStaticText *hint = new wxStaticText(this, wxID_ANY,
        "Untick a link that is wrong. A link draws the arrow and makes a "
        "step not yet run wait for its source; nothing is copied into the "
        "calculations.");
    hint->Wrap(460);
    top->Add(hint, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  }
  p_problem = new wxStaticText(this, wxID_ANY, "");
  p_problem->SetForegroundColour(wxColour(0xc9, 0x2a, 0x2a));
  top->Add(p_problem, 0, wxLEFT | wxRIGHT | wxTOP, 14);

  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  p_ok = new wxButton(this, wxID_OK, "Move");
  buttons->AddButton(p_ok);
  buttons->AddButton(new wxButton(this, wxID_CANCEL, "Cancel"));
  wxButton *help = new wxButton(this, wxID_HELP, "Help");
  help->Bind(wxEVT_BUTTON, [](wxCommandEvent&) {
    WxHelpViewer::show("workflows.html");
  });
  buttons->AddButton(help);
  buttons->Realize();
  p_ok->SetDefault();
  top->Add(buttons, 0, wxEXPAND | wxALL, 14);
  SetSizerAndFit(top);
  if (p_name) p_name->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { validate(); });
  validate();
}


string WorkflowImportDialog::shortLabel(const WorkflowSteps::ProposedLink& l)
{
  string text = l.source->getName() + " → " + l.target->getName() + " (" +
                WorkflowSteps::linkLabel(l.name);
  if (l.why == "orbitals") text += ", orbitals";
  else if (l.why == "Hessian") text += ", Hessian";
  return text + ")";
}


string WorkflowImportDialog::label(const WorkflowSteps::ProposedLink& l)
{
  const string a = l.source->getName(), b = l.target->getName();
  string text = a + " → " + b + " (" + WorkflowSteps::linkLabel(l.name);
  if (l.why == "orbitals" || l.why == "Hessian")
    text += "; " + b + " started from the " + l.why + " of " + a;
  return text + ")";
}


string WorkflowImportDialog::name() const
{
  return p_name ? string(p_name->GetValue().ToUTF8()) : string();
}


vector<bool> WorkflowImportDialog::chosen() const
{
  vector<bool> out;
  if (p_links)
    for (unsigned i = 0; i < p_links->GetCount(); i++)
      out.push_back(p_links->IsChecked(i));
  return out;
}


void WorkflowImportDialog::validate()
{
  string problem;
  if (p_name && p_type && !p_type->isValidResourceName(name()))
    problem = "A name may contain only letters, digits, '.', '_' and '-'.";
  p_problem->SetLabel(wxString::FromUTF8(problem.c_str()));
  p_ok->Enable(problem.empty());
  Layout();
}


// ---- the join dialog ----

WorkflowJoinDialog::WorkflowJoinDialog(wxWindow *parent, Session *wf,
                                       const WorkflowSteps::Code &code,
                                       ResourceType *type,
                                       const vector<Resource*> &sources)
  : wxDialog(parent, wxID_ANY, wxString("New ") + code.shortLabel + " join"),
    p_session(wf), p_type(type), p_code(code), p_steps(sources)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 8, 12);
  grid->AddGrowableCol(1);
  grid->Add(new wxStaticText(this, wxID_ANY, "Name:"), 0, wxALIGN_CENTER_VERTICAL);
  p_name = new wxTextCtrl(this, wxID_ANY, WorkflowSteps::defaultName(wf, code),
                          wxDefaultPosition, wxSize(320, -1));
  grid->Add(p_name, 1, wxEXPAND);
  top->Add(grid, 0, wxEXPAND | wxALL, 14);

  top->Add(new wxStaticText(this, wxID_ANY, "Sources and their roles:"), 0,
           wxLEFT | wxRIGHT, 14);
  vector<WorkflowSteps::JoinSource> roles = WorkflowSteps::defaultRoles(sources);
  wxFlexGridSizer *rows = new wxFlexGridSizer(3, 8, 12);
  for (size_t i = 0; i < sources.size(); i++) {
    const WorkflowSteps::Code *sc = WorkflowSteps::codeOf(sources[i]);
    rows->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8(
                  ((sc ? sc->shortLabel : "") + string("  ") +
                   sources[i]->getName()).c_str())),
              0, wxALIGN_CENTER_VERTICAL);
    wxChoice *role = new wxChoice(this, wxID_ANY);
    role->Append("reactant");
    role->Append("product");
    role->Append("TS guess");
    role->SetSelection(roles[i].role == "reactant" ? 0
                       : roles[i].role == "product" ? 1 : 2);
    role->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
      updateMethod();
      validate();
    });
    rows->Add(role, 0, wxALIGN_CENTER_VERTICAL);
    p_role.push_back(role);
    if (WorkflowSteps::isScan(sources[i])) {
      PointChooser *pc = new PointChooser(this, roles[i].point);
      rows->Add(pc, 0, wxALIGN_CENTER_VERTICAL);
      p_points.push_back(pc);
    } else {
      rows->Add(new wxStaticText(this, wxID_ANY, "final geometry"), 0,
                wxALIGN_CENTER_VERTICAL);
      p_points.push_back(0);
    }
  }
  top->Add(rows, 0, wxALL, 14);

  p_what = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_what, 0, wxLEFT | wxRIGHT, 14);
  p_method = new wxCheckBox(this, wxID_ANY,
      "Take over the method (functional, basis set, dispersion, solvent)");
  top->Add(p_method, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  p_methodNote = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_methodNote, 0, wxLEFT | wxRIGHT | wxTOP, 14);
  p_method->SetValue(true);
  updateMethod();
  top->Add(new wxStaticText(this, wxID_ANY,
      wxString("The structures are given to the ") + code.shortLabel +
      " Calculation Editor's TS Search, which matches the atoms."),
      0, wxLEFT | wxRIGHT | wxTOP, 14);
  p_problem = new wxStaticText(this, wxID_ANY, "");
  p_problem->SetForegroundColour(wxColour(0xc9, 0x2a, 0x2a));
  top->Add(p_problem, 0, wxLEFT | wxRIGHT | wxTOP, 14);

  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  p_create = new wxButton(this, wxID_OK, "Create");
  buttons->AddButton(p_create);
  buttons->AddButton(new wxButton(this, wxID_CANCEL, "Cancel"));
  buttons->Realize();
  p_create->SetDefault();
  top->Add(buttons, 0, wxEXPAND | wxALL, 14);
  SetSizerAndFit(top);
  p_name->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { validate(); });
  validate();
}


// The reactant gives the method, so the note follows the roles.
void WorkflowJoinDialog::updateMethod()
{
  vector<Resource*> order;
  for (int pass = 0; pass < 2; pass++)
    for (size_t i = 0; i < p_steps.size(); i++)
      if ((p_role[i]->GetSelection() == 0) == (pass == 0)) order.push_back(p_steps[i]);
  Resource *from = WorkflowSteps::methodSource(order, p_type);
  p_method->Enable(from != 0);
  if (!from) p_method->SetValue(false);
  const string note = order.empty() ? string()
      : WorkflowSteps::methodNote(from ? from : order[0], p_type);
  p_methodNote->SetLabel(wxString::FromUTF8(note.c_str()));
  p_methodNote->Wrap(460);
}


bool WorkflowJoinDialog::carryMethod() const
{
  return p_method->GetValue();
}


string WorkflowJoinDialog::name() const
{
  return string(p_name->GetValue().ToUTF8());
}


vector<WorkflowSteps::JoinSource> WorkflowJoinDialog::sources() const
{
  vector<WorkflowSteps::JoinSource> out;
  static const char *const names[3] = {"reactant", "product", "tsguess"};
  for (size_t i = 0; i < p_steps.size(); i++) {
    int sel = p_role[i]->GetSelection();
    WorkflowSteps::JoinSource js = {p_steps[i], names[sel < 0 ? 0 : sel],
                                    p_points[i] ? p_points[i]->spec() : ""};
    out.push_back(js);
  }
  return out;
}


void WorkflowJoinDialog::validate()
{
  string n = name();
  string problem;
  if (!p_type->isValidResourceName(n))
    problem = "A name may contain only letters, digits, '.', '_' and '-'.";
  else {
    vector<Resource*> members = p_session->getMembers();
    for (size_t i = 0; i < members.size(); i++)
      if (members[i]->getName() == n) problem = "A step has this name already.";
  }
  vector<WorkflowSteps::JoinSource> js = sources();
  string roles = WorkflowSteps::checkRoles(js);
  if (problem.empty()) problem = roles;
  bool guess = false;
  for (size_t i = 0; i < js.size(); i++) guess = guess || js[i].role == "tsguess";
  const string rt = WorkflowSteps::joinRunType(p_code);
  string what = tsEndsOf(rt) == TS_ENDS_QST ? (guess ? "QST3" : "QST2")
              : rt.find("NEB-TS") != string::npos ? "NEB-TS"
              : rt.find("NEB-CI") != string::npos ? "NEB-CI"
              : rt.find("(NEB)") != string::npos ? "NEB"
                                                  : "TS from two ends";
  p_what->SetLabel(what + (guess ? " with a TS guess" : ""));
  p_problem->SetLabel(wxString::FromUTF8(problem.c_str()));
  p_create->Enable(problem.empty());
  Layout();
}
