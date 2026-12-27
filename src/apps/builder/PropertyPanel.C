
#include "util/LiveCount.H"
#include "util/ErrMsg.H"

#include "dsm/IPropCalculation.H"

#include "PointNote.H"
#include "wxgui/PlotWindow.H"
#include "PropertyPanel.H"
#include "PropertyPanelFactory.H"
#include "Builder.H"
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/stattext.h>


IMPLEMENT_DYNAMIC_CLASS(PropertyPanel, wxScrolledWindow)


set<PropertyPanel*> PropertyPanel::p_allPropertyPanels;
map<string, set<PropertyPanel*> > PropertyPanel::p_propertyPanels;


PropertyPanel::PropertyPanel()
  : wxScrolledWindow(),
    p_description(NULL),
    p_calculation(NULL),
    p_needsInitialization(true),
    p_needsRefresh(false),
    p_paneMinHeight(0)
{
  LiveCount::add("PropertyPanel", 1);
}


PropertyPanel::PropertyPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : wxScrolledWindow(),
    p_description(NULL),
    p_calculation(NULL),
    p_needsInitialization(true),
    p_needsRefresh(false),
    p_paneMinHeight(0)
{
  LiveCount::add("PropertyPanel", 1);
  Create(calculation, parent, id, pos, size, style, name);
}


bool PropertyPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  //  The bar shows only once there is a scroll rate (Layout).
  if (!wxScrolledWindow::Create(parent, id, pos, size,
                                (style & ~wxHSCROLL) | wxVSCROLL, name)) {
    wxFAIL_MSG( wxT("PropertyPanel creation failed") );
    return false;
  }
  setStyles(this, false);

  p_calculation = calculation;
  p_owner = parent;
  p_propertyPanels[calculation->getURL().toString()].insert(this);
  p_allPropertyPanels.insert(this);

  return true;
}


PropertyPanel::~PropertyPanel()
{
  LiveCount::add("PropertyPanel", -1);
  // due to isRelevant needing a PropertyPanel instance, but otherwise
  // Create has not been called, we need to check here for a valid calc
  if (p_calculation) {
    p_propertyPanels[p_calculation->getURL().toString()].erase(this);
    p_allPropertyPanels.erase(this);
  }
}


Builder *PropertyPanel::builder() const
{
  if (Builder *b = dynamic_cast<Builder*>(p_owner)) return b;
  return Builder::containing(this);
}


bool PropertyPanel::Show(bool show)
{
  //  wxAUI Show()s the window of a hidden pane inside its not yet shown
  //  floating frame; building then is wasted work, so wait until it is
  //  on screen (Builder::initShownPanels() catches up after Update()).
  if (show) {
    wxWindow *top = wxGetTopLevelParent(this);
    if (!top || top->IsShown()) {
      ensureInitialized();
    }
  }
  return wxScrolledWindow::Show(show);
}


string PropertyPanel::getName() const
{
  return getDescription() ? getDescription()->name : "";
}


string PropertyPanel::getClass() const
{
  return getDescription() ? getDescription()->className : "";
}


bool PropertyPanel::isConsumer() const
{
  return getDescription() ? getDescription()->consumer : false;
}


bool PropertyPanel::allowPin() const
{
  return getDescription() ? getDescription()->allowPin : true;
}


set<string> PropertyPanel::getPropertyNames() const
{
  return getDescription() ? getDescription()->properties : set<string>();
}


/**
 * Last step in the 3-step creation process.
 * First, a PropertyPanel instance is created with wxCreateDynamicObject.
 * Second, it is modestly fleshed out with wxWidgets using Create().
 * Lastly, any real widgets are created using this function.
 * Should only call this function once.
 * @see p_needsInitialization
 */
void PropertyPanel::initialize()
{
}


void PropertyPanel::setPaneMinHeight(int height)
{
  p_paneMinHeight = height;
  SetMinSize(GetMinSize());
}


void PropertyPanel::SetMinSize(const wxSize& size)
{
  wxScrolledWindow::SetMinSize(wxSize(size.x,
                              p_paneMinHeight > 0 ? p_paneMinHeight : size.y));
}


