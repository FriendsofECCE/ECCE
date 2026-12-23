#include <algorithm>
#include "SiteBox.H"

#include <cstdio>
#include <memory>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "tdat/SiteOps.H"
#include "tdat/TPerTab.H"
#include "viz/PBCSitesCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

using std::string;
using std::vector;

namespace {

enum { REPLACE, REMOVE, GROUP, SELECT, VOIDS, FILL };
const char* const KEYS[] = {"replace", "remove", "add", "select", "voids", "fill"};

string text(wxTextCtrl *t)
{ return string(t->GetValue().Trim().Trim(false).ToUTF8()); }

// Empty is `none`; false when the field holds something else than a length.
bool length(wxTextCtrl *t, double none, double& v)
{
  wxString s = t->GetValue().Trim().Trim(false);
  v = none;
  s.Replace(",", ".");
  return s.empty() || (s.ToCDouble(&v) && v >= 0 && v < 1e6);
}

string fixed(double v, int digits)
{
  char b[40];
  snprintf(b, sizeof b, "%.*f", digits, v);
  return b;
}

string plural(int n, const char* one)
{ return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

}  // namespace

SiteBox::SiteBox(wxWindow *parent, std::function<SGContainer*()> scene,
                 std::function<bool(Command*)> execute, std::function<void()> resized)
  : wxPanel(parent, wxID_ANY), p_scene(scene), p_execute(execute), p_resized(resized)
{
  auto *top = new wxBoxSizer(wxVERTICAL);
  p_toggle = new wxButton(this, wxID_ANY, "");
  p_toggle->SetToolTip("Replace, remove or select atoms by site label and distance; find and fill voids");
  top->Add(p_toggle, 0, wxALL, 2);
  p_body = new wxPanel(this, wxID_ANY);
  auto *grid = new wxFlexGridSizer(0, 2, 3, 4);
  grid->AddGrowableCol(1);
  auto label = [&](const char* s) {
    grid->Add(new wxStaticText(p_body, wxID_ANY, wxString::FromUTF8(s)), 0,
              wxALIGN_CENTER_VERTICAL);
  };
  auto field = [&](const char* value, const char* tip) {
    auto *t = new wxTextCtrl(p_body, wxID_ANY, value, wxDefaultPosition, wxSize(70, -1),
                             wxTE_PROCESS_ENTER);
    t->SetToolTip(wxString::FromUTF8(tip));
    t->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { apply(); });
    return t;
  };
  label("Action:");
  const wxString names[] = {"Replace by an element", "Remove", "Add a group", "Select",
                            "Find voids", "Fill voids"};
  p_action = new wxChoice(p_body, wxID_ANY, wxDefaultPosition, wxDefaultSize, 6, names);
  p_action->SetSelection(0);
  grid->Add(p_action, 0, wxEXPAND);
  label("Sites:");
  p_sites = field("", "Site labels of the CIF (Al1), elements (Al), several with a space between, or any");
  grid->Add(p_sites, 0, wxEXPAND);
  label("New:");
  p_new = field("", "The new element, or the group to add: H, F, OH, OH2, NH3, CH3");
  grid->Add(p_new, 0, wxEXPAND);
  label("How many:");
  p_count = field("1", "A number, a percentage of the sites that fit (25%), or all");
  grid->Add(p_count, 0, wxEXPAND);
  label("Distance to:");
  p_near = field("", "Only sites at some distance from this label or element; empty: no such rule");
  grid->Add(p_near, 0, wxEXPAND);
  label("  from, to (Å):");
  auto *range = new wxBoxSizer(wxHORIZONTAL);
  p_min = field("", "The nearest one is at least this far, in Å; empty: any");
  p_max = field("", "The nearest one is at most this far, in Å; empty: any");
  range->Add(p_min, 1, wxRIGHT, 4);
  range->Add(p_max, 1);
  grid->Add(range, 0, wxEXPAND);
  label("Void radius (Å):");
  p_radius = field("1.0", "The smallest void to take: radius of the sphere between the van der Waals surfaces of the atoms");
  grid->Add(p_radius, 0, wxEXPAND);
  p_spread = new wxCheckBox(p_body, wxID_ANY, "Far apart");
  p_spread->SetValue(true);
  p_spread->SetToolTip("On: the chosen sites are as far from each other as possible. Off: chosen at random");
  grid->Add(p_spread, 0, wxALIGN_CENTER_VERTICAL);
  auto *last = new wxBoxSizer(wxHORIZONTAL);
  last->Add(new wxStaticText(p_body, wxID_ANY, "Seed:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
  p_seed = new wxSpinCtrl(p_body, wxID_ANY, "1", wxDefaultPosition, wxSize(62, -1),
                          wxSP_ARROW_KEYS, 0, 1000000, 1);
  p_seed->SetToolTip("The same seed gives the same choice; another seed another, equally good one");
  last->Add(p_seed, 0, wxRIGHT, 4);
  auto *go = new wxButton(p_body, wxID_ANY, "Apply", wxDefaultPosition, wxSize(60, -1));
  last->Add(go, 0);
  grid->Add(last, 0);
  auto *body = new wxBoxSizer(wxVERTICAL);
  body->Add(grid, 0, wxEXPAND | wxALL, 2);
  p_note = new wxTextCtrl(p_body, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 90),
                          wxTE_MULTILINE | wxTE_READONLY);
  body->Add(p_note, 0, wxEXPAND | wxALL, 2);
  p_body->SetSizer(body);
  top->Add(p_body, 0, wxEXPAND);
  SetSizer(top);
  p_toggle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { open(!p_body->IsShown()); });
  p_action->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { enableFields(); });
  go->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { apply(); });
  enableFields();
  p_body->Hide();
  p_toggle->SetLabel(wxString::FromUTF8("Sites ▸"));
}

