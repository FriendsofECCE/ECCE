#include <wx/checkbox.h>
#include "dsm/IPropCalculation.H"
#include "dsm/ICalculation.H"

#include "viz/ShowFragCmd.H"

#include "VizPropertyPanel.H"


IMPLEMENT_DYNAMIC_CLASS(VizPropertyPanel, PropertyPanel)


set<VizPropertyPanel*> VizPropertyPanel::p_allVizPropertyPanels;
map<string, set<VizPropertyPanel*> > VizPropertyPanel::p_vizPropertyPanels;


VizPropertyPanel::VizPropertyPanel()
  : PropertyPanel(),
    WxVizTool(),
    p_hasFocus(false),
    p_isPinned(false),
    p_viewerToggle(0)
{
}


VizPropertyPanel::VizPropertyPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : PropertyPanel(),
    WxVizTool(),
    p_hasFocus(false),
    p_isPinned(false),
    p_viewerToggle(0)
{
  Create(calculation, parent, id, pos, size, style, name);
}


bool VizPropertyPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("VizPropertyPanel creation failed") );
    return false;
  }

  p_allVizPropertyPanels.insert(this);
  p_vizPropertyPanels[calculation->getURL().toString()].insert(this);

  return true;
}


VizPropertyPanel::~VizPropertyPanel()
{
  // due to the isRelevant check in PropertyPanel, we may not really have
  // a calculation at this point...
  if (getCalculation()) {
    p_vizPropertyPanels[getCalculation()->getURL()].erase(this);
    p_allVizPropertyPanels.erase(this);
  }
}


bool VizPropertyPanel::Show(bool show)
{
  bool ret = PropertyPanel::Show(show);
  if (show) addViewerToggle();
  return ret;
}


/**
 * A "Show in viewer" box under the panel: ticked while the panel's overlay
 * (vector, charge colours, surface, animation) is in the viewer.  Unticking
 * it is the way to get the plain molecule back without opening another
 * panel; ticking it gives the panel the viewer again.
 */
void VizPropertyPanel::addViewerToggle()
{
  if (p_viewerToggle || !drawsInViewer() || !GetSizer()) return;
  p_viewerToggle = new wxCheckBox(this, wxID_ANY, viewerToggleLabel());
  p_viewerToggle->SetToolTip(viewerToggleTip());
  adoptViewerToggle(p_viewerToggle);
  GetSizer()->Add(p_viewerToggle, 0, wxLEFT|wxRIGHT|wxBOTTOM, 5);
  Layout();
}


/// The box that follows and sets whether this panel has the viewer; a
/// panel with a "Show" box of its own hands it over instead of getting
/// a second one under it.
void VizPropertyPanel::adoptViewerToggle(wxCheckBox *box)
{
  p_viewerToggle = box;
  box->SetValue(p_hasFocus);
  box->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& event) {
    p_hiddenByUser = !event.IsChecked();
    if (event.IsChecked() != p_hasFocus) setFocus(event.IsChecked());
  });
}


bool VizPropertyPanel::hasFocus() const
{
  return p_hasFocus;
}


bool VizPropertyPanel::isPinned() const
{
  return p_isPinned;
}


set<VizPropertyPanel*> VizPropertyPanel::getPanels(const string& url,
                                                   const string& name,
                                                   const wxWindow *owner)
{
  set<VizPropertyPanel*> ret;

  if (url.empty()) {
    ret = p_allVizPropertyPanels;
  } else {
    ret = p_vizPropertyPanels[url];
    if (!name.empty()) {
      set<VizPropertyPanel*>::iterator it;
      for (it = ret.begin(); it != ret.end(); /*no inc*/) {
        if ((*it)->getName() != name) {
          ret.erase(it++);
        } else {
          ++it;
        }
      }
    }
  }

  if (owner)
    for (auto it = ret.begin(); it != ret.end(); )
      it = (*it)->getOwner() == owner ? std::next(it) : ret.erase(it);
  return ret;
}


void VizPropertyPanel::setFocus(const bool& value)
{
  doFocus(value);
}


void VizPropertyPanel::setPinned(const bool& value)
{
  doPin(value);
}


void VizPropertyPanel::receiveFocus()
{
}


void VizPropertyPanel::loseFocus()
{
}


