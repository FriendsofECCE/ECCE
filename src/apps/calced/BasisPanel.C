/**
 * @file
 *
 * See BasisPanel.H.
 */
#include "wx/wx.h"
#include "wx/listctrl.h"
#include "wx/checklst.h"
#include "wx/spinctrl.h"
#include "wx/collpane.h"
#include "wx/weakref.h"

#include <algorithm>
#include <cstdlib>
#include <cctype>

#include "dsm/BasisRadial.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/EDSIServerCentral.H"
#include "util/StringConverter.H"

#include "wxgui/GBSContractionGridModel.H"
#include "wxgui/WxBasisSetCoefficients.H"
#include "wxgui/WxContractionEditor.H"

#include "BasisPanel.H"
#include "BasisPlotWindow.H"
#include "CalcEd.H"

using std::string;
using std::vector;

namespace {

struct Section { TGaussianBasisSet::GBSType type; const char *label; };
const Section SECTIONS[] = {
  {TGaussianBasisSet::pople, "Pople"},
  {TGaussianBasisSet::other_segmented, "Segmented"},
  {TGaussianBasisSet::correlation_consistent, "Correlation consistent"},
  {TGaussianBasisSet::other_generally_contracted, "Generally contracted"},
  {TGaussianBasisSet::ECPOrbital, "With ECP"},
  {TGaussianBasisSet::DFTOrbital, "DFT orbital"},
  {TGaussianBasisSet::polarization, "Polarization"},
  {TGaussianBasisSet::diffuse, "Diffuse"},
  {TGaussianBasisSet::rydberg, "Rydberg"},
  {TGaussianBasisSet::ecp, "ECP"},
  {TGaussianBasisSet::charge, "Charge fitting"},
  {TGaussianBasisSet::exchange, "Exchange fitting"}};

const char *sectionLabel(TGaussianBasisSet::GBSType t)
{
  for (const Section& s : SECTIONS) if (s.type == t) return s.label;
  return "";
}

string join(const vector<string>& v, const char *sep = ", ")
{
  string out;
  for (const string& s : v) out += (out.empty() ? "" : sep) + s;
  return out;
}

}  // namespace