void SiteBox::open(bool on)
{
  if (on == p_body->IsShown()) return;
  p_body->Show(on);
  p_toggle->SetLabel(wxString::FromUTF8(on ? "Sites ▾" : "Sites ▸"));
  if (p_resized) p_resized();
}

void SiteBox::enableFields()
{
  const int a = p_action->GetSelection();
  const bool sites = a < VOIDS;
  p_sites->Enable(sites);
  p_near->Enable(sites);
  p_min->Enable(sites);
  p_max->Enable(sites);
  p_new->Enable(a == REPLACE || a == GROUP || a == FILL);
  p_count->Enable(a != VOIDS);
  p_radius->Enable(!sites);
  p_spread->Enable(sites);
  p_seed->Enable(sites);
}

void SiteBox::note(const string& s) { p_note->ChangeValue(wxString::FromUTF8(s.c_str())); }

bool SiteBox::refuse(const string& why)
{
  note(why);
  return false;
}

bool SiteBox::apply()
{
  using namespace siteops;
  const int act = p_action->GetSelection();
  SGContainer *sg = p_scene ? p_scene() : 0;
  SGFragment *frag = sg ? sg->getFragment() : 0;
  vector<Atom> atoms;
  double cell[3][3];
  if (!PBCSitesCmd::gather(frag, atoms, cell))
    return refuse("The structure has no atoms or no cell.");
  Rule rule;
  double radius = 0;
  if (!length(p_min, 0, rule.dmin) || !length(p_max, 0, rule.dmax) ||
      !length(p_radius, 0, radius))
    return refuse("A distance or the void radius is not a number.");

  TPerTab tpt;
  const string made = text(p_new);
  string head = made;
  if (act == GROUP) head = groupHead(made);
  if (act == REPLACE || act == GROUP || act == FILL) {
    head = head.empty() ? "" : TPerTab::canonicalSymbol(head);
    if (head.empty() || tpt.atomicNumber(head) < 1)
      return refuse(act == GROUP ? "New: a group such as H, OH, OH2, NH3 or CH3."
                                 : "New: the symbol of an element, for example Ti.");
  }
  wxBusyCursor busy;
  string err, out;
  auto *cmd = new PBCSitesCmd(string("Sites: ") + KEYS[act], sg);
  std::unique_ptr<PBCSitesCmd> owner(cmd);
  // One history line: the words, then the command that repeats the action.
  auto history = [&](const string& words) {
    auto commas = [](string v) { std::replace(v.begin(), v.end(), ' ', ','); return v; };
    string c = string("pbc sites ") + KEYS[act];
    if (act == FILL) c += " new=" + head + " radius=" + text(p_radius) + " n=" + text(p_count);
    else {
      c += " sites=" + commas(text(p_sites));
      if (act == REPLACE || act == GROUP) c += " new=" + made;
      c += " n=" + text(p_count);
      if (!text(p_near).empty()) c += " near=" + commas(text(p_near));
      if (!text(p_min).empty()) c += " min=" + text(p_min);
      if (!text(p_max).empty()) c += " max=" + text(p_max);
      c += string(" spread=") + (p_spread->GetValue() ? "on" : "off") +
           " seed=" + std::to_string(p_seed->GetValue());
    }
    return words + " => " + c;
  };
  auto how = [&]() {
    string h = p_spread->GetValue() ? ", spread" : ", random";
    if (!text(p_near).empty()) h += ", by distance to " + text(p_near);
    return h + ", seed " + std::to_string(p_seed->GetValue());
  };

  if (act == VOIDS || act == FILL) {
    vector<Void> voids;
    double grid = 0;
    if (!findVoids(atoms, cell, radius, voids, &err, &grid)) return refuse(err);
    int n = (int)voids.size();
    if (act == FILL && !countOf(text(p_count), n, n, &err)) return refuse(err);
    out = act == FILL
        ? head + " put into " + plural(n, "void") + " of " + std::to_string(voids.size()) + ".\n"
        : plural(n, "void") + ", largest first.\n";
    if (grid > 0.26)
      out += "Large cell: searched every " + fixed(grid, 2) + " Å, small voids can be missing.\n";
    for (int i = 0; i < n && i < 50; i++) {
      const Void& v = voids[i];
      out += std::to_string(i + 1) + ": radius " + fixed(v.radius, 2) + " Å at " +
             fixed(v.frac[0], 3) + " " + fixed(v.frac[1], 3) + " " + fixed(v.frac[2], 3) +
             ", nearest atom " + fixed(v.nearest, 2) + " Å, touches";
      for (size_t k = 0; k < v.touching.size() && k < 8; k++) {
        const Atom& t = atoms[v.touching[k]];
        out += " " + (t.label.empty() ? t.symbol : t.label) + "(" +
               std::to_string(v.touching[k] + 1) + ")";
      }
      out += v.touching.size() > 8 ? " ...\n" : "\n";
    }
    if (n > 50) out += "The other " + std::to_string(n - 50) + " are not listed.\n";
    if (act == VOIDS) {
      note(out);
      return true;
    }
    const Metric m(cell);
    double least = 1e30;
    for (int i = 0; i < n; i++) {
      Atom a;
      a.symbol = head;
      for (int k = 0; k < 3; k++) a.xyz[k] = voids[i].xyz[k];
      cmd->add.push_back(vector<Atom>(1, a));
      for (int j = 0; j < i; j++)
        least = std::min(least, m.distance(voids[i].xyz, voids[j].xyz));
    }
    if (n > 1) out += "The closest two are " + fixed(least, 2) + " Å apart.\n";
    cmd->history = history("Filled " + plural(n, "void") + " with " + head + ", radius at least " +
                           text(p_radius) + " Å");
  } else {
    rule.what = text(p_sites);
    rule.near = text(p_near);
    if (rule.near.empty() && (rule.dmin > 0 || rule.dmax > 0))
      return refuse("Distance to: name the label or element the distance is measured to.");
    vector<int> fit;
    if (!siteops::select(atoms, cell, rule, fit, &err)) return refuse(err);
    if (act == REPLACE) {
      vector<int> other;
      for (int i : fit) if (atoms[i].symbol != head) other.push_back(i);
      if (other.empty()) return refuse("All these sites are " + head + " already.");
      fit = other;
    }
    int n = 0;
    if (!countOf(text(p_count), (int)fit.size(), n, &err)) return refuse(err);
    if (act == REMOVE && n == (int)atoms.size())
      return refuse("That would remove every atom of the structure.");
    double least = 0;
    const vector<int> chosen = pick(atoms, cell, fit, n, p_spread->GetValue(),
                                    (unsigned)p_seed->GetValue(), &least);
    static const char* const did[] = {" replaced", " removed", " given a group", " selected"};
    out = plural(n, "site") + " of " + std::to_string(fit.size()) + did[act] + ":";
    for (int i = 0; i < n && i < 40; i++) {
      const Atom& t = atoms[chosen[i]];
      out += " " + (t.label.empty() ? t.symbol : t.label) + "(" + std::to_string(chosen[i] + 1) + ")";
    }
    out += n > 40 ? " ...\n" : "\n";
    if (n > 1) out += "The closest two are " + fixed(least, 2) + " Å apart.\n";

    if (act == SELECT) {
      if (!p_execute(new SelectSitesCmd(sg, chosen)))
        return refuse("The sites could not be selected.");
      note(out);
      return true;
    }
    const string of = std::to_string(n) + " of " + std::to_string(fit.size()) + " " + text(p_sites);
    if (act == REPLACE) cmd->history = history("Replaced " + of + " by " + head + how());
    else if (act == REMOVE) cmd->history = history("Removed " + of + how());
    else cmd->history = history("Put " + made + " on " + of + how());
    if (act == REPLACE) {
      cmd->change = chosen;
      cmd->element = head;
    } else if (act == REMOVE) {
      cmd->remove = chosen;
    } else {
      for (int i : chosen) {
        const double bond = head == "H" ? xhLength(atoms[i].symbol)
            : tpt.covalentRadius(tpt.atomicNumber(head)) +
              tpt.covalentRadius(tpt.atomicNumber(atoms[i].symbol));
        vector<Atom> group;
        if (!attach(atoms, cell, i, made, bond, group, &err)) return refuse(err);
        atoms.insert(atoms.end(), group.begin(), group.end());
        cmd->add.push_back(group);
      }
    }
  }
  if (!p_execute(owner.release())) return refuse("The structure was not changed.");
  const vector<string>& past = frag->siteHistory();
  if (!past.empty()) {
    out += "\nSite operations so far:\n";
    for (const string& h : past) out += "  " + h.substr(0, h.find(" => ")) + "\n";
  }
  note(out);
  return true;
}