bool PropertyPanel::Layout()
{
  if (p_inLayout) return false;
  if (!GetSizer()) return wxPanel::Layout();
  p_inLayout = true;
  const std::vector<wxWindow*> plots = PlotRoom::plots(this);
  p_plotRoom = -1;
  if (plots.empty()) p_order.restore();
  if (plots.empty() && !scrollsWithoutPlot()) {
    p_contentHeight = 0;
    int rx = 0, ry = 0;
    GetScrollPixelsPerUnit(&rx, &ry);
    if (ry) SetScrollRate(0, 0);
    GetSizer()->SetDimension(wxPoint(0, 0), GetClientSize());
    p_inLayout = false;
    return true;
  }
  PlotRoom::raiseFloors(plots, this);
  int rx = 0, ry = 0;
  GetScrollPixelsPerUnit(&rx, &ry);
  if (!ry) SetScrollRate(0, 10);
  //  Again when the bar came or went: rows wrap at another width.
  for (int pass = 0; pass < 2; pass++) {
    const wxSize client = GetClientSize();
    if (!plots.empty()) p_plotRoom = p_order.arrange(this, plots[0], client);
    p_contentHeight = GetSizer()->GetMinSize().y;
    SetVirtualSize(GetBestVirtualSize());
    AdjustScrollbars();
    const wxSize now = GetClientSize();
    int x = 0, y = 0;
    CalcScrolledPosition(0, 0, &x, &y);
    GetSizer()->SetDimension(wxPoint(x, y),
                             wxSize(now.x, std::max(now.y, p_contentHeight)));
    if (now.x == client.x) break;
  }
  p_inLayout = false;
  return true;
}


wxSize PropertyPanel::GetBestVirtualSize() const
{
  const wxSize client = GetClientSize();
  return wxSize(client.x, std::max(client.y, p_contentHeight));
}


//  What the content asks for, as for a panel that does not scroll.
wxSize PropertyPanel::DoGetBestSize() const
{
  return wxPanel::DoGetBestSize();
}


bool PropertyPanel::ShouldScrollToChildOnFocus(wxWindow *child)
{
  return !dynamic_cast<PlotWindow*>(child);
}


void PropertyPanel::ensureInitialized()
{
  const bool built = p_needsInitialization || p_needsRefresh;
  if (p_needsInitialization) {
    initialize();
    p_needsInitialization = false;
  }
  if (p_needsRefresh) {
    refresh();
    p_needsRefresh = false;
  }
  if (built) updatePointNote(this);
}


/**
 * Update any widgets that already exist and create others as needed.
 * Less extreme than initialize, since initialize should only be called once.
 */
void PropertyPanel::refresh()
{
}


void PropertyPanel::stateChange(const ResourceDescriptor::RUNSTATE& state)
{
  if (IsShown()) {
    refresh();
    updatePointNote(this);
  } else {
    p_needsRefresh = true;
  }
}


void PropertyPanel::propertyUpdate(const string &propKey)
{
  if (IsShown()) {
    refresh();
    updatePointNote(this);
  } else {
    p_needsRefresh = true;
  }
}


void PropertyPanel::attributeUpdate(const string &attrKey)
{
  if (IsShown()) {
    refresh();
    updatePointNote(this);
  } else {
    p_needsRefresh = true;
  }
}


bool PropertyPanel::isRelevant(IPropCalculation *propCalc) const
{
  return true;
}


PropertyPanelDescription* PropertyPanel::getDescription() const
{
  return p_description;
}


IPropCalculation* PropertyPanel::getCalculation() const
{
  return p_calculation;
}


std::string PropertyPanel::exportCalculation() const
{
  return p_calculation ? p_calculation->getURL().getFilePathTail() : std::string();
}


bool PropertyPanel::needsInitialization() const
{
  return p_needsInitialization;
}


bool PropertyPanel::needsRefresh() const
{
  return p_needsRefresh;
}


/**
 * Retrieve all panels associated with the given url and with the given
 * name (if a panel was instanceable, there might be more than one.)
 * Either the name or both the url and name may be omitted.
 */