BasisPanel::BasisPanel(wxWindow *parent, CalcEd *editor)
  : wxPanel(parent, wxID_ANY), p_ed(editor)
{
  EDSIServerCentral central;
  p_lib.reset(new EDSIGaussianBasisSetLibrary(
      central.getDefaultBasisSetLibrary()));

  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  p_filter = new wxTextCtrl(this, wxID_ANY);
  p_filter->SetHint("Filter");
  top->Add(p_filter, 0, wxEXPAND | wxALL, 4);
  p_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(300, 180),
                          wxLC_REPORT | wxLC_SINGLE_SEL);
  p_list->AppendColumn("Basis set", wxLIST_FORMAT_LEFT, 150);
  p_list->AppendColumn("Type", wxLIST_FORMAT_LEFT, 110);
  top->Add(p_list, 1, wxEXPAND | wxLEFT | wxRIGHT, 4);
  p_details = new wxStaticText(this, wxID_ANY, "");
  p_cover = new wxStaticText(this, wxID_ANY, "");
  p_message = new wxStaticText(this, wxID_ANY, "");
  p_message->SetForegroundColour(*wxRED);
  p_fitNote = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_details, 0, wxEXPAND | wxALL, 4);
  top->Add(p_cover, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  top->Add(p_message, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  top->Add(p_fitNote, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_use = new wxButton(this, wxID_ANY, "Use for all atoms");
  p_assign = new wxButton(this, wxID_ANY, "Assign to checked elements");
  p_elements = new wxCheckListBox(this, wxID_ANY, wxDefaultPosition,
                                  wxSize(-1, 70));
  top->Add(new wxStaticText(this, wxID_ANY, "Elements"), 0, wxLEFT | wxTOP, 4);
  top->Add(p_elements, 0, wxEXPAND | wxALL, 4);
  p_atoms = new wxTextCtrl(this, wxID_ANY);
  p_atoms->SetHint("Atoms, e.g. H1,H2 (instead of the checked elements)");
  top->Add(p_atoms, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  row->Add(p_assign, 0, wxRIGHT, 6);
  row->Add(p_use, 0, wxRIGHT, 6);
  top->Add(row, 0, wxALL, 4);
  wxBoxSizer *editRow = new wxBoxSizer(wxHORIZONTAL);
  wxButton *contractions = new wxButton(this, wxID_ANY, "Edit contractions...");
  wxButton *coefficients = new wxButton(this, wxID_ANY,
                                        "Show exponents and coefficients");
  editRow->Add(contractions, 0, wxRIGHT, 6);
  editRow->Add(coefficients, 0, wxRIGHT, 6);
  wxButton *plot = new wxButton(this, wxID_ANY, "Plot functions...");
  plot->SetToolTip("The radial functions of an element, one set or two");
  editRow->Add(plot, 0);
  plot->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { plotFunctions(); });
  top->Add(editRow, 0, wxALL, 4);
  contractions->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { editContractions(); });
  coefficients->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showCoefficients(); });
  // Takes back what the buttons above added; an orbital set is replaced
  // by assigning another.
  wxBoxSizer *rm = new wxBoxSizer(wxHORIZONTAL);
  wxButton *rmEcp = new wxButton(this, wxID_ANY, "Remove ECP");
  wxButton *rmFit = new wxButton(this, wxID_ANY, "Remove fitting sets");
  wxButton *rmAug = new wxButton(this, wxID_ANY, "Remove augmenting sets");
  wxButton *clearAllBtn = new wxButton(this, wxID_ANY, "Clear all");
  for (wxButton *b : {rmEcp, rmFit, rmAug})
    b->SetToolTip("From the checked elements or the named atoms");
  rm->Add(rmEcp, 0, wxRIGHT, 6);
  rm->Add(rmFit, 0, wxRIGHT, 6);
  rm->Add(rmAug, 0, wxRIGHT, 6);
  rm->Add(clearAllBtn, 0);
  top->Add(rm, 0, wxALL, 4);
  rmEcp->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { removeKind(ECP, targets()); });
  rmFit->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { removeKind(FIT, targets()); });
  rmAug->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { removeKind(AUGMENT, targets()); });
  clearAllBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { clearAll(); });
  wxBoxSizer *app = new wxBoxSizer(wxHORIZONTAL);
  p_appendKind = new wxChoice(this, wxID_ANY);
  p_appendKind->Append("Tight");
  p_appendKind->Append("Diffuse");
  p_appendKind->SetSelection(0);
  p_appendShell = new wxSpinCtrl(this, wxID_ANY, "0", wxDefaultPosition,
                                 wxSize(60, -1), wxSP_ARROW_KEYS, 0, 9, 0);
  p_appendCount = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition,
                                 wxSize(60, -1), wxSP_ARROW_KEYS, 0, 5, 1);
  wxButton *appendGo = new wxButton(this, wxID_ANY, "Add functions");
  app->Add(new wxStaticText(this, wxID_ANY, "Functions"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  app->Add(p_appendKind, 0, wxRIGHT, 6);
  app->Add(new wxStaticText(this, wxID_ANY, "shell"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  app->Add(p_appendShell, 0, wxRIGHT, 6);
  app->Add(new wxStaticText(this, wxID_ANY, "number"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  app->Add(p_appendCount, 0, wxRIGHT, 6);
  app->Add(appendGo, 0);
  top->Add(app, 0, wxALL, 4);
  appendGo->SetToolTip("Appended to the first checked element, or the "
                       "element of the first atom named");
  appendGo->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    vector<string> els = targetElements();
    if (els.empty()) { say("Check an element first."); return; }
    appendFunctions(p_appendKind->GetSelection() == 0, els[0],
                    p_appendShell->GetValue(), p_appendCount->GetValue());
  });
  p_offer = new wxStaticText(this, wxID_ANY, "");
  p_offerButton = new wxButton(this, wxID_ANY, "Add ECP");
  top->Add(p_offer, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  top->Add(p_offerButton, 0, wxALL, 4);
  p_offer->Show(false);
  p_offerButton->Show(false);
  p_aboutPane = new wxCollapsiblePane(this, wxID_ANY, "About this set");
  p_about = new wxStaticText(p_aboutPane->GetPane(), wxID_ANY, "");
  wxBoxSizer *aboutSizer = new wxBoxSizer(wxVERTICAL);
  aboutSizer->Add(p_about, 1, wxEXPAND | wxALL, 4);
  p_aboutPane->GetPane()->SetSizer(aboutSizer);
  top->Add(p_aboutPane, 0, wxEXPAND | wxALL, 4);
  p_aboutPane->Bind(wxEVT_COLLAPSIBLEPANE_CHANGED, [this](wxCollapsiblePaneEvent&) {
    showAbout();
    Layout();
  });
  top->Add(new wxStaticText(this, wxID_ANY, "Current assignment"), 0,
           wxLEFT | wxTOP, 4);
  p_current = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_current, 0, wxEXPAND | wxALL, 4);
  SetSizer(top);
  p_use->Enable(false);
  p_assign->Enable(false);

  for (const Section& s : SECTIONS) {
    vector<const char*> *names = p_lib->gbsNameList(s.type);
    if (!names) continue;
    for (const char *n : *names) if (n) p_all.push_back({n, s.type});
    delete names;
  }
  p_filter->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { fill(); });
  // Basis set takes the width the Type column leaves.
  p_list->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    int rest = p_list->GetClientSize().x - p_list->GetColumnWidth(1);
    if (rest > 100) p_list->SetColumnWidth(0, rest);
    e.Skip();
  });
  p_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) {
    p_picked = e.GetIndex();
    chosen();
  });
  p_use->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { useForAll(); });
  p_assign->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { assignChecked(); });
  p_offerButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { acceptEcp(); });
  p_elements->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent&) { chosen(); });
  p_atoms->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { chosen(); });
  fillElements();
  fill();
  refresh();
}