string SiteBox::scriptCommand(const vector<string>& w)
{
  if (!w.empty() && w[0] == "history") {
    SGContainer *sg = p_scene ? p_scene() : 0;
    SGFragment *frag = sg ? sg->getFragment() : 0;
    if (!frag) return "sites: no structure";
    // The commands, in order, that rebuild the model from the structure the first one found.
    for (const string& h : frag->siteHistory()) {
      const size_t at = h.find(" => ");
      fprintf(stderr, "SITES: %s\n", at == string::npos ? h.c_str() : h.c_str() + at + 4);
    }
    return "";
  }
  int act = -1;
  for (int i = 0; !w.empty() && i < 6; i++) if (w[0] == KEYS[i]) act = i;
  if (act < 0) return "sites: replace, remove, add, select, voids or fill";
  // Each command starts from empty fields, so none keeps an earlier rule.
  p_action->SetSelection(act);
  for (wxTextCtrl *t : {p_sites, p_new, p_near, p_min, p_max}) t->ChangeValue("");
  p_count->ChangeValue("1");
  p_radius->ChangeValue("1.0");
  p_spread->SetValue(true);
  p_seed->SetValue(1);
  for (size_t i = 1; i < w.size(); i++) {
    const size_t eq = w[i].find('=');
    const string k = w[i].substr(0, eq), v = eq == string::npos ? "" : w[i].substr(eq + 1);
    if (k == "sites") p_sites->ChangeValue(v);
    else if (k == "new") p_new->ChangeValue(v);
    else if (k == "n") p_count->ChangeValue(v);
    else if (k == "near") p_near->ChangeValue(v);
    else if (k == "min") p_min->ChangeValue(v);
    else if (k == "max") p_max->ChangeValue(v);
    else if (k == "radius") p_radius->ChangeValue(v);
    else if (k == "spread") p_spread->SetValue(v != "off");
    else if (k == "seed") p_seed->SetValue(atoi(v.c_str()));
    else return "sites: unknown setting " + w[i];
  }
  open(true);
  enableFields();
  const bool ok = apply();
  const string said(p_note->GetValue().ToUTF8());
  if (!ok) return "sites: " + said;
  fprintf(stderr, "SITES: %s\n", said.c_str());
  return "";
}