set<PropertyPanel*> PropertyPanel::getPanels(const string& url,
                                             const string& name,
                                             const wxWindow *owner)
{
  set<PropertyPanel*> ret;

  if (url.empty()) {
    ret = p_allPropertyPanels;
  } else {
    ret = p_propertyPanels[url];
  }
  if (owner)
    for (auto it = ret.begin(); it != ret.end(); )
      it = (*it)->p_owner == owner ? std::next(it) : ret.erase(it);

  if (!name.empty()) {
    set<PropertyPanel*>::iterator panel;
    for (panel = ret.begin(); panel != ret.end(); /*no inc*/) {
      if ((*panel)->getName() != name) {
        ret.erase(panel++);
      } else {
        ++panel;
      }
    }
  }

  return ret;
}


/**
 * Retrieve all panels associated with the given url and property key.
 * Either the url or both the url and key may be omitted.
 */
set<PropertyPanel*> PropertyPanel::getPanelsForPropertyName(const string& url,
                                                            const string& key,
                                                            const wxWindow *owner)
{
  set<PropertyPanel*> ret;

  if (url.empty()) {
    ret = p_allPropertyPanels;
  } else {
    ret = p_propertyPanels[url];
  }
  if (owner)
    for (auto it = ret.begin(); it != ret.end(); )
      it = (*it)->p_owner == owner ? std::next(it) : ret.erase(it);

  if (!key.empty()) {
    set<PropertyPanel*>::iterator panel;
    for (panel = ret.begin(); panel != ret.end(); /*no inc*/) {
      set<string> keys = (*panel)->getPropertyNames();
      if (keys.find(key) == keys.end()) {
        ret.erase(panel++);
      } else {
        ++panel;
      }
    }
  }

  return ret;
}


/**
 * Destroy all panels associated with the given url and/or name.
 */
void PropertyPanel::removePanels(const string& url, const string& name)
{
  set<PropertyPanel*> panels = getPanels(url,name);
  set<PropertyPanel*>::iterator panelIt;
  for (panelIt = panels.begin(); panelIt != panels.end(); ++panelIt) {
    PropertyPanel *panel = *panelIt;
    string name = panel->getName();
    panel->Destroy();
  }
}


bool PropertyPanel::panelExists(const string& url, const string& name,
                                const wxWindow *owner)
{
  set<PropertyPanel*> panels;

  if (url.empty()) {
    panels = p_allPropertyPanels;
  } else {
    panels = p_propertyPanels[url];
  }

  set<PropertyPanel*>::iterator panel;
  for (panel = panels.begin(); panel != panels.end(); ++panel) {
    if (owner && (*panel)->p_owner != owner) continue;
    if ((*panel)->getName() == name) {
      return true;
    }
  }

  return false;
}


void PropertyPanel::setDescription(PropertyPanelDescription *description)
{
  p_description = description;
}


bool PropertyPanel::prefersFloating() const
{
  return false;
}


wxSize PropertyPanel::preferredFloatingSize() const
{
  return wxSize(900, 700);
}


void PropertyPanel::addEntryChoice()
{
  if (p_entryChoice || !p_description || p_description->entry.empty() ||
      !GetSizer())
    return;
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(this, wxID_ANY, _("Method:")), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  p_entryChoice = new wxChoice(this, wxID_ANY);
  row->Add(p_entryChoice, 1, wxALIGN_CENTER_VERTICAL);
  GetSizer()->Insert(0, row, 0, wxEXPAND | wxALL, 3);
  p_entryChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) {
    const int i = event.GetSelection();
    if (i >= 0 && i < (int)p_entryNames.size() && p_entryNames[i] != getName())
      if (Builder *b = builder()) b->showEntryMember(p_entryNames[i]);
  });
  //  Until the Builder lists the others (only in the list + detail
  //  layout), the choice names this panel's own method.
  setEntryChoices(std::vector<string>(1, getName()));
}


void PropertyPanel::setEntryChoices(const std::vector<string>& names)
{
  if (!p_entryChoice) return;
  if (names != p_entryNames) {
    p_entryNames = names;
    wxArrayString labels;
    for (const string& n : names) labels.Add(wxString(n));
    p_entryChoice->Set(labels);
  }
  for (size_t i = 0; i < p_entryNames.size(); ++i)
    if (p_entryNames[i] == getName()) p_entryChoice->SetSelection((int)i);
}