BasisPanel::~BasisPanel() {}


void BasisPanel::fill()
{
  wxString f = p_filter->GetValue().Lower();
  p_shown.clear();
  p_list->DeleteAllItems();
  string why;
  p_fitUsed = p_ed->fittingUsed(why);
  p_fitNote->SetLabel(p_fitUsed ? wxString() : wxString::FromUTF8(
      ("Fitting sets are hidden. " + why).c_str()));
  p_fitNote->Wrap(std::max(200, GetSize().x - 20));
  for (const Entry& e : p_all) {
    if (!p_fitUsed && kindOf(e.type) == FIT) continue;
    if (!f.empty() && wxString::FromUTF8(e.name.c_str()).Lower().Find(f) ==
        wxNOT_FOUND) continue;
    long i = p_list->InsertItem(p_list->GetItemCount(),
                                wxString::FromUTF8(e.name.c_str()));
    p_list->SetItem(i, 1, sectionLabel(e.type));
    p_shown.push_back(e);
  }
  p_picked = -1;
  chosen();
}


void BasisPanel::setFilter(const string& text)
{
  p_filter->ChangeValue(wxString::FromUTF8(text.c_str()));
  fill();
}


bool BasisPanel::pick(const string& name)
{
  for (size_t i = 0; i < p_shown.size(); i++) {
    if (p_shown[i].name != name) continue;
    p_picked = (int)i;
    p_list->SetItemState(i, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    chosen();
    return true;
  }
  return false;
}


void BasisPanel::chosen()
{
  p_covered.clear();
  p_uncovered.clear();
  p_message->SetLabel("");
  showAbout();
  if (p_picked < 0 || p_picked >= (int)p_shown.size()) {
    p_details->SetLabel("");
    p_cover->SetLabel("");
    p_use->Enable(false);
    p_assign->Enable(false);
    Layout();
    return;
  }
  const Entry& e = p_shown[p_picked];
  string nice = p_lib->getNiceName(e.name);
  p_details->SetLabel(wxString::FromUTF8((e.name + (nice.empty() ||
      nice == e.name ? "" : " (" + nice + ")") + ", " +
      sectionLabel(e.type)).c_str()));
  for (const string& el : p_ed->systemElements()) {
    bool has = p_lib->isSupported(e.name, e.type, el);
    // An ECP covers only the elements it has a core for (Def2-ECP from Rb).
    if (has && e.type == TGaussianBasisSet::ecp) {
      vector<TGaussianBasisSet*> sets = p_lib->lookup(
          e.name.c_str(), TGaussianBasisSet::ecp, el.c_str());
      has = false;
      for (TGaussianBasisSet *g : sets) {
        has = has || g->p_contractions.count(el);
        delete g;
      }
    }
    (has ? p_covered : p_uncovered).push_back(el);
  }
  bool isEcp = e.type == TGaussianBasisSet::ecp;
  wxString text = (isEcp ? "Core potential for: " : "Covers: ") +
                  wxString::FromUTF8(join(p_covered).c_str());
  if (isEcp && !p_uncovered.empty()) {
    // Elements without a core in the set need no ECP: not an error.
    text += "\nAll-electron: " + wxString::FromUTF8(join(p_uncovered).c_str());
    p_cover->SetForegroundColour(wxNullColour);
  } else if (!p_uncovered.empty()) {
    text += "\nNot covered: " + wxString::FromUTF8(join(p_uncovered).c_str());
    p_cover->SetForegroundColour(*wxRED);
  } else {
    p_cover->SetForegroundColour(wxNullColour);
  }
  p_cover->SetLabel(text);
  Kind kind = kindOf(e.type);
  p_use->Enable(kind == ORBITAL && p_uncovered.empty() && !p_covered.empty());
  // An orbital set must cover every checked element; an ECP or fitting set
  // goes on the ones it covers.
  size_t on = 0, onCovered = 0;
  for (const string& el : targetElements()) {
    on++;
    if (std::find(p_covered.begin(), p_covered.end(), el) != p_covered.end())
      onCovered++;
  }
  const char *to = p_atoms->GetValue().empty() ? "checked elements"
                                               : "the named atoms";
  p_assign->SetLabel(wxString::FromUTF8(((kind == ORBITAL ? "Assign to "
      : kind == ECP ? "Add ECP to " : kind == FIT ? "Add fitting set to "
                                                   : "Add augmenting set to ")
      + string(to)).c_str()));
  p_assign->Enable(on && (kind == ORBITAL ? onCovered == on : onCovered > 0));
  Layout();
}


string BasisPanel::aboutText() const
{
  if (p_picked < 0 || p_picked >= (int)p_shown.size()) return "";
  const Entry& e = p_shown[p_picked];
  std::unique_ptr<gbs_details> d(p_lib->details(e.name.c_str(), e.type));
  if (!d) return "";
  string out = d->info;
  if (!d->reference.empty())
    out += string(out.empty() ? "" : "\n\n") + "Reference: " + d->reference;
  return out;
}


// The text is fetched only while the pane is open.
void BasisPanel::showAbout()
{
  if (!p_aboutPane->IsExpanded()) return;
  string text = aboutText();
  p_about->SetLabel(wxString::FromUTF8(
      (text.empty() ? "No description in the library." : text).c_str()));
  p_about->Wrap(std::max(200, GetSize().x - 40));
}


bool BasisPanel::removeKind(Kind kind, const vector<string>& targets)
{
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->removeBasisKind(kind == ECP ? 1 : kind == FIT ? 2 : 3,
                                  targets, err);
  if (!self) return ok;   // see useForAll
  say(err);
  return ok;
}


bool BasisPanel::clearAll()
{
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->clearBasis(err);
  if (!self) return ok;
  say(err);
  return ok;
}


BasisPanel::Kind BasisPanel::kindOf(TGaussianBasisSet::GBSType type) const
{
  return type == TGaussianBasisSet::ecp ? ECP
       : (type == TGaussianBasisSet::charge ||
          type == TGaussianBasisSet::exchange) ? FIT
       : (type == TGaussianBasisSet::polarization ||
          type == TGaussianBasisSet::diffuse ||
          type == TGaussianBasisSet::rydberg) ? AUGMENT : ORBITAL;
}


void BasisPanel::fillElements()
{
  p_elementNames = p_ed->systemElements();
  p_elements->Clear();
  for (size_t i = 0; i < p_elementNames.size(); i++) {
    p_elements->Append(wxString::FromUTF8(p_elementNames[i].c_str()));
    p_elements->Check(i, true);
  }
}


vector<string> BasisPanel::checked() const
{
  vector<string> out;
  for (size_t i = 0; i < p_elementNames.size(); i++)
    if (p_elements->IsChecked(i)) out.push_back(p_elementNames[i]);
  return out;
}


vector<string> BasisPanel::targets() const
{
  vector<string> out;
  string text(p_atoms->GetValue().utf8_str());
  for (char& ch : text) if (ch == ' ' || ch == ';') ch = ',';
  size_t at = 0;
  while (at < text.size()) {
    size_t to = text.find(',', at);
    if (to == string::npos) to = text.size();
    if (to > at) out.push_back(text.substr(at, to - at));
    at = to + 1;
  }
  return out.empty() ? checked() : out;
}


// An atom name is its element symbol and a number.
vector<string> BasisPanel::targetElements() const
{
  vector<string> out;
  for (string t : targets()) {
    while (!t.empty() && isdigit((unsigned char)t.back())) t.pop_back();
    out.push_back(t);
  }
  return out;
}


void BasisPanel::setAtoms(const string& names)
{
  p_atoms->ChangeValue(wxString::FromUTF8(names.c_str()));
  chosen();
}


void BasisPanel::say(const string& text)
{
  p_messageText = text;
  p_message->SetLabel(wxString::FromUTF8(text.c_str()));
  p_message->Wrap(std::max(200, GetSize().x - 20));
}


void BasisPanel::offerEcp(const string& basis, const vector<string>& els)
{
  p_ecpOffer = p_ed->matchingEcp(basis, els, p_ecpOfferFor);
  if (p_ecpOffer.empty()) p_ecpOfferFor.clear();
  p_offer->SetLabel(p_ecpOffer.empty() ? wxString() : wxString::FromUTF8(
      ("The library has a matching ECP, " + p_ecpOffer + ", for " +
       join(p_ecpOfferFor) + ". The set was built for it.").c_str()));
  p_offerButton->SetLabel(wxString::FromUTF8(("Add " + p_ecpOffer).c_str()));
  p_offer->Show(!p_ecpOffer.empty());
  p_offerButton->Show(!p_ecpOffer.empty());
  p_offer->Wrap(std::max(200, GetSize().x - 20));
  Layout();
}


bool BasisPanel::assignChecked()
{
  if (p_picked < 0 || p_picked >= (int)p_shown.size()) return false;
  const Entry e = p_shown[p_picked];
  vector<string> els = targets();
  if (els.empty()) {
    say("Check at least one element or name atoms.");
    return false;
  }
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->assignBasis(e.name, e.type, els, err);
  if (!self) return ok;   // see useForAll
  say(err);
  if (ok && kindOf(e.type) != FIT)
    offerEcp(e.type == TGaussianBasisSet::ECPOrbital ? e.name : "", els);
  Layout();
  return ok;
}


bool BasisPanel::assignNamed(const string& name, Kind kind,
                             const vector<string>& elements)
{
  setFilter("");
  size_t at = p_shown.size();
  for (size_t i = 0; i < p_shown.size(); i++)
    if (p_shown[i].name == name && kindOf(p_shown[i].type) == kind) {
      at = i;
      break;
    }
  if (at == p_shown.size()) return false;
  p_picked = (int)at;
  p_list->SetItemState(at, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
  vector<string> atoms;
  for (const string& t : elements)
    if (std::find(p_elementNames.begin(), p_elementNames.end(), t) ==
        p_elementNames.end()) atoms.push_back(t);
  p_atoms->ChangeValue(wxString::FromUTF8(join(atoms, ",").c_str()));
  for (size_t i = 0; i < p_elementNames.size(); i++)
    p_elements->Check(i, elements.empty() || std::find(elements.begin(),
        elements.end(), p_elementNames[i]) != elements.end());
  chosen();
  assignChecked();
  return true;
}


bool BasisPanel::assignMany(Kind kind,
    const vector<std::pair<string, vector<string> > >& many)
{
  vector<CalcEd::BasisStep> steps;
  for (const auto& m : many) {
    bool found = false;
    for (const Entry& e : p_all) {
      if (e.name != m.first || kindOf(e.type) != kind) continue;
      CalcEd::BasisStep st;
      st.name = e.name;
      st.type = e.type;
      st.targets = m.second;
      steps.push_back(st);
      found = true;
      break;
    }
    if (!found) return false;
  }
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->assignBasisSteps(steps, err);
  if (!self) return ok;   // see useForAll
  say(err);
  if (ok && kind == ORBITAL && !steps.empty())
    offerEcp(steps.back().type == TGaussianBasisSet::ECPOrbital
             ? steps.back().name : "", steps.back().targets);
  Layout();
  return ok;
}


bool BasisPanel::appendFunctions(bool tight, const string& element, int shell,
                                 int count)
{
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->appendFunctions(tight, element, shell, count, err);
  if (!self) return ok;   // see useForAll
  say(err);
  return ok;
}


bool BasisPanel::acceptEcp()
{
  if (p_ecpOffer.empty()) return false;
  string err;
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->assignBasis(p_ecpOffer, TGaussianBasisSet::ecp,
                              p_ecpOfferFor, err);
  if (!self) return ok;   // see useForAll
  say(err);
  if (ok) offerEcp("", p_ecpOfferFor);
  return ok;
}


// The editor saves with a progress dialog whose event loop can switch or
// rebuild the set-up area, destroying this panel (#1134): no member is
// touched once it is gone.
bool BasisPanel::useForAll()
{
  if (p_picked < 0 || p_picked >= (int)p_shown.size()) return false;
  string err;
  const Entry e = p_shown[p_picked];
  wxWeakRef<BasisPanel> self(this);
  bool ok = p_ed->useBasisForAll(e.name, e.type, err);
  if (!self) return ok;   // see useForAll
  say(err);
  if (ok) offerEcp(e.type == TGaussianBasisSet::ECPOrbital ? e.name : "",
                   vector<string>());
  Layout();
  return ok;
}


void BasisPanel::editContractions()
{
  TGBSConfig *config = p_ed->basisConfig();
  if (!config || config->isEmpty()) {
    say("Choose an orbital basis set first.");
    return;
  }
  if (!p_cntrcEdit) {
    p_cntrcEdit = new WxContractionEditor(this);
    // Each edit changes the basis in place; save it like an assignment.
    p_cntrcEdit->onChanged = [this]() {
      p_inEdit = true;
      p_ed->basisEdited();
      p_inEdit = false;
    };
  }
  p_cntrcEdit->setConfiguration(config);
  p_cntrcEdit->selectElement(0);
  p_cntrcEdit->Show();
  p_cntrcEdit->Raise();
}


void BasisPanel::showCoefficients()
{
  TGBSConfig *config = p_ed->basisConfig();
  if (!config || config->isEmpty()) {
    say("Choose an orbital basis set first.");
    return;
  }
  if (!p_coeffs) p_coeffs = new WxBasisSetCoefficients(this);
  p_coeffs->showDetails(config, p_ed->basisCodeName());
  p_coeffs->Raise();
}


namespace { const char *const OWN = "This calculation's basis"; }


vector<basisradial::Shell> BasisPanel::radialShells(const string& set, const string& typed) const
{
  string el = typed;
  for (size_t i = 0; i < el.size(); i++)
    el[i] = i ? tolower((unsigned char)el[i]) : toupper((unsigned char)el[i]);
  if (set == OWN) {
    TGBSConfig *config = p_ed->basisConfig();
    return config && !config->isEmpty() ? basisradial::shells(config->getGBSList(el), el)
                                        : vector<basisradial::Shell>();
  }
  vector<basisradial::Shell> found;
  for (const Entry& e : p_all) {
    const Kind kind = kindOf(e.type);
    if (e.name != set || (kind != ORBITAL && kind != AUGMENT) || !p_lib->isSupported(e.name, e.type, el)) continue;
    vector<TGaussianBasisSet*> own = p_lib->lookup(e.name.c_str(), e.type, el.c_str());
    found = basisradial::shells(vector<const TGaussianBasisSet*>(own.begin(), own.end()), el);
    for (TGaussianBasisSet *g : own) delete g;
    break;
  }
  return found;
}


BasisPlotWindow *BasisPanel::plotWindow()
{
  if (!p_plot) {
    vector<string> names(1, OWN);
    for (const Entry& e : p_all)
      if (kindOf(e.type) == ORBITAL || kindOf(e.type) == AUGMENT) names.push_back(e.name);
    p_plot = new BasisPlotWindow(this, names, [this](const string& set, const string& el) {
      return radialShells(set, el);
    });
  }
  p_plot->setElements(p_ed->systemElements());
  return p_plot;
}


void BasisPanel::plotFunctions()
{
  vector<string> els = targetElements();
  if (els.empty()) els = p_ed->systemElements();
  string set = OWN;
  if (p_picked >= 0 && p_picked < (int)p_shown.size()) {
    const Entry& e = p_shown[p_picked];
    if (kindOf(e.type) == ORBITAL || kindOf(e.type) == AUGMENT) set = e.name;
  }
  BasisPlotWindow *w = plotWindow();
  w->show(els.empty() ? "H" : els[0], set, "");
  w->Show();
  w->Raise();
}


string BasisPanel::plotFunctions(const string& element, const string& first, const string& second,
                                 const vector<string>& options)
{
  BasisPlotWindow *w = plotWindow();
  w->show(element, first == "current" ? OWN : first, second == "current" ? OWN : second);
  string shells;
  bool together = false, squared = true;
  for (const string& o : options) {
    if (o == "together") together = true;
    else if (o == "R") squared = false;
    else shells = o;
  }
  if (!w->setShells(shells)) return "no " + shells + " functions on " + element;
  w->setOverlaid(together);
  w->setSquared(squared);
  w->Show();
  return w->text();
}


string BasisPanel::coefficients() const
{
  return WxBasisSetCoefficients::formatted(p_ed->basisConfig(),
                                           p_ed->basisCodeName());
}


bool BasisPanel::setContraction(const string& element, int row,
                                const string& action, string& out)
{
  TGBSConfig *config = p_ed->basisConfig();
  if (!config || config->isEmpty() || !config->findGroup(element)) {
    out = "no basis set for " + element;
    return false;
  }
  if (row >= 0) {
    GBSContractionGridModel model(config, element);
    if (row >= model.size()) {
      out = "no contraction row " + StringConverter::toString(row);
      return false;
    }
    bool unc = model.isItemUncontracted(row), del = model.isItemDeleted(row);
    if (action == "uncontract") {
      if (!model.getItemUncontractAllowed(row)) {
        out = "row " + StringConverter::toString(row) + " has no contraction";
        return false;
      }
      if (del) model.toggleItemDeleted(row);
      if (!unc) model.toggleItemUncontracted(row);
    } else if (action == "delete") {
      if (!del) model.toggleItemDeleted(row);
    } else if (action == "keep") {
      if (del) model.toggleItemDeleted(row);
      if (unc) model.toggleItemUncontracted(row);
    } else {
      out = "unknown action " + action;
      return false;
    }
    p_ed->basisEdited();
  }
  GBSContractionGridModel model(config, element);
  out = "contractions " + element + ":";
  for (int r = 0; r <= TGaussianBasisSet::maxShell; r++) {
    if (model.getTotalFrom(r) <= 0) continue;
    string shell(TGaussianBasisSet::shell_formatter[r]);
    for (char& c : shell) c = (char)tolower((unsigned char)c);
    out += " " + shell + "=" + StringConverter::toString(model.getTotalFrom(r)) +
           "/" + StringConverter::toString(model.getTotalTo(r));
  }
  return true;
}


void BasisPanel::refresh()
{
  // An assignment may have replaced the configuration the windows show.
  if (!p_inEdit) {
    TGBSConfig *config = p_ed->basisConfig();
    bool usable = config && !config->isEmpty();
    if (p_cntrcEdit && p_cntrcEdit->IsShown()) {
      if (usable) {
        p_cntrcEdit->setConfiguration(config);
        p_cntrcEdit->selectElement(0);
      } else {
        p_cntrcEdit->Hide();
      }
    }
    if (p_coeffs && p_coeffs->IsShown()) {
      if (usable) p_coeffs->showDetails(config, p_ed->basisCodeName());
      else p_coeffs->Hide();
    }
  }
  if (p_plot && p_plot->IsShown()) {
    p_plot->setElements(p_ed->systemElements());
    p_plot->reload();
  }
  if (p_elementNames != p_ed->systemElements()) fillElements();
  string why;
  if (p_ed->fittingUsed(why) != p_fitUsed) fill();
  vector<string> lines = p_ed->basisAssignmentLines();
  p_current->SetLabel(wxString::FromUTF8(
      lines.empty() ? "None" : [&]() {
        string out;
        for (const string& l : lines) out += (out.empty() ? "" : "\n") + l;
        return out;
      }().c_str()));
  Layout();
}


string BasisPanel::describe() const
{
  // What is drawn, not what the editor holds: a missed refresh() must show.
  string cur(p_current->GetLabel().utf8_str());
  if (cur == "None") cur.clear();
  for (char& c : cur) c = c == ' ' ? '_' : c == '\n' ? '|' : c;
  string msgText = p_messageText.empty() ? "-" : p_messageText;
  for (char& c : msgText) c = c == ' ' ? '_' : c == '\n' ? '|' : c;
  return "list=" + StringConverter::toString((int)p_shown.size()) +
         " of " + StringConverter::toString((int)p_all.size()) +
         " picked=" + (p_picked >= 0 ? p_shown[p_picked].name : "-") +
         " covered=" + join(p_covered, ",") + " uncovered=" + join(p_uncovered, ",") +
         " use=" + (p_use->IsEnabled() ? "on" : "off") +
         " assign=" + (p_assign->IsEnabled() ? "on" : "off") +
         " checked=" + join(checked(), ",") +
         " atoms=" + (p_atoms->GetValue().empty() ? string("-")
                      : string(p_atoms->GetValue().utf8_str())) +
         " fit=" + (p_fitUsed ? "shown" : "hidden") +
         " ecpoffer=" + (p_ecpOffer.empty() ? "-" : p_ecpOffer + ":" +
                         join(p_ecpOfferFor, ",")) +
         " msg=" + msgText +
         " assigned=" + cur;
}