void VizPropertyPanel::doFocus(const bool& value)
{
  if (value) {
    p_hiddenByUser = false;
    //  Taking focus needs the widgets; losing it (also Builder::quit()
    //  unfocusing every panel) must not build a panel nobody opened.
    ensureInitialized();
    // since this panel is "taking focus", make all other panels lose theirs
    // only if they currently have focus (saves from spurious loseFocus calls)
    set<VizPropertyPanel*> panels =
            getPanels(getCalculation()->getURL().toString(), "", getOwner());
    set<VizPropertyPanel*>::iterator panelIt;
    for (panelIt = panels.begin(); panelIt != panels.end(); ++panelIt) {
      if ((*panelIt)->hasFocus())
        (*panelIt)->setFocus(false);
    }
    receiveFocus();
    // A receiveFocus() may end with a plain field change (a switch), which
    // only the sensor queue would draw; paint now.
    getFW().getViewer().refreshRenderArea();
  } else {
    p_isPinned = false;
    // Builder::quit() unfocuses every panel of every context, and a
    // panel's loseFocus() loads its own calc's geometry step into the
    // shared scene graph -- the wrong molecule for any context not shown.
    if (p_hasFocus) {
      loseFocus();
      getFW().getViewer().refreshRenderArea();
    } else {
      closedWithoutFocus();
    }
  }
  p_hasFocus = value;
  if (p_viewerToggle) p_viewerToggle->SetValue(value);
}


void VizPropertyPanel::doPin(const bool& value)
{
  ensureInitialized();

  if (value) {
    p_hiddenByUser = false;
    // since this panel is "adding focus", make non-pinned panels lose theirs
    // only if they currently have focus (saves from spurious loseFocus calls)
    set<VizPropertyPanel*> panels =
            getPanels(getCalculation()->getURL().toString(), "", getOwner());
    set<VizPropertyPanel*>::iterator panelIt;
    for (panelIt = panels.begin(); panelIt != panels.end(); ++panelIt) {
      if (!(*panelIt)->isPinned() && (*panelIt)->hasFocus()) {
        (*panelIt)->setFocus(false);
      }
    }
    p_hasFocus = true;
    receiveFocus();
    getFW().getViewer().refreshRenderArea();
  } else {
    p_hasFocus = false;
    loseFocus();
    getFW().getViewer().refreshRenderArea();
  }
  p_isPinned = value;
  if (p_viewerToggle) p_viewerToggle->SetValue(p_hasFocus);
}

/**
 * The vector display uses the last step for the vector display.
 * @param index -1 means last; -2 means original
 */
void VizPropertyPanel::selectFragStep(int index)
{
   WxVizToolFW& fw = getFW();
   SGContainer& sg = fw.getSceneGraph();
   IPropCalculation *expt = getCalculation();
   ShowFragCmd *cmd = new ShowFragCmd("Show Fragment", &sg, expt);
   cmd->getParameter("index")->setInteger(index);
   fw.execute(cmd);
}


/** 
 * Decide if the data is relevent based on the code, runtype, and properties.
 * This code is an attempt to put all of our hardwired logic in one place.
 * Panel isRelevent functions can call this method.
 *
 * Code and runtypes are compared as substrings.
 * Any pnames match consitutes a match (or)
 */
bool VizPropertyPanel::isRelevent(IPropCalculation *expt, 
                                  const string& code,
                                  const string& runtype,
                                  const set<string>& pnames) const
{
   bool ret = true;

   ICalculation *escalc = dynamic_cast<ICalculation*>(expt);
   if (escalc) {
      const JCode* app = escalc->application();
      //  NOT named `runtype`.  It used to be, which shadowed the
      //  parameter of that name, so the test below read
      //  `runtype.find(runtype) == 0` -- a string always contains itself
      //  at position 0, so that half of the condition was always true
      //  and the runtype filter did nothing at all.  Every caller's
      //  runtype argument was silently ignored.
      const string calcRuntype = escalc->runtype().name();
      if (app->name().find(code) != string::npos &&
          calcRuntype.find(runtype) == 0) {
         // Now check the properties
         set<string> keys = getPropertyNames();
         set<string>::const_iterator pnamesIt;
         set<string>::const_iterator keysIt;
         for (pnamesIt = pnames.begin(); ret && pnamesIt != pnames.end(); pnamesIt++) {
           for (keysIt = keys.begin(); keysIt != keys.end(); keysIt++) {
              if (*keysIt == *pnamesIt) {
                 ret = false;
                 break;
              }
           }
         }
      }
   }

   return ret;
}

