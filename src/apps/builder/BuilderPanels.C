//  How the Builder's side panels are organised: the classic layout, and
//  the three one-column layouts (View > Panel layout).  Every pane stays an
//  ordinary AUI pane in all of them -- a one-column layout is the same
//  panes docked in one place, with the inactive tab's panes hidden -- so
//  the menus, the layout save/restore and the viz-panel focus logic in
//  Builder.C need no second implementation.

#include <memory>
#include <wx/wupdlock.h>
#include "util/UnitDisplay.H"
#include <wx/settings.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <tuple>
#include <utility>

#include <wx/grid.h>
#include <wx/menu.h>
#include <wx/menuitem.h>
#include <wx/timer.h>
#include <wx/radiobox.h>
#include <deque>
#include <functional>
#include <memory>

#include "dsm/ICalculation.H"
#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"
#include "dsm/TaskJob.H"
#include "tdat/TProperty.H"
#include "tdat/TRunType.H"
#include "tdat/TTheory.H"

#include "wxgui/DiffractionDialog.H"
#include <wx/listctrl.h>
#include "PBC.H"
#include "LatticePlaneBox.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/ewxWindowUtils.H"

#include "AbstractPropCalculation.H"
#include "Builder.H"
#include "ContextPanel.H"
#include "DefaultCalculation.H"
#include "PropertyIndexPanel.H"
#include "MoPanel.H"
#include "PropertyPanel.H"
#include "PropertyPanelFactory.H"
#include "VizPropertyPanel.H"


// The structure is captured only when the pane first opens, as for other
// expensive properties. The breakout moves this one view instead of copying it.
class DiffractionPropertyPanel : public PropertyPanel
{
  DECLARE_DYNAMIC_CLASS(DiffractionPropertyPanel)
public:
  DiffractionPropertyPanel() = default;
  ~DiffractionPropertyPanel() override { delete p_dialog; }
  int minimumHeight() const override { return 260; }
  int openingHeight() const override { return 450; }
  wxString script(const vector<string>& args) {
    ensureInitialized();
    if (!p_dialog) return "no diffraction structure";
    if (args.size() > 1 && args[1] == "breakout") {
      p_dialog->breakout(args.size() > 2 && args[2] == "1");
      return "done";
    }
    return p_dialog->view()->script(args);
  }
protected:
  void initialize() override {
    auto *builder = PropertyPanel::builder();
    if (!builder) return;
    auto *s = new wxBoxSizer(wxVERTICAL);
    auto *toggle = new wxButton(this, wxID_ANY, "Pattern (return to pane)");
    toggle->SetToolTip("Close the separate Pattern window and return it to this pane");
    s->Add(toggle, 0, wxALL, 4);
    SetSizer(s);
    p_dialog = builder->openResultsDiffraction();
    if (p_dialog) {
      p_dialog->dockTo(this);
      p_dialog->setPlaneHandler([builder](int h, int k, int l) { builder->showLatticePlane(h, k, l); });
      toggle->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { p_dialog->breakout(false); });
    }
    Layout();
  }
private:
  DiffractionDialog *p_dialog = nullptr;
};
IMPLEMENT_DYNAMIC_CLASS(DiffractionPropertyPanel, PropertyPanel)

void Builder::showLatticePlane(int h, int k, int l)
{
  wxAuiPaneInfo& pane = p_mgr.GetPane(NAME_TOOL_PBC);
  PBC *pbc = pane.IsOk() ? dynamic_cast<PBC*>(pane.window) : nullptr;
  if (!pbc || !pbc->planeBox()) return;
  std::string why;
  // Opened as from the Tools menu: that also brings its tab forward and
  // draws the cell. A bare Show() leaves both undone.
  const int id = p_toolMenu->FindItem(NAME_TOOL_PBC);
  if (!pane.IsShown() && id != wxNOT_FOUND) {
    p_toolMenu->Check(id, true);
    wxCommandEvent ev(wxEVT_MENU, id);
    ev.SetInt(1);
    GetEventHandler()->ProcessEvent(ev);
  }
  if (!pbc->planeBox()->add(h, k, l, false, why)) showMessage(why, false);
}

wxString Builder::diffractionScript(const vector<string>& args)
{
  if (args.size() > 3 && args[1] == "size") {
    SetSize(0, 0, std::atoi(args[2].c_str()), std::atoi(args[3].c_str()));
    return "done";
  }
  wxAuiPaneInfo& pane = p_mgr.GetPane("Diffraction");
  if (pane.IsOk() && !pane.IsShown()) selectDetail("Diffraction");
  auto *panel = dynamic_cast<DiffractionPropertyPanel*>(pane.window);
  return panel ? panel->script(args) : wxString("no Diffraction pane");
}


namespace {

//  Panels are built, re-docked and hidden here as a matter of layout, not
//  because the user picked one -- see Builder::OnChildFocus (#111).
struct PanelGuard
{
  explicit PanelGuard(int& depth) : p_depth(depth) { ++p_depth; }
  ~PanelGuard() { --p_depth; }
  int& p_depth;
};

const char *MODE_NAMES[] = { "classic", "stacked", "accordion", "detail" };

//  What opens first when a layout shows one panel and the user has not
//  chosen: the data people came for, not the summary the header repeats.
//  Not the MOs: that panel draws orbitals and is opened when wanted.
const char *DEFAULT_PANEL_ORDER[] = {
  "Energies", "Vibrational Frequencies", "Calculation Summary"
};


//  True if the saved classic layout `layout` is what an old build wrote
//  as its default and nothing has been changed since: for every tool pane
//  the saved shown/hidden flag is the default's, and the shown ones are
//  docked on the right.  Positions, sizes and toolbars are not compared --
//  they move without anyone having arranged anything.
bool oldLayoutIsDefault(ewxConfig *config, wxAuiManager& mgr,
                        const char *layout, const set<string>& shown)
{
  const string *tools[] = {
    &Builder::NAME_TOOL_CONTEXT, &Builder::NAME_TOOL_BUILD,
    &Builder::NAME_TOOL_COORDINATES, &Builder::NAME_TOOL_SELECTION,
    &Builder::NAME_TOOL_ATOM_TABLE, &Builder::NAME_TOOL_RESIDUE_TABLE,
    &Builder::NAME_TOOL_SYMMETRY, &Builder::NAME_TOOL_DNA_BUILDER,
    &Builder::NAME_TOOL_PEPTIDE_BUILDER, &Builder::NAME_TOOL_PBC,
    &Builder::NAME_TOOL_SLICER, &Builder::NAME_TOOL_LOG
  };
  for (size_t i = 0; i < sizeof(tools) / sizeof(tools[0]); ++i) {
    wxString info;
    wxString key = wxString("/PaneLayout/") + layout + "/" + *tools[i];
    if (!config->Read(key, &info)) {
      continue;
    }
    wxAuiPaneInfo saved;
    mgr.LoadPaneInfo(info, saved);
    const bool want = shown.count(*tools[i]) > 0;
    if (saved.IsShown() != want) {
      return false;
    }
    if (want && (saved.IsFloating() ||
                 saved.dock_direction != wxAUI_DOCK_RIGHT)) {
      return false;
    }
  }
  return true;
}

}   // namespace


string Builder::layoutPrefix() const
{
  return isColumnMode() ? string("/PaneLayoutColumn/") : NAME_LAYOUT_PREFIX;
}


/**
 * Reads the panel layout setting.  A user with no setting gets list +
 * detail, except one whose saved classic layout was arranged by hand,
 * who keeps Classic: a saved layout that is exactly the old default is
 * dropped, anything else is kept as their Classic layout.
 *
 * ECCE_PANEL_MODE=classic|stacked|accordion|detail overrides it for one
 * run without saving it (headless captures and tests); ECCE_PANEL_COLLAPSED=1
 * starts with the side panels collapsed.
 */
void Builder::initPanelMode()
{
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  wxString saved = config->Read("/PanelMode", "");
  int mode = -1;
  for (int i = 0; i < 4; ++i) {
    if (saved == MODE_NAMES[i]) mode = i;
  }
  if (mode < 0) {
    mode = PANELS_DETAIL;
    const bool hasDefault = config->HasGroup("/PaneLayout/Default");
    const bool hasReadOnly = config->HasGroup("/PaneLayout/ReadOnly");
    if (hasDefault || hasReadOnly) {
      const set<string> editing = { NAME_TOOL_CONTEXT, NAME_TOOL_BUILD,
                                    NAME_TOOL_COORDINATES, NAME_TOOL_SYMMETRY,
                                    NAME_TOOL_LOG };
      const set<string> viewing = { NAME_TOOL_CONTEXT, NAME_TOOL_ATOM_TABLE,
                                    NAME_TOOL_SELECTION, NAME_TOOL_LOG };
      const bool unchanged =
        (!hasDefault ||
         oldLayoutIsDefault(config, p_mgr, "Default", editing)) &&
        (!hasReadOnly ||
         oldLayoutIsDefault(config, p_mgr, "ReadOnly", viewing));
      if (unchanged) {
        config->DeleteGroup("/PaneLayout");
      } else {
        mode = PANELS_CLASSIC;
      }
    }
    config->Write("/PanelMode", MODE_NAMES[mode]);
  }
  if (const char *forced = getenv("ECCE_PANEL_MODE")) {
    for (int i = 0; i < 4; ++i) {
      if (string(forced) == MODE_NAMES[i]) mode = i;
    }
  }
  p_panelMode = (PanelMode)mode;

  p_columnHidden = config->ReadBool("/ColumnHidden", false) ||
                   getenv("ECCE_PANEL_COLLAPSED") != 0;
  //  The first tab follows the calculation (refreshColumn), not the tab
  //  last chosen: a finished calculation opens on its Properties.
  config->DeleteEntry("/ColumnTab");
}


void Builder::createViewMenu()
{
  p_viewMenu = new wxMenu;
  p_viewMenu->AppendCheckItem(ID_VIEW_TOGGLE_COLUMN, _("Hide Side Panels\tF9"),
      _("Collapse the side panels to a thin strip for a larger view"))
      ->Check(p_columnHidden);
  p_viewMenu->AppendSeparator();
  p_panelModeMenu = new wxMenu;
  p_panelModeMenu->AppendRadioItem(ID_VIEW_PANELS_CLASSIC,
      _("Classic (panels on both sides)"));
  p_panelModeMenu->AppendRadioItem(ID_VIEW_PANELS_STACKED,
      _("One column, stacked"));
  p_panelModeMenu->AppendRadioItem(ID_VIEW_PANELS_ACCORDION,
      _("One column, accordion"));
  p_panelModeMenu->AppendRadioItem(ID_VIEW_PANELS_DETAIL,
      _("One column, list and detail"));
  p_viewMenu->AppendSubMenu(p_panelModeMenu, _("Panel layout"),
      _("How the side panels are arranged"));
  p_viewMenu->Append(ID_VIEW_RESET_LAYOUT, _("Reset layout"),
      _("Back to the default panel layout and sizes"));
  p_viewMenu->Append(ID_VIEW_LOG_HOME, _("Put Log Back"),
      _("Dock the Log in its place: under the viewer, or with the tools in Classic"));

  wxMenuBar *bar = GetMenuBar();
  int before = bar->FindMenu(_("Options"));
  if (before == wxNOT_FOUND) before = bar->GetMenuCount();
  bar->Insert(before, p_viewMenu, _("View"));

  Bind(wxEVT_MENU, &Builder::OnViewToggleColumn, this, ID_VIEW_TOGGLE_COLUMN);
  Bind(wxEVT_MENU, &Builder::OnViewResetLayout, this, ID_VIEW_RESET_LAYOUT);
  Bind(wxEVT_MENU, &Builder::OnViewLogHome, this, ID_VIEW_LOG_HOME);
  Bind(wxEVT_MENU, &Builder::OnViewPanelMode, this, ID_VIEW_PANELS_CLASSIC,
       ID_VIEW_PANELS_DETAIL);
  syncMenuChecks();
}


void Builder::OnViewToggleColumn(wxCommandEvent&)
{
  setColumnCollapsed(!p_columnHidden);
}


//  Collapses the side panels (the column; in Classic the right-hand
//  tools) to the strip with the arrow, or brings them back.  Saved, so
//  the next session starts the same way.
void Builder::setColumnCollapsed(bool collapsed)
{
  p_columnHidden = collapsed;
  ewxConfig::getConfig("wxbuilder.ini")->Write("/ColumnHidden", collapsed);
  updatePanes();
}


void Builder::OnViewPanelMode(wxCommandEvent& event)
{
  setPanelMode((PanelMode)(event.GetId() - ID_VIEW_PANELS_CLASSIC));
}


void Builder::OnViewResetLayout(wxCommandEvent&)
{
  setPanelMode(PANELS_DETAIL, true);
}


//  A floating Log, or one docked elsewhere, back where a new Builder has
//  it; the other panes and their sizes stay as they are.  A drag back
//  does not work everywhere (Wayland, #53).
void Builder::OnViewLogHome(wxCommandEvent&)
{
  wxAuiPaneInfo &log = p_mgr.GetPane(NAME_TOOL_LOG);
  if (!log.IsOk() || !log.window) return;
  BuilderRedrawHold hold(this);
  unfoldPane(log);
  if (log.IsFloating()) log.Dock();
  log.Show(true);
  placeLog(log, true);
  collapseLog();
  updatePanes();
  syncMenuChecks();
}


//  The Log's place: under the viewer in the one-column layouts, with the
//  tools in Classic.
void Builder::placeLog(wxAuiPaneInfo& pane, bool resetSizes)
{
  if (isColumnMode()) {
    pane.Bottom().Layer(0).Row(p_folded.count(pane.window) ? 1 : 0)
        .Position(0).PinButton(true);
    if (resetSizes && !p_folded.count(pane.window)) {
      const int line = pane.window->GetCharHeight();
      pane.BestSize(wxSize(300, 3 * line + 8))
          .MinSize(wxSize(100, 2 * line + 8));
    }
  } else {
    const map<string, int>::const_iterator idx =
        p_toolIndex.find(NAME_TOOL_LOG);
    pane.Right().Layer(1).Row(0).Position(
        idx == p_toolIndex.end() ? 0 : idx->second).PinButton(true);
    if (resetSizes && !p_folded.count(pane.window)) {
      pane.BestSize(wxDefaultSize).MinSize(wxSize(200, 150));
    }
  }
}


//  Which tab a pane belongs to; none for the viewer, toolbars, the Log,
//  the tab buttons' own pane, and anything floating.
Builder::PaneGroup Builder::paneGroup(const wxAuiPaneInfo& pane) const
{
  if (!pane.window || pane.IsToolbar() || pane.IsFloating()) {
    return GROUP_NONE;
  }
  const string name = pane.name.ToStdString();
  if (name == NAME_COLUMN_TABS || name == NAME_TOOL_LOG) {
    return GROUP_NONE;
  }
  if (name == NAME_PROPERTY_INDEX) return GROUP_PROPERTIES;
  if (dynamic_cast<PropertyPanel*>(pane.window)) {
    //  A panel the user docked outside the right-hand column is a pane of
    //  its own: the list + detail slot, tabs and accordion leave it alone.
    if (isColumnMode() && pane.dock_direction != wxAUI_DOCK_RIGHT) {
      return GROUP_NONE;
    }
    return GROUP_PROPERTIES;
  }
  return p_structureNames.count(name) ? GROUP_STRUCTURE : GROUP_NONE;
}


//  Open as far as the user is concerned, whether or not a tab, the F9 key
//  or the list + detail layout is keeping it off the screen at the moment.
bool Builder::paneWanted(const wxAuiPaneInfo& pane) const
{
  if (p_panelMode == PANELS_DETAIL && paneGroup(pane) == GROUP_PROPERTIES) {
    return pane.window == p_detail;
  }
  return pane.IsShown() || p_tabHidden.count(pane.window) > 0;
}


/**
 * Where each pane docks in the current layout.  Classic puts the tools on
 * the right and the property panels on the left, as before.  The one-column
 * layouts put the tab buttons, then the tools or the properties, in one
 * dock on the right (layer 1, so it runs the full height) and the Log
 * under the viewer.  Visibility is not touched here.
 */
void Builder::applyGeometry(bool resetSizes)
{
  const bool col = isColumnMode();
  const bool detail = p_panelMode == PANELS_DETAIL;
  p_mgr.setHomeSide(NAME_TOOL_LOG, col ? wxAUI_DOCK_BOTTOM : wxAUI_DOCK_RIGHT);
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (!pane.window || pane.IsToolbar() || pane.IsFloating() ||
        pane.dock_direction == wxAUI_DOCK_CENTER) {
      continue;
    }
    const string name = pane.name.ToStdString();
    if (name == NAME_COLUMN_TOGGLE) {
      pane.Right().Layer(0).Row(0).Position(0);
      continue;
    }
    if (name == NAME_COLUMN_TABS || name == NAME_PROPERTY_INDEX) {
      if (col) {
        pane.Right().Layer(1).Row(0).Position(name == NAME_COLUMN_TABS ? 0 : 1);
        //  AUI shares the dock's height by proportion even for a fixed
        //  pane; the tab buttons must not take a share of it.
        if (name == NAME_COLUMN_TABS) pane.dock_proportion = 1;
      }
      continue;
    }
    if (dynamic_cast<PropertyPanel*>(pane.window)) {
      if (col) {
        const int order =
          PropertyPanelFactory::getPropertyPanelFactory().indexOf(name);
        pane.Right().Layer(1).Row(0).Position(2 + (order < 0 ? 500 : order));
      } else {
        pane.Left().Layer(2).Row(0);
      }
      pane.PinButton(true);
      if (resetSizes && !p_folded.count(pane.window)) {
        map<wxWindow*, int>::const_iterator base =
          p_baseProportion.find(pane.window);
        pane.dock_proportion = detail ? detailProportion()
          : (base == p_baseProportion.end() ? 150 : base->second);
      }
      continue;
    }
    if (name == NAME_TOOL_LOG) {
      placeLog(pane, resetSizes);
      continue;
    }
    if (p_structureNames.count(name)) {
      const map<string, int>::const_iterator idx = p_toolIndex.find(name);
      const int at = idx == p_toolIndex.end() ? (int)p_toolIndex.size()
                                              : idx->second;
      pane.PinButton(true);
      if (col) {
        pane.Right().Layer(1).Row(0).Position(at + 1);
      } else if (name == NAME_TOOL_ATOM_TABLE ||
                 name == NAME_TOOL_RESIDUE_TABLE) {
        pane.Left().Layer(0).Row(0).Position(at);
      } else {
        pane.Right().Layer(1).Row(0).Position(at);
      }
    }
  }
}


/**
 * Brings the one-column state in line with what exists: gives each new
 * property pane the layout's starting visibility, settles the list + detail
 * selection or the accordion's open panel, picks the first tab, refreshes
 * the list, and applies it all.  Safe to call repeatedly -- it runs every
 * time the calculation gains a property -- and leaves what the user has
 * arranged alone.  Does not lay out; the caller does.
 */
void Builder::refreshColumn()
{
  if (!isColumnMode()) {
    syncColumn(false);
    return;
  }
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  bool anyProperties = false;
  //  Diffraction is offered for every structure and computed on demand; it
  //  is not a result, so it never makes the Builder open on Properties.
  bool anyResults = false;
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (paneGroup(pane) != GROUP_PROPERTIES ||
        pane.name == NAME_PROPERTY_INDEX) {
      continue;
    }
    anyProperties = true;
    if (pane.name != "Diffraction") anyResults = true;
    if (p_columnSeen.insert(pane.window).second) {
      if (p_panelMode == PANELS_ACCORDION) {
        pane.Show(true);
        foldPane(pane.window, true);
      } else if (p_panelMode == PANELS_DETAIL) {
        pane.dock_proportion = detailProportion();
      }
    }
  }
  if (p_panelMode == PANELS_ACCORDION) {
    accordionNormalize();
  } else if (p_panelMode == PANELS_DETAIL) {
    ensureDetail();
  }
  //  An editable calculation opens on the building tools, so a new user
  //  sees Build; one with results (read-only) opens on Properties.  A tab
  //  somebody chose, or a panel somebody opened, wins either way.
  if (!anyResults) {
    if (!p_columnTabChosen || !anyProperties) p_columnTab = 0;
  } else if (!p_columnTabChosen) {
    p_columnTab = p_calculation && isReadOnly() ? 1 : 0;
  }
  updatePropertyIndex();
  syncColumn(false);
}


/**
 * Makes the visible panes match the layout.  The invariant: a pane of
 * the inactive tab is never shown; if it was open it is remembered in
 * p_tabHidden and comes back with its tab.  With allowSwitch, a pane
 * somebody just showed (a menu item, ECCE_OPEN_PANEL) switches to its
 * own tab instead, and un-hides the column.
 */
void Builder::syncColumn(bool allowSwitch)
{
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  wxAuiPaneInfo &toggle = p_mgr.GetPane(NAME_COLUMN_TOGGLE);
  if (toggle.IsOk()) toggle.Show(true);
  if (!isColumnMode()) {
    //  Classic: the right-hand tools are the "column".  They sit in layer
    //  1 or higher so the arrow's layer 0 is next to the viewer.
    auto rightTool = [&](wxAuiPaneInfo &pane) {
      return pane.window && !pane.IsToolbar() && !pane.IsFloating() &&
             pane.dock_direction == wxAUI_DOCK_RIGHT &&
             pane.name != NAME_COLUMN_TOGGLE;
    };
    for (size_t i = 0; i < panes.GetCount(); ++i) {
      if (rightTool(panes.Item(i)) && panes.Item(i).dock_layer < 1) {
        panes.Item(i).Layer(1);
      }
    }
    if (allowSwitch && p_columnHidden && !p_stayCollapsed) {
      for (size_t i = 0; i < panes.GetCount(); ++i) {
        if (rightTool(panes.Item(i)) && panes.Item(i).IsShown()) {
          p_columnHidden = false;
          ewxConfig::getConfig("wxbuilder.ini")->Write("/ColumnHidden", false);
        }
      }
    }
    for (set<wxWindow*>::iterator it = p_tabHidden.begin();
         it != p_tabHidden.end(); ) {
      wxAuiPaneInfo &pane = p_mgr.GetPane(*it);
      if (pane.IsOk() && p_columnHidden && rightTool(pane)) {
        ++it;
        continue;
      }
      if (pane.IsOk()) pane.Show(true);
      it = p_tabHidden.erase(it);
    }
    for (size_t i = 0; p_columnHidden && i < panes.GetCount(); ++i) {
      wxAuiPaneInfo &pane = panes.Item(i);
      if (rightTool(pane) && pane.IsShown()) {
        pane.Show(false);
        p_tabHidden.insert(pane.window);
      }
    }
    wxAuiPaneInfo &tabs = p_mgr.GetPane(NAME_COLUMN_TABS);
    if (tabs.IsOk()) tabs.Show(false);
    wxAuiPaneInfo &index = p_mgr.GetPane(NAME_PROPERTY_INDEX);
    if (index.IsOk()) index.Show(false);
    return;
  }

  const bool detail = p_panelMode == PANELS_DETAIL;
  if (allowSwitch) {
    int newTab = -1;
    wxWindow *newDetail = 0;
    for (size_t i = 0; i < panes.GetCount(); ++i) {
      wxAuiPaneInfo &pane = panes.Item(i);
      const PaneGroup g = paneGroup(pane);
      if (g == GROUP_NONE || pane.name == NAME_COLUMN_TABS ||
          pane.name == NAME_PROPERTY_INDEX || !pane.IsShown()) {
        continue;
      }
      const int tab = g == GROUP_PROPERTIES ? 1 : 0;
      if (detail && g == GROUP_PROPERTIES && pane.window != p_detail) {
        newDetail = pane.window;
        newTab = 1;
      } else if (tab != p_columnTab || p_columnHidden) {
        newTab = tab;
      }
    }
    if (newDetail) {
      if (getenv("ECCE_DEBUG_PANELS")) fprintf(stderr, "[PANELS] detail taken by shown pane %s\n", p_mgr.GetPane(newDetail).name.ToStdString().c_str());
      p_detail = newDetail;
    }
    if (newTab >= 0) {
      p_columnTab = newTab;
      if (!p_stayCollapsed && p_columnHidden) {
        p_columnHidden = false;
        ewxConfig::getConfig("wxbuilder.ini")->Write("/ColumnHidden", false);
      }
    }
  }

  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (pane.name == NAME_COLUMN_TABS) {
      pane.Show(!p_columnHidden);
      continue;
    }
    const PaneGroup g = paneGroup(pane);
    if (g == GROUP_NONE) {
      continue;
    }
    if (pane.name == NAME_PROPERTY_INDEX) {
      pane.Show(detail && p_columnTab == 1 && !p_columnHidden);
      continue;
    }
    wxWindow *win = pane.window;
    const bool byList = detail && g == GROUP_PROPERTIES;
    const bool wanted = byList ? win == p_detail
                               : (pane.IsShown() || p_tabHidden.count(win));
    const int tab = g == GROUP_PROPERTIES ? 1 : 0;
    if (wanted && tab == p_columnTab && !p_columnHidden) {
      pane.Show(true);
      p_tabHidden.erase(win);
    } else {
      if (pane.IsShown()) {
        pane.Show(false);
        //  A panel that is off the screen must not keep its overlay in
        //  the viewer, same as when it is closed.
        VizPropertyPanel *viz = dynamic_cast<VizPropertyPanel*>(win);
        if (viz) viz->setFocus(false);
      }
      if (wanted && !byList) p_tabHidden.insert(win);
      else p_tabHidden.erase(win);
    }
  }

  for (int t = 0; t < 2; ++t) {
    wxToggleButton *b = p_tabButtons[t];
    if (!b) continue;
    //  A pressed GTK toggle differs from a raised one by a faint shade
    //  only; the selected tab also gets the selection colours and bold.
    const bool on = t == p_columnTab;
    b->SetValue(on);
    wxFont f = b->GetFont();
    f.SetWeight(on ? wxFONTWEIGHT_BOLD : wxFONTWEIGHT_NORMAL);
    b->SetFont(f);
    if (on) {
      b->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT));
      b->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT));
    } else {
      b->SetBackgroundColour(wxNullColour);
      b->SetForegroundColour(wxNullColour);
    }
    b->Refresh();
  }
}


//  The tool and Properties menus tick what the user has open.
void Builder::syncMenuChecks()
{
  if (p_viewMenu) {
    p_viewMenu->Check(ID_VIEW_TOGGLE_COLUMN, p_columnHidden);
    p_panelModeMenu->Check(ID_VIEW_PANELS_CLASSIC + p_panelMode, true);
  }
  if (p_toggleButton) {
    p_toggleButton->SetBitmap(wxArtProvider::GetBitmap(
        p_columnHidden ? wxART_GO_BACK : wxART_GO_FORWARD, wxART_BUTTON));
    p_toggleButton->SetToolTip(p_columnHidden ? _("Show the side panels")
                                              : _("Hide the side panels"));
  }
  if (!p_toolMenu || !p_propertyMenu) {
    return;
  }
  for (int i = 0; i < p_toolCount; ++i) {
    wxMenuItem *item = p_toolMenu->FindItem(ID_TOOLMENU_ITEM + i);
    if (!item) continue;
    wxAuiPaneInfo &pane = p_mgr.GetPane(item->GetItemLabelText());
    if (pane.IsOk() && item->IsCheckable()) {
      item->Check(paneWanted(pane));
    }
  }
  for (size_t i = 0; i < p_propertyMenu->GetMenuItemCount(); ++i) {
    wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
    if (!item || !item->IsCheckable()) continue;
    wxAuiPaneInfo &pane = p_mgr.GetPane(item->GetItemLabelText());
    if (pane.IsOk()) {
      item->Check(paneWanted(pane));
    }
  }
}


//  wxAuiManager::Update() with the layout's own rules applied first and
//  the folded panes' windows hidden again after (Update() re-shows them).
static int s_holdDepth = 0;

BuilderRedrawHold::BuilderRedrawHold(wxWindow *frame) : p_frame(frame)
{
#ifdef __WXMSW__
  s_holdDepth++;
  p_frame->Freeze();
#endif
}


BuilderRedrawHold::~BuilderRedrawHold()
{
#ifdef __WXMSW__
  p_frame->Thaw();
  if (--s_holdDepth == 0) {
    ::RedrawWindow((HWND)p_frame->GetHWND(), NULL, NULL,
                   RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN |
                   RDW_UPDATENOW);
  }
#endif
}


static bool s_updatingPanes = false;

void Builder::updatePanes(bool allowSwitch)
{
  watchTabSize();
  //  wxAuiManager::Update() lays the frame out, and a size event handled on
  //  the way can ask for another Update(), which frees the sizer items the
  //  outer one is still walking (a crash opening a calculation with MOs on
  //  macOS).  A nested request is run once the outer one is done.
  static bool again = false, againSwitch = false;
  bool &updating = s_updatingPanes;
  if (updating) {
    again = true;
    againSwitch = againSwitch || allowSwitch;
    if (getenv("ECCE_DEBUG_PANELS"))
      fprintf(stderr, "[PANELS] updatePanes nested, deferred\n");
    return;
  }
  updating = true;
  PanelGuard guard(p_panelBuildDepth);
  BuilderRedrawHold hold(this);
  holdColumnWidth(false);
  //  A panel dragged out of the column no longer holds the detail slot.
  if (p_detail && p_panelMode == PANELS_DETAIL) {
    const wxAuiPaneInfo &d = p_mgr.GetPane(p_detail);
    if (d.IsOk() && paneGroup(d) != GROUP_PROPERTIES) p_detail = 0;
  }
  keepIndexOnTop();
  syncColumn(allowSwitch);
  {
    wxAuiPaneInfo &idx = p_mgr.GetPane(static_cast<wxWindow*>(p_index));
    //  Only the closed/open switch: a sash drag's own proportions stay.
    const int share = indexProportion();
    if (idx.IsOk() && p_indexSized &&
        (share == 100000 || idx.dock_proportion == 100000))
      idx.dock_proportion = share;
  }
  //  Update() shows a pane's window before it lays the frame out, so the
  //  window would first appear wherever it was (the frame's corner, over
  //  the viewer).  Off the frame it is not seen until it is placed.
  wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
  for (size_t i = 0; i < all.GetCount(); ++i) {
    wxAuiPaneInfo &pane = all.Item(i);
    if (pane.window && pane.IsShown() && !pane.IsFloating() &&
        !pane.window->IsShown()) {
      pane.window->Move(-30000, -30000);
    }
  }
  keepColumnWidth();
  columnMinWidth();
  holdColumnWidth(true);
  p_mgr.Update();
  fitToolColumn();
  updating = false;
  if (again) {
    again = false;
    const bool sw = againSwitch;
    againSwitch = false;
    updatePanes(sw);
    return;
  }
  syncMenuChecks();
  initShownPanels();
}


//  Run after every p_mgr.Update() (setAfterUpdate in Create()).
void Builder::hideFoldedWindows()
{
  for (map<wxWindow*, FoldState>::iterator it = p_folded.begin();
       it != p_folded.end(); ++it) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(it->first);
    if (pane.IsOk() && pane.IsShown() && it->first->IsShown()) {
      it->first->Hide();
    }
  }
}


//  Builds the property panels that are really on screen; PropertyPanel::
//  Show() skips those wxAUI shows while their frame is still hidden.
void Builder::initShownPanels()
{
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (!pane.IsShown() || pane.IsToolbar() || !pane.window ||
        !pane.window->IsShownOnScreen()) {
      continue;
    }
    PropertyPanel *pp = dynamic_cast<PropertyPanel*>(pane.window);
    if (pp) pp->ensureInitialized();
  }
}


void Builder::setColumnTab(int tab, bool save)
{
  p_columnTab = tab ? 1 : 0;
  p_columnHidden = false;
  if (save) {
    p_columnTabChosen = true;   // for this calculation, see setContext()
  }
  keepColumnWidth();
  updatePanes();
}


//  The Properties list no longer asks for a width of its own (62 characters
//  made the column jump when Properties was opened); holdColumnWidth() keeps
//  the width, and a panel wider than it widens the column once.
void Builder::keepColumnWidth()
{
  wxAuiPaneInfo &idx = p_mgr.GetPane(wxString(NAME_PROPERTY_INDEX));
  if (idx.IsOk() && idx.min_size.x > ewxBitmap::scaled(200)) {
    idx.MinSize(wxSize(ewxBitmap::scaled(200), idx.min_size.y));
  }
}


//  A sash drag between docked panes.  wxAUI (3.2) sizes panes from integer
//  dock proportions; the column's panes carry 1 (stay at their floor) or
//  100000 (take the rest), so the share it computes for a dragged pane
//  rounds to nothing useful.  On the press every resizable pane of that
//  column gets its present height as its proportion, so the drag moves
//  pixels.  AUI also holds the frame's mouse capture for the drag and,
//  live-resizing (GTK3), ends a drag inside a motion event when no
//  resizable pane follows the sash and then captures again; the release
//  no longer counts as the end of a drag and the capture stayed, so the
//  window took no clicks.  A release, or a motion without the button,
//  that finds the capture still held ends it.
void Builder::guardSashDrag()
{
  p_mgr.Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    const int x = event.GetX();
    //  A folded pane is Fixed(), so AUI gives it no sash: the top edge of
    //  the pane below it grabs nothing (#346).  That edge is dragged here:
    //  the resizable pane above the folded ones and the pane below trade
    //  height, as AUI would trade it across a sash.
    endEdgeDrag();
    bool ownDrag = false;
    wxAuiDockArt *art = p_mgr.GetArtProvider();
    const int caption = art->GetMetric(wxAUI_DOCKART_CAPTION_SIZE);
    const int border = art->GetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE);
    {
      wxAuiPaneInfoArray &docked = p_mgr.GetAllPanes();
      //  rect is the client area: the caption and border lie above it.
      auto topOf = [caption, border](const wxAuiPaneInfo &q) {
        return q.rect.y - (q.HasCaption() ? caption : 0) -
               (q.HasBorder() ? border : 0);
      };
      auto fullHeight = [caption, border](const wxAuiPaneInfo &q) {
        return q.rect.height + (q.HasCaption() ? caption : 0) +
               (q.HasBorder() ? 2 * border : 0);
      };
      for (size_t i = 0; i < docked.GetCount(); ++i) {
        wxAuiPaneInfo &below = docked.Item(i);
        if (!below.window || !below.IsShown() || below.IsFloating() ||
            below.IsToolbar() || below.dock_direction != wxAUI_DOCK_RIGHT ||
            !below.IsResizable() || p_folded.count(below.window) ||
            x < below.rect.x || x >= below.rect.GetRight() ||
            event.GetY() < topOf(below) - 3 || event.GetY() > topOf(below)) {
          continue;
        }
        //  The pane directly above, then up through the folded ones.
        wxAuiPaneInfo *above = 0;
        int topEdge = topOf(below);
        bool skipped = false;
        for (;;) {
          above = 0;
          for (size_t j = 0; j < docked.GetCount(); ++j) {
            wxAuiPaneInfo &q = docked.Item(j);
            if (q.window && q.IsShown() && !q.IsFloating() &&
                !q.IsToolbar() && q.dock_direction == wxAUI_DOCK_RIGHT &&
                q.dock_layer == below.dock_layer &&
                q.rect.x == below.rect.x && q.rect.GetBottom() < topEdge &&
                (!above || q.rect.y > above->rect.y)) {
              above = &q;
            }
          }
          if (!above || !p_folded.count(above->window)) break;
          topEdge = topOf(*above);
          skipped = true;
        }
        if (above && skipped && above->IsResizable()) {
          p_edgeAbove = above->window;
          p_edgeBelow = below.window;
          p_edgeY0 = event.GetY();
          p_edgeHeightAbove = fullHeight(*above);
          p_edgeHeightBelow = fullHeight(below);
          ownDrag = true;
        }
        break;
      }
    }
    //  The list may be dragged lower than the rows it opened with.
    wxAuiPaneInfo &index = p_mgr.GetPane(static_cast<wxWindow*>(p_index));
    if (index.IsOk() && index.IsShown() && !index.IsFloating() &&
        !p_folded.count(p_index) && p_panelMode == PANELS_DETAIL &&
        x >= index.rect.x && x < index.rect.GetRight()) {
      p_indexPressed = index.rect.height;
      index.MinSize(wxSize(index.min_size.x,
          std::min(index.min_size.y, p_index->preferredHeight(3))));
    }
    //  AUI shares the dock among whole panes, caption and border included.
    wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
    for (size_t i = 0; i < all.GetCount(); ++i) {
      wxAuiPaneInfo &pane = all.Item(i);
      if (pane.window && pane.IsShown() && !pane.IsFloating() &&
          !pane.IsToolbar() && pane.IsResizable() &&
          pane.dock_direction == wxAUI_DOCK_RIGHT &&
          x >= pane.rect.x && x < pane.rect.GetRight() &&
          pane.rect.height > 0) {
        pane.dock_proportion = pane.rect.height +
            (pane.HasCaption() ? caption : 0) +
            (pane.HasBorder() ? 2 * border : 0);
      }
    }
    if (ownDrag) {
      for (size_t k = 0; k < all.GetCount(); ++k) {
        if (all.Item(k).window == p_edgeAbove)
          all.Item(k).dock_proportion = p_edgeHeightAbove;
        if (all.Item(k).window == p_edgeBelow)
          all.Item(k).dock_proportion = p_edgeHeightBelow;
      }
      if (!HasCapture()) CaptureMouse();
      SetCursor(wxCursor(wxCURSOR_SIZENS));
      return;
    }
    event.Skip();
  });
  p_mgr.Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    if (p_edgeAbove) {
      if (!event.LeftIsDown()) {
        endEdgeDrag();
        return;
      }
      wxAuiPaneInfo &a = p_mgr.GetPane(p_edgeAbove);
      wxAuiPaneInfo &b = p_mgr.GetPane(p_edgeBelow);
      if (a.IsOk() && b.IsOk()) {
        //  Neither pane goes below its floor (client floor plus chrome).
        wxAuiDockArt *art = p_mgr.GetArtProvider();
        const int chrome = (a.HasCaption() ?
            art->GetMetric(wxAUI_DOCKART_CAPTION_SIZE) : 0) +
            (a.HasBorder() ? 2 * art->GetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE) : 0);
        const int chromeB = (b.HasCaption() ?
            art->GetMetric(wxAUI_DOCKART_CAPTION_SIZE) : 0) +
            (b.HasBorder() ? 2 * art->GetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE) : 0);
        int dy = event.GetY() - p_edgeY0;
        dy = std::max(dy, a.min_size.y + chrome - p_edgeHeightAbove);
        dy = std::min(dy, p_edgeHeightBelow - b.min_size.y - chromeB);
        a.dock_proportion = p_edgeHeightAbove + dy;
        b.dock_proportion = p_edgeHeightBelow - dy;
        p_mgr.Update();
      }
      return;
    }
    if (HasCapture() && !event.LeftIsDown()) {
      endStuckSashDrag();
      return;
    }
    event.Skip();
  });
  p_mgr.Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    if (p_edgeAbove) {
      endEdgeDrag();
      return;
    }
    event.Skip();
    CallAfter([this]() {
      if (HasCapture()) endStuckSashDrag();
    });
  });
}


void Builder::endEdgeDrag()
{
  if (!p_edgeAbove) return;
  p_edgeAbove = p_edgeBelow = 0;
  if (HasCapture()) ReleaseMouse();
  SetCursor(wxNullCursor);
}


void Builder::endStuckSashDrag()
{
  if (getenv("ECCE_DEBUG_SASH"))
    fprintf(stderr, "ECCE_DEBUG_SASH: releasing a capture left by a drag\n");
  ReleaseMouse();
  wxMouseCaptureLostEvent lost(GetId());
  lost.SetEventObject(this);
  p_mgr.ProcessEvent(lost);
}


//  A one-column layout keeps the width the column last had.  AUI sizes the
//  dock from the panes that are shown, so each tab would bring its own;
//  apply=false records the width (a dragged sash included), apply=true
//  tells every column pane to be that wide before the next layout.
void Builder::holdColumnWidth(bool apply)
{
  if (!isColumnMode() || p_columnHidden) return;
  const int floor = apply ? columnMinWidth() : 0;
  wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
  for (size_t i = 0; i < all.GetCount(); ++i) {
    wxAuiPaneInfo &pane = all.Item(i);
    if (!pane.window || pane.IsToolbar() || pane.IsFloating() ||
        pane.dock_direction != wxAUI_DOCK_RIGHT || pane.dock_layer < 1 ||
        pane.name == NAME_COLUMN_TOGGLE) {
      continue;
    }
    if (!apply) {
      if (pane.IsShown() && pane.window->IsShownOnScreen() &&
          pane.rect.width >= 100) {
        p_columnWidth = pane.rect.width;
        return;
      }
    } else if (p_columnWidth > 0) {
      const int w = std::max(p_columnWidth, floor);
      pane.rect.width = w;
      pane.BestSize(wxSize(w, pane.best_size.y));
    }
  }
}


//  List + detail: make `win` the one open property panel.
void Builder::setDetail(wxWindow *win)
{
  keepColumnWidth();
  if (p_detail && p_detail != win) {
    wxAuiPaneInfo &old = p_mgr.GetPane(p_detail);
    if (old.IsOk() && paneGroup(old) == GROUP_PROPERTIES) {
      old.Show(false);
      unfocusPanel(p_detail);
    }
  }
  p_detail = win;
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (pane.IsOk() && pane.dock_proportion < detailProportion())
    pane.dock_proportion = detailProportion();
  syncIndexSelection(win);
}


//  The Properties list highlights the panel that is shown.  Quiet: the
//  list's own selection event would open the panel a second time.
void Builder::syncIndexSelection(wxWindow *win)
{
  if (!p_index || !win) return;
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (pane.IsOk() && dynamic_cast<PropertyPanel*>(win)) {
    const string shared = PropertyPanelFactory::getPropertyPanelFactory()
        .entryOf(pane.name.ToStdString());
    p_index->setSelected(dynamic_cast<MoPanel*>(win) ?
       static_cast<MoPanel*>(win)->selectedSurface() :
       shared.empty() ? pane.name.ToStdString() : shared);
  }
}


void Builder::showEntryMember(const string& name)
{
  CallAfter([this, name]() { selectDetail(name); });
}


void Builder::selectDetail(const string& name)
{
  string panelName = name;
  MoPanel *mo = dynamic_cast<MoPanel*>(p_mgr.GetPane("MOs").window);
  bool surface = false;
  if (mo && name == "Surfaces" && !mo->surfaceEntries().empty()) {
    panelName = "MOs";
    surface = true;
  }
  //  A shared row (Charges) opens the method shown last, else the first
  //  this calculation has; choosing a method there remembers it.
  PropertyPanelFactory &factory = PropertyPanelFactory::getPropertyPanelFactory();
  string shared = factory.entryOf(name);
  if (!p_mgr.GetPane(wxString(name)).IsOk()) {
    vector<string> members = factory.entryMembers(name);
    if (!members.empty()) {
      shared = name;
      panelName.clear();
      if (p_entryLast.count(name) && p_mgr.GetPane(wxString(p_entryLast[name])).IsOk())
        panelName = p_entryLast[name];
      for (size_t i = 0; panelName.empty() && i < members.size(); ++i)
        if (p_mgr.GetPane(wxString(members[i])).IsOk() &&
            !panelRedundant(members[i]))
          panelName = members[i];
    }
  } else if (!shared.empty()) {
    p_entryLast[shared] = name;
  }
  wxAuiPaneInfo &pane = p_mgr.GetPane(wxString(panelName));
  if (!pane.IsOk()) {
    return;
  }
  BuilderRedrawHold hold(this);
  //  Switching modes hides one set of controls and lays out the other; an
  //  Update() on the way (the pane caption, AUI) would otherwise paint the
  //  old MO table over the new layout for a frame.
  std::unique_ptr<wxWindowUpdateLocker> moFrozen;
  if (mo && (surface || name == "MOs") && mo->IsShownOnScreen())
    moFrozen.reset(new wxWindowUpdateLocker(mo));
  //  MOs and Surfaces are one panel in two modes, and showing it selects
  //  its list row by its current mode: switch the mode first, or the list
  //  jumps between the two rows (#965).
  if (surface) mo->setSurfaceMode(true);
  else if (mo && name == "MOs") mo->selectFieldType("MO");
  if (p_panelMode == PANELS_DETAIL && paneGroup(pane) == GROUP_PROPERTIES) {
    setDetail(pane.window);
  }
  pane.Show(true);
  if (pane.IsFloating() && pane.frame) {
    pane.frame->Raise();
  }
  //  An accordion keeps folded panes folded across updatePanes().
  if (p_panelMode == PANELS_ACCORDION && paneGroup(pane) == GROUP_PROPERTIES)
    accordionNormalize(pane.window);
  sizeIndexPane();
  updatePanes(true);
  focusShownPanel(pane.window);
  if (p_index) p_index->setSelected(shared.empty() ? name : shared);
}


//  List + detail: exactly one docked property panel is open.  Keeps the
//  current one, else one that happens to be shown, else the first of
//  DEFAULT_PANEL_ORDER, else the first in the descriptor.
void Builder::ensureDetail()
{
  if (p_panelMode != PANELS_DETAIL) {
    return;
  }
  PropertyPanelFactory &factory = PropertyPanelFactory::getPropertyPanelFactory();
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  vector<wxAuiPaneInfo*> docked;
  wxWindow *shown = 0;
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (paneGroup(pane) == GROUP_PROPERTIES &&
        pane.name != NAME_PROPERTY_INDEX) {
      docked.push_back(&pane);
      if (!shown && pane.IsShown() && pane.name != "Diffraction") shown = pane.window;
    }
  }
  wxAuiPaneInfo &current = p_mgr.GetPane(p_detail);
  const bool valid = p_detail && current.IsOk() &&
                     paneGroup(current) == GROUP_PROPERTIES;
  if (!valid) {
    if (getenv("ECCE_DEBUG_PANELS")) fprintf(stderr, "[PANELS] detail chosen by default\n");
    p_detail = shown;
    for (size_t k = 0; !p_detail &&
         k < sizeof(DEFAULT_PANEL_ORDER) / sizeof(DEFAULT_PANEL_ORDER[0]);
         ++k) {
      for (size_t i = 0; i < docked.size(); ++i) {
        if (docked[i]->name == DEFAULT_PANEL_ORDER[k]) {
          p_detail = docked[i]->window;
        }
      }
    }
    int best = 1 << 30;
    for (size_t i = 0; !p_detail && i < docked.size(); ++i) {
      if (docked[i]->name == "Diffraction") continue;   // computes on opening (#1245)
      const int order = factory.indexOf(docked[i]->name.ToStdString());
      if (order >= 0 && order < best) {
        best = order;
        p_detail = docked[i]->window;
      }
    }
  }
  for (size_t i = 0; i < docked.size(); ++i) {
    if (docked[i]->window != p_detail) {
      if (docked[i]->IsShown()) {
        VizPropertyPanel *viz = dynamic_cast<VizPropertyPanel*>(docked[i]->window);
        if (viz) viz->setFocus(false);
      }
      docked[i]->Show(false);
      p_tabHidden.erase(docked[i]->window);
      unfoldPane(*docked[i]);
    }
  }
  if (p_detail) {
    unfoldPane(p_mgr.GetPane(p_detail));
  }
}


//  Accordion: every docked property panel is a caption bar and exactly one
//  is open -- `keepOpen` if given, else the one open already, else the
//  default.  Opening one folds the others.
void Builder::accordionNormalize(wxWindow *keepOpen)
{
  if (p_panelMode != PANELS_ACCORDION) {
    return;
  }
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  vector<wxAuiPaneInfo*> docked;
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (paneGroup(pane) == GROUP_PROPERTIES &&
        pane.name != NAME_PROPERTY_INDEX && paneWanted(pane)) {
      docked.push_back(&pane);
    }
  }
  wxWindow *open = keepOpen;
  for (size_t i = 0; !open && i < docked.size(); ++i) {
    if (docked[i]->window == p_accordionOpen &&
        !p_folded.count(docked[i]->window)) {
      open = p_accordionOpen;
    }
  }
  for (size_t i = 0; !open && i < docked.size(); ++i) {
    if (!p_folded.count(docked[i]->window) && docked[i]->name != "Diffraction")
      open = docked[i]->window;
  }
  for (size_t k = 0; !open &&
       k < sizeof(DEFAULT_PANEL_ORDER) / sizeof(DEFAULT_PANEL_ORDER[0]); ++k) {
    for (size_t i = 0; i < docked.size(); ++i) {
      if (docked[i]->name == DEFAULT_PANEL_ORDER[k]) open = docked[i]->window;
    }
  }
  for (size_t i = 0; !open && i < docked.size(); ++i)
    if (docked[i]->name != "Diffraction") open = docked[i]->window;
  for (size_t i = 0; i < docked.size(); ++i) {
    foldPane(docked[i]->window, docked[i]->window != open);
  }
  p_accordionOpen = open;
}


//  The list at the top of the list + detail layout.
void Builder::updatePropertyIndex()
{
  if (!p_index || !p_calculation || p_panelMode != PANELS_DETAIL) {
    return;
  }
  // No header: the name, code, theory and energy are in Calculation
  // Summary and Energies, and the list gets the room.
  p_index->setHeader(wxEmptyString, wxEmptyString, wxEmptyString);

  PropertyPanelFactory &factory = PropertyPanelFactory::getPropertyPanelFactory();
  vector<std::pair<int, PropertyIndexPanel::Entry> > ordered;
  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end();
       ++it) {
    if (panelRedundant((*it)->getName())) continue;
    PropertyIndexPanel::Entry entry;
    entry.name = (*it)->getName();
    entry.group = factory.groupOf(entry.name);
    ordered.push_back(std::make_pair(factory.indexOf(entry.name), entry));
  }
  std::sort(ordered.begin(), ordered.end(),
            [](const std::pair<int, PropertyIndexPanel::Entry>& a,
               const std::pair<int, PropertyIndexPanel::Entry>& b) {
              return a.first < b.first;
            });
  //  Panels sharing an <entry> (the charge methods) are one row, at the
  //  place of the first, and each one's choice lists the others shown.
  map<string, vector<string> > members;
  for (size_t i = 0; i < ordered.size(); ++i) {
    const string shared = factory.entryOf(ordered[i].second.name);
    if (!shared.empty()) members[shared].push_back(ordered[i].second.name);
  }
  for (size_t i = 0; i < ordered.size(); ) {
    const string shared = factory.entryOf(ordered[i].second.name);
    if (shared.empty()) { ++i; continue; }
    ordered.erase(ordered.begin() + i);
    if (members[shared].empty()) continue;   // its row is placed already
    PropertyIndexPanel::Entry row;
    row.name = shared;
    row.group = factory.groupOf(members[shared].front());
    row.tooltip = "One method at a time; choose it at the top of the panel";
    ordered.insert(ordered.begin() + i, std::make_pair(-1, row));
    for (PropertyPanel *p : panels)
      if (factory.entryOf(p->getName()) == shared)
        p->setEntryChoices(members[shared]);
    members[shared].clear();
    ++i;
  }
  vector<PropertyIndexPanel::Entry> entries;
  for (size_t i = 0; i < ordered.size(); ++i) {
    entries.push_back(ordered[i].second);
    if (ordered[i].second.name == "MOs") {
      const string entry_group_of_mos = ordered[i].second.group;
      MoPanel *mo = dynamic_cast<MoPanel*>(p_mgr.GetPane("MOs").window);
      if (mo && !mo->surfaceEntries().empty())
        entries.push_back({"Surfaces", entry_group_of_mos,
          "Molecular surface, density, spin density, ESP, ELF, LOL, NCI, deformation density and Fukui functions"});
    }
  }
  p_index->setEntries(entries);
  sizeIndexPane();
  if (p_detail) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(p_detail);
    if (pane.IsOk()) syncIndexSelection(pane.window);
  }
}


/**
 * The Properties list is as tall as its rows (up to a share of the screen, then it scrolls)
 * and the panel below it takes the rest.  Its share of the column starts
 * at the floor; once the user drags the sash the pixel proportions the drag
 * sets stay, so this only moves the floor.
 */
//  The list's share of the column: its floor while a panel is open below
//  it, the whole column otherwise.  AUI hands spare height out by
//  proportion even to a Fixed pane, so with the list at 1 the tab buttons
//  grew to hundreds of pixels.
int Builder::indexProportion() const
{
  PropertyPanel *open = p_panelMode == PANELS_DETAIL
      ? dynamic_cast<PropertyPanel*>(p_detail) : 0;
  if (open) {
    const wxAuiPaneInfo &d = const_cast<BuilderAuiManager&>(p_mgr).GetPane(p_detail);
    if (d.IsOk() && d.IsShown() && !d.IsFloating() && !p_folded.count(p_detail))
      return 1;
  }
  return 100000;
}


//  Rows the Properties list keeps visible while a panel is open below it.
static const int INDEX_ROWS_KEPT = 8;
//  The same while the open panel needs the room for its plot.
static const int INDEX_ROWS_PLOT = 5;

//  The same while the open panel needs the room for its table's rows.
static const int INDEX_ROWS_TABLE = 4;
//  Table rows an open panel shows before the list keeps more than those.
static const int TABLE_ROWS_WANTED = 8;

//  Height `panel` needs to show `rows` rows of its first shown table (all of
//  them if it has fewer), or -1 without one or before it is laid out.  A
//  table panel (MOs) at its floor shows controls and no rows, so the list
//  yields to this first.  With `growing` a table of a fixed height counts as
//  none: a higher pane would only give it empty space below.
static int tableRowsHeight(wxWindow *panel, int rows, bool growing = false)
{
  std::vector<wxWindow*> todo(1, panel);
  while (!todo.empty()) {
    wxWindow *w = todo.back();
    todo.pop_back();
    wxGrid *g = dynamic_cast<wxGrid*>(w);
    wxListCtrl *l = growing ? dynamic_cast<wxListCtrl*>(w) : 0;
    if ((g || (l && l->InReportView())) && w->IsShownOnScreen()) {
      if (growing) {
        wxSizer *sizer = w->GetContainingSizer();
        wxSizerItem *item = sizer ? sizer->GetItem(w) : 0;
        if (item && item->GetProportion() == 0) return -1;
      }
      int have = 0, rowH = 0, tableH = 0;
      if (g) {
        have = g->GetNumberRows();
        rowH = have > 0 ? g->GetRowSize(0) : g->GetDefaultRowSize();
        tableH = g->GetGridWindow()->GetClientSize().y;
      } else {
        wxRect r;
        have = l->GetItemCount();
        if (have < 1 || !l->GetItemRect(l->GetTopItem(), r)) return -1;
        rowH = r.height;
        tableH = l->GetClientSize().y - std::max(0, r.y);
      }
      rowH = std::max(1, rowH);
      if (panel->GetSize().y < 4 * rowH) return -1;
      if (have > 0) rows = std::min(rows, have);
      return panel->GetSize().y - tableH + rows * rowH;
    }
    for (wxWindowList::compatibility_iterator n = w->GetChildren().GetFirst();
         n; n = n->GetNext()) todo.push_back(n->GetData());
  }
  return -1;
}

void Builder::sizeIndexPane()
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(static_cast<wxWindow*>(p_index));
  if (!pane.IsOk()) return;
  //  Its share stays minimal every time, also over a saved layout that gave
  //  the list half the column (the open panel was squashed under it).
  //  All its rows when they fit; a long list stops at 40 % of the window
  //  and scrolls, so a panel with a table or plot keeps its room.
  int cap = std::max(150, GetClientSize().y * 2 / 5);
  //  List + detail: the open panel's opening height comes first, but the
  //  list keeps about eight rows; a tall panel (Diffraction, MOs) takes the
  //  rest and shrinks its plot below its opening height, down to its floor.
  //  At three rows the other entries could not be reached by a click.
  PropertyPanel *open = p_panelMode == PANELS_DETAIL
      ? dynamic_cast<PropertyPanel*>(p_detail) : 0;
  int fits = -1;   // the list's most, so that the open panel's floor fits under it
  wxAuiPaneInfo &detail = open ? p_mgr.GetPane(p_detail) : wxAuiNullPaneInfo;
  if (open && detail.IsOk() && detail.IsShown() && !detail.IsFloating() &&
      !p_folded.count(p_detail)) {
    //  The column's own height (the toggle pane spans it), less the tab
    //  strip; the two panes' rectangles are stale until a layout has run.
    wxAuiPaneInfo &column = p_mgr.GetPane("Column Toggle");
    wxAuiPaneInfo &tabs = p_mgr.GetPane("Panel Tabs");
    const int columnH = column.IsOk() && column.rect.height > 0
        ? column.rect.height : GetClientSize().y - 70;
    const int room = columnH - (tabs.IsOk() ? tabs.min_size.y + 12 : 46);
    const int caption =
        p_mgr.GetArtProvider()->GetMetric(wxAUI_DOCKART_CAPTION_SIZE);
    if (open->plotRoomHeight() < 0) open->Layout();
    const int need = std::max(std::max(80, open->minimumHeight()),
                              std::max(tableRowsHeight(open, 3),
                                       open->plotRoomHeight()));
    const int least = p_index->preferredHeight(
        open->plotRoomHeight() > 0 ? INDEX_ROWS_PLOT : 3);
    int kept = std::min(p_index->preferredHeight(INDEX_ROWS_KEPT),
        std::max(least, room - need - 2 * caption));
    int opening = open->openingHeight();
    //  A table worth reading comes before the list's last rows: the list
    //  scrolls as well.  A plot panel has its own rule (plotRoomHeight).
    const int table = open->plotRoomHeight() > 0 ? -1
        : tableRowsHeight(open, TABLE_ROWS_WANTED, true);
    if (table > 0) {
      kept = std::min(kept,
          std::max(p_index->preferredHeight(INDEX_ROWS_TABLE),
                   room - table - 2 * caption));
      opening = std::max(opening, table + 2 * caption);
    }
    cap = std::max(kept, std::min(cap, room - opening));
    //  A place the user gave the divider stays, for the next panels too.
    if (p_indexPressed > 0 && pane.dock_proportion > 1 &&
        pane.dock_proportion < 100000 &&
        abs(pane.rect.height - p_indexPressed) > 3) {
      p_indexWish = pane.rect.height;
    }
    p_indexPressed = 0;
    if (p_indexWish > 0) {
      cap = std::max(p_index->preferredHeight(3),
                     std::min(p_indexWish, room - 2 * caption - 150));
    }
    //  A panel with a plot scrolls and gets what the list leaves, so its
    //  floor is low: a higher one than the room there is would be drawn past
    //  the window's edge, and the divider could not be dragged down.
    if (open->plotRoomHeight() > 0 && detail.dock_proportion < 300000) {
      const int floor = std::max(80, std::min(open->minimumHeight(), 150));
      if (detail.min_size.y != floor) {
        detail.MinSize(wxSize(detail.min_size.x, floor));
        open->setPaneMinHeight(floor);
      }
      //  The list's least height and that floor must both fit in the column:
      //  in a 1000x636 window they did not, and the panel's top row was
      //  drawn over the list's last rows (#1573).
      const int sash = p_mgr.GetArtProvider()->GetMetric(wxAUI_DOCKART_SASH_SIZE);
      fits = std::max(p_index->preferredHeight(3), room - 2 * caption - sash - floor);
    }
  }
  int height = p_indexWish > 0 && open ? cap
      : std::min(p_index->preferredHeight(1000), cap);
  if (fits > 0) height = std::min(height, fits);
  p_indexSized = true;
  const int share = indexProportion();
  if (pane.min_size.y == height && pane.dock_proportion == share) return;
  pane.dock_proportion = share;
  pane.MinSize(wxSize(pane.min_size.x, height)).BestSize(wxSize(400, height));
  if (pane.IsShown() && !pane.IsFloating()) {
    updatePanes();
    //  A table panel is measured once it has been laid out.
    static bool again = false;
    if (open && !again) {
      again = true;
      sizeIndexPane();
      again = false;
    }
  }
}


//  The Log lives as one caption line in the one-column layouts.
void Builder::collapseLog()
{
  wxAuiPaneInfo &log = p_mgr.GetPane(NAME_TOOL_LOG);
  if (isColumnMode() && log.IsOk() && log.IsShown() && log.window) {
    foldPane(log.window, true);
  }
}


/**
 * Switches the panel layout.  What was open stays open or reachable:
 * the property panels open before are open after (as the one selected
 * panel in list + detail, as the open bar in the accordion).  The two
 * families -- classic, and the one-column layouts -- each keep their own
 * saved tool layout.  `reset` also forgets every saved layout, size and
 * tab.
 */
void Builder::setPanelMode(PanelMode mode, bool reset)
{
  if (mode == p_panelMode && !reset) {
    return;
  }
  PanelGuard guard(p_panelBuildDepth);
  wxBusyCursor busy;
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  PropertyPanelFactory &factory = PropertyPanelFactory::getPropertyPanelFactory();

  vector<wxWindow*> wasOpen;
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (dynamic_cast<PropertyPanel*>(pane.window) && paneWanted(pane) &&
        !(p_panelMode == PANELS_ACCORDION && p_folded.count(pane.window))) {
      wasOpen.push_back(pane.window);
    }
  }
  std::sort(wasOpen.begin(), wasOpen.end(), [&](wxWindow *a, wxWindow *b) {
    return factory.indexOf(p_mgr.GetPane(a).name.ToStdString()) <
           factory.indexOf(p_mgr.GetPane(b).name.ToStdString());
  });
  wxWindow *lastChosen = p_detail ? p_detail : p_accordionOpen;

  if (!reset) {
    savePaneLayout();
  }
  //  Leave the old layout: bring back what a tab was hiding, open every fold.
  const PanelMode previous = p_panelMode;
  const bool wasCollapsed = p_columnHidden;
  p_columnHidden = false;
  p_panelMode = PANELS_CLASSIC;
  syncColumn(false);
  p_columnHidden = wasCollapsed;
  //  unfoldPane() also gives the window its own minimum back.
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    unfoldPane(panes.Item(i));
  }
  p_folded.clear();
  p_tabHidden.clear();
  p_columnSeen.clear();
  p_accordionOpen = 0;
  p_propertyPanelInfo.clear();
  if (reset) {
    config->DeleteGroup("/PaneLayout");
    config->DeleteGroup("/PaneLayoutColumn");
    config->DeleteEntry("/ColumnTab");
    config->DeleteEntry("/ColumnHidden");
    p_indexWish = 0;
    p_columnHidden = false;
    p_columnTabChosen = false;
    p_columnTab = 0;
    p_detail = 0;
    wasOpen.clear();
  }

  p_panelMode = mode;
  config->Write("/PanelMode", MODE_NAMES[mode]);
  (void)previous;

  if (mode == PANELS_DETAIL && !reset) {
    p_detail = 0;
    for (size_t i = 0; i < wasOpen.size(); ++i) {
      if (wasOpen[i] == lastChosen) p_detail = lastChosen;
    }
    if (!p_detail && !wasOpen.empty()) p_detail = wasOpen[0];
  }
  applyGeometry(true);
  loadPaneLayout("", false);

  //  loadPaneLayout() re-added the property panels with the new layout's
  //  starting visibility; put back what was open.
  if (!reset && mode != PANELS_DETAIL) {
    for (size_t i = 0; i < panes.GetCount(); ++i) {
      wxAuiPaneInfo &pane = panes.Item(i);
      if (!dynamic_cast<PropertyPanel*>(pane.window) || pane.IsFloating()) {
        continue;
      }
      const bool open = std::find(wasOpen.begin(), wasOpen.end(),
                                  pane.window) != wasOpen.end();
      pane.Show(mode == PANELS_ACCORDION ? true : open);
    }
    if (mode == PANELS_ACCORDION) {
      wxWindow *keep = 0;
      for (size_t i = 0; i < wasOpen.size(); ++i) {
        if (wasOpen[i] == lastChosen) keep = lastChosen;
      }
      accordionNormalize(keep ? keep : (wasOpen.empty() ? 0 : wasOpen[0]));
    }
  }
  refreshColumn();
  collapseLog();
  updatePanes();
}


/**
 * A tool pane's contents changed size (the Periodic Builder grows once a
 * lattice exists): make sure it still has room.
 */
void Builder::toolPaneResized(const string& name)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(wxString(name));
  if (pane.IsOk() && pane.IsShown()) {
    makeRoomFor(wxString(name));
  }
}


/**
 * The Open structures pane is as tall as its rows: three at least, more as
 * structures are opened.  Its share of the column is too small to take
 * surplus, so this minimum is its height until its sash is dragged.
 */
void Builder::updateContextPane()
{
  if (!p_contextPanel) return;
  wxAuiPaneInfo &pane = p_mgr.GetPane(static_cast<wxWindow*>(p_contextPanel));
  if (!pane.IsOk()) return;
  const int height = p_contextPanel->preferredHeight();
  p_paneFloor[static_cast<wxWindow*>(p_contextPanel)] = height;
  if (pane.min_size.y == height) return;
  pane.MinSize(wxSize(pane.min_size.x, height));
  if (pane.IsShown() && !pane.IsFloating()) updatePanes();
}


/**
 * A property panel gained or lost controls (the MOs panel's ESP colour bar)
 * and needs `need` pixels of height to keep its table readable; 0 returns
 * it to the ordinary floor and share. A docked pane takes the column's
 * spare height from the Properties list, which keeps its own floor.
 */
void Builder::propertyPaneRoom(wxWindow *win, int need)
{
  PropertyPanel *panel = dynamic_cast<PropertyPanel*>(win);
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (!panel || !pane.IsOk() || pane.IsFloating() || !pane.IsShown() ||
      p_folded.count(win)) {
    return;
  }
  const int floor = std::max(80, panel->minimumHeight());
  const bool more = need > floor && need > pane.rect.height;
  const bool held = pane.dock_proportion >= 300000;
  if (!more && !(need <= 0 && held)) return;
  const int height = more ? need : floor;
  pane.MinSize(wxSize(pane.min_size.x, height));
  panel->setPaneMinHeight(height);
  map<wxWindow*, int>::const_iterator base = p_baseProportion.find(win);
  pane.dock_proportion = more ? 300000
      : (p_panelMode == PANELS_DETAIL ? detailProportion()
         : (base == p_baseProportion.end() ? 150 : base->second));
  updatePanes();
}


/**
 * A tool pane opened from the Tools menu gets the height its controls need.
 * The right-hand column holds a fixed number of panes at their minimum
 * height; one more used to be laid out with no height at all, its window
 * left floating over the viewer.  Panes of the same dock that were opened
 * for convenience (tables, Selection, Symmetry, ...) are closed, least
 * wanted first, until the new one fits; they come back from the Tools menu.
 */
void Builder::makeRoomFor(const wxString& name)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(name);
  if (!pane.IsOk() || !pane.IsShown() || pane.IsFloating() || !pane.window ||
      p_columnHidden) {
    return;
  }
  //  The Periodic Builder scrolls, but is useless if it shows one row.
  const int need = name == NAME_TOOL_PBC ? 200 : 150;
  const string victims[] = {
    NAME_TOOL_ATOM_TABLE, NAME_TOOL_RESIDUE_TABLE, NAME_TOOL_SELECTION,
    NAME_TOOL_SYMMETRY, NAME_TOOL_COORDINATES, NAME_TOOL_DNA_BUILDER,
    NAME_TOOL_PEPTIDE_BUILDER, NAME_TOOL_SLICER, NAME_TOOL_CONSTRAINTS,
    NAME_TOOL_FRAGMENTS, NAME_TOOL_BUILD
  };
  //  AUI keeps a docked pane's position as a pixel offset from the top of
  //  its dock and leaves the gap before it empty: put this pane directly
  //  under the ones above it before closing anything.
  bool moved = false;
  for (size_t v = 0; ; ) {
    wxAuiPaneInfo &now = p_mgr.GetPane(name);
    if (now.rect.height >= need) {
      return;
    }
    if (!moved) {
      moved = true;
      vector<wxAuiPaneInfo*> column;
      wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
      for (size_t i = 0; i < all.GetCount(); ++i) {
        wxAuiPaneInfo &o = all.Item(i);
        if (o.IsShown() && !o.IsFloating() && !o.IsToolbar() && o.window &&
            o.dock_direction == now.dock_direction &&
            o.dock_layer == now.dock_layer) {
          column.push_back(&o);
        }
      }
      std::sort(column.begin(), column.end(),
                [](wxAuiPaneInfo *x, wxAuiPaneInfo *y) {
                  return x->rect.y < y->rect.y;
                });
      for (size_t i = 0; i < column.size(); ++i) {
        column[i]->Position((int)i);
      }
      //  Share the column's spare height in favour of the new pane, unless
      //  its floor holds all its controls: it would only get blank space.
      if (!p_contentFloored.count(now.window) || p_paneFloor[now.window] < need)
        now.dock_proportion = 300000;
      updatePanes();
      continue;
    }
    if (v == sizeof(victims) / sizeof(victims[0])) {
      return;
    }
    wxAuiPaneInfo &other = p_mgr.GetPane(wxString(victims[v++]));
    if (!other.IsOk() || !other.IsShown() || other.IsFloating() ||
        other.name == name || other.dock_direction != now.dock_direction) {
      continue;
    }
    other.Show(false);
    p_tabHidden.erase(other.window);
    const int id = p_toolMenu->FindItem(other.name);
    if (id != wxNOT_FOUND) {
      p_toolMenu->Check(id, false);
    }
    updatePanes();
  }
}


// True if AUI gave an open tool pane of a column no height.
bool Builder::columnStarved()
{
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    const wxAuiPaneInfo &pane = panes.Item(i);
    if (pane.window && pane.IsShown() && pane.IsDocked() &&
        !pane.IsToolbar() && !p_folded.count(pane.window) &&
        p_paneFloor.count(pane.window) && pane.rect.height < 2 &&
        (pane.dock_direction == wxAUI_DOCK_RIGHT ||
         pane.dock_direction == wxAUI_DOCK_LEFT)) return true;
  }
  return false;
}


// In a tab the panes lie in the tab's body and the frame gets no size
// events, so the body's are followed. Called again after each layout, as a
// tool moved out to a window and back gets a new body.
void Builder::watchTabSize()
{
  wxWindow *body = p_mgr.GetManagedWindow();
  if (!body || body == this) return;
  body->Unbind(wxEVT_SIZE, &Builder::onTabSize, this);
  body->Bind(wxEVT_SIZE, &Builder::onTabSize, this);
}


void Builder::tabOpened()
{
  watchTabSize();
  if (columnStarved()) fitToolColumn();
}


void Builder::onTabSize(wxSizeEvent& event)
{
  event.Skip();
  //  A pane without height is shared at once: a scrolled window drawn before
  //  it ever had a size makes GTK report negative dimensions, and a question
  //  asked while the calculation loads would hold that layout.
  if (!s_updatingPanes && columnStarved()) fitToolColumn();
  startFitTimer();
}


/**
 * Shares the right-hand column, and a column of tools docked on the left,
 * among its tool panes when their own height floors do not fit in it.  AUI lays out the panes that fit and gives the
 * rest no height (Symmetry, the last default pane, on a 1400x900 screen);
 * each pane's floor is scaled down by the same factor instead, and its
 * controls scroll.  On a screen with room every pane keeps its floor.
 * Lays out again when it changes a floor; returns whether it did.
 */
bool Builder::fitToolColumn()
{
  //  Below this a pane is a caption with a scroll bar.
  static const int SHRUNK_FLOOR = 40;
  bool changed = false;
  for (int round = 0; round < 3; ++round) {
    //  The right-hand column, and any column of tools docked on the left
    //  (dragged there), each shared on its own.
    map<std::tuple<int, int, int>, vector<wxAuiPaneInfo*> > columns;
    wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
    for (size_t i = 0; i < panes.GetCount(); ++i) {
      wxAuiPaneInfo &pane = panes.Item(i);
      const bool right = pane.dock_direction == wxAUI_DOCK_RIGHT &&
                         pane.dock_layer >= 1;
      const bool left = pane.dock_direction == wxAUI_DOCK_LEFT;
      if (!pane.IsShown() || pane.IsFloating() || pane.IsToolbar() ||
          !pane.window || !(right || left) || p_folded.count(pane.window) ||
          !p_paneFloor.count(pane.window)) {
        continue;
      }
      columns[std::make_tuple(pane.dock_direction, pane.dock_layer,
                              pane.dock_row)].push_back(&pane);
    }
    bool now = false;
    for (auto &entry : columns) {
      const vector<wxAuiPaneInfo*> &column = entry.second;
      int avail = 0, need = 0;
      for (wxAuiPaneInfo *pane : column) {
        avail += std::max(0, pane->rect.height);
        need += p_paneFloor[pane->window];
      }
      //  Not laid out yet: a frame not yet sized would shrink everything.
      if (avail <= 0) continue;
      for (wxAuiPaneInfo *pane : column) {
        const int floor = p_paneFloor[pane->window];
        const int want = need <= avail ? floor :
            std::min(floor, std::max(SHRUNK_FLOOR,
                                     (int)((long)floor * avail / need)));
        if (pane->min_size.y != want) {
          pane->MinSize(wxSize(pane->min_size.x, want));
          now = true;
        }
      }
    }
    if (!now) break;
    changed = true;
    p_mgr.Update();
  }
  return changed;
}


//  ---- test hook ------------------------------------------------------

/**
 * ECCE_PANEL_TEST=<file>: for each panel layout, open every property
 * panel through the Properties menu and every tool through the Tools menu,
 * as a click would, and check each one ends up shown with a real size;
 * check the tab buttons, F9, the list, and that switching layouts keeps
 * the open panels.  Writes one line per check to <file>, ending in
 * "RESULT ok" or "RESULT FAILED n".  Inert unless set.
 */
void Builder::runPanelLayoutTest()
{
  const char *path = getenv("ECCE_PANEL_TEST");
  if (!path || !p_calculation) {
    return;
  }
  FILE *out = fopen(path, "w");
  if (!out) {
    return;
  }
  int fails = 0;
  auto note = [&](const string& line) { fprintf(out, "%s\n", line.c_str()); };
  auto fail = [&](const string& line) { ++fails; note("FAIL " + line); };
  auto settle = [&]() {
    for (int i = 0; i < 8; ++i) {
      wxTheApp->Yield(true);
      wxMilliSleep(25);
    }
  };
  auto visible = [&](const wxString& name, string& why) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(name);
    if (!pane.IsOk()) { why = "no pane"; return false; }
    if (!pane.IsShown()) { why = "pane not shown"; return false; }
    //  A folded pane is its caption bar: window hidden by design.
    const bool folded = p_folded.count(pane.window) > 0;
    if (!folded && !pane.window->IsShown()) { why = "window hidden"; return false; }
    if (!pane.IsFloating() && (pane.rect.width < 20 || pane.rect.height < 10)) {
      why = wxString::Format("size %dx%d", pane.rect.width,
                             pane.rect.height).ToStdString();
      return false;
    }
    return true;
  };

  vector<string> names;
  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end();
       ++it) {
    names.push_back((*it)->getName());
  }
  note(wxString::Format("panels: %d", (int)names.size()).ToStdString());

  const PanelMode modes[] = { PANELS_CLASSIC, PANELS_STACKED,
                              PANELS_ACCORDION, PANELS_DETAIL };
  for (int m = 0; m < 4; ++m) {
    setPanelMode(modes[m]);
    settle();
    const string tag = string("[") + MODE_NAMES[modes[m]] + "] ";

    //  Every property panel, from the Properties menu.
    for (size_t i = 0; i < names.size(); ++i) {
      const int id = p_propertyMenu->FindItem(names[i]);
      if (id == wxNOT_FOUND) {
        fail(tag + names[i] + ": no Properties menu item");
        continue;
      }
      //  One at a time: all of them together cannot fit one screen, in
      //  any layout that stacks them, and that is not what is tested.
      wxAuiPaneInfoArray &now = p_mgr.GetAllPanes();
      for (size_t k = 0; k < now.GetCount(); ++k) {
        wxAuiPaneInfo &other = now.Item(k);
        if (dynamic_cast<PropertyPanel*>(other.window) &&
            other.name != names[i] && !other.IsFloating()) {
          other.Show(false);
          p_tabHidden.erase(other.window);
        }
      }
      wxCommandEvent off(wxEVT_MENU, id);
      off.SetInt(0);
      OnPropertyMenuClick(off);
      settle();
      wxCommandEvent on(wxEVT_MENU, id);
      on.SetInt(1);
      OnPropertyMenuClick(on);
      settle();
      string why;
      if (!visible(names[i], why)) {
        fail(tag + names[i] + ": " + why);
      } else if (p_folded.count(p_mgr.GetPane(names[i]).window)) {
        fail(tag + names[i] + ": opened but still folded");
      } else if (!p_propertyMenu->IsChecked(id)) {
        fail(tag + names[i] + ": shown but menu item not ticked");
      }
    }
    note(tag + "property menu checked for all panels");

    //  Every tool pane, from the Tools menu.
    for (int i = 0; i < p_toolCount; ++i) {
      const int id = ID_TOOLMENU_ITEM + i;
      wxMenuItem *item = p_toolMenu->FindItem(id);
      if (!item || !item->IsEnabled()) continue;
      const wxString label = item->GetItemLabelText();
      wxCommandEvent on(wxEVT_MENU, id);
      on.SetInt(1);
      for (int k = 0; k < p_toolCount; ++k) {
        wxMenuItem *oi = p_toolMenu->FindItem(ID_TOOLMENU_ITEM + k);
        if (!oi || oi->GetItemLabelText() == label ||
            oi->GetItemLabelText() == NAME_TOOL_CONTEXT ||
            oi->GetItemLabelText() == NAME_TOOL_LOG) continue;
        wxAuiPaneInfo &other = p_mgr.GetPane(oi->GetItemLabelText());
        if (other.IsOk() && !other.IsFloating()) {
          other.Show(false);
          p_tabHidden.erase(other.window);
        }
      }
      wxAuiPaneInfo &pane = p_mgr.GetPane(label);
      if (pane.IsOk() && label == NAME_TOOL_LOG.c_str()) {
        //  Collapsed to a caption line by design: expand it as a click on
        //  the caption would.
        if (p_folded.count(pane.window)) { foldPane(pane.window, false); updatePanes(); }
      }
      OnToolMenuClick(on);
      settle();
      string why;
      if (!visible(label, why)) {
        fail(tag + label.ToStdString() + ": " + why);
      }
    }
    note(tag + "tools menu checked for all tools");

    if (isColumnMode()) {
      //  The tab buttons.
      for (int tab = 0; tab < 2; ++tab) {
        setColumnTab(tab, false);
        settle();
        wxAuiPaneInfo &tabs = p_mgr.GetPane(NAME_COLUMN_TABS);
        if (!tabs.IsShown()) fail(tag + "tab buttons hidden");
        wxAuiPaneInfo &panesArr = p_mgr.GetPane(NAME_PROPERTY_INDEX);
        if (m == 3 && panesArr.IsShown() != (tab == 1)) {
          fail(tag + "index pane visibility wrong on tab " + std::to_string(tab));
        }
        wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
        for (size_t i = 0; i < all.GetCount(); ++i) {
          wxAuiPaneInfo &pane = all.Item(i);
          const PaneGroup g = paneGroup(pane);
          if (g == GROUP_NONE || pane.name == NAME_COLUMN_TABS ||
              pane.name == NAME_PROPERTY_INDEX) continue;
          const int pt = g == GROUP_PROPERTIES ? 1 : 0;
          if (pt != tab && pane.IsShown()) {
            fail(tag + pane.name.ToStdString() + " shown on the wrong tab");
          }
          if (pt == tab && paneWanted(pane)) {
            string why;
            if (!visible(pane.name, why)) {
              fail(tag + pane.name.ToStdString() + " open on tab " +
                   std::to_string(tab) + " but " + why);
            }
          }
        }
      }
      //  F9 and back.
      setColumnTab(1, false);
      settle();
      vector<wxString> before;
      wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
      for (size_t i = 0; i < all.GetCount(); ++i) {
        if (paneGroup(all.Item(i)) != GROUP_NONE && all.Item(i).IsShown())
          before.push_back(all.Item(i).name);
      }
      wxCommandEvent f9;
      OnViewToggleColumn(f9);
      settle();
      for (size_t i = 0; i < before.size(); ++i) {
        if (p_mgr.GetPane(before[i]).IsShown())
          fail(tag + before[i].ToStdString() + " still shown after F9");
      }
      OnViewToggleColumn(f9);
      settle();
      for (size_t i = 0; i < before.size(); ++i) {
        string why;
        if (!visible(before[i], why))
          fail(tag + before[i].ToStdString() + " not back after F9: " + why);
      }
      note(tag + "tabs and F9 checked");
    } else {
      //  Classic: collapsing hides the right-hand tools, keeps the left.
      vector<wxString> rightShown, leftShown;
      wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
      for (size_t i = 0; i < all.GetCount(); ++i) {
        wxAuiPaneInfo &pane = all.Item(i);
        if (!pane.window || pane.IsToolbar() || pane.IsFloating() ||
            !pane.IsShown() || pane.name == NAME_COLUMN_TOGGLE) continue;
        if (pane.dock_direction == wxAUI_DOCK_RIGHT) rightShown.push_back(pane.name);
        if (pane.dock_direction == wxAUI_DOCK_LEFT) leftShown.push_back(pane.name);
      }
      if (rightShown.empty()) fail(tag + "no right-hand tool open to collapse");
      wxCommandEvent f9;
      OnViewToggleColumn(f9);
      settle();
      for (size_t i = 0; i < rightShown.size(); ++i) {
        if (p_mgr.GetPane(rightShown[i]).IsShown())
          fail(tag + rightShown[i].ToStdString() + " still shown after collapse");
      }
      for (size_t i = 0; i < leftShown.size(); ++i) {
        string why;
        if (!visible(leftShown[i], why))
          fail(tag + leftShown[i].ToStdString() + " lost by collapse: " + why);
      }
      if (!p_mgr.GetPane(NAME_COLUMN_TOGGLE).IsShown())
        fail(tag + "arrow strip gone when collapsed");
      OnViewToggleColumn(f9);
      settle();
      for (size_t i = 0; i < rightShown.size(); ++i) {
        string why;
        if (!visible(rightShown[i], why))
          fail(tag + rightShown[i].ToStdString() + " not back after expand: " + why);
      }
      note(tag + "collapse checked");
    }

    if (m == 3) {
      for (size_t i = 0; i < names.size(); ++i) {
        bool listed = false;
        vector<string> list = p_index->listing();
        for (size_t k = 0; k < list.size(); ++k) {
          if (list[k].size() > names[i].size() &&
              list[k].compare(list[k].size() - names[i].size(),
                              names[i].size(), names[i]) == 0) listed = true;
        }
        if (!listed) fail(tag + names[i] + " missing from the list");
        selectDetail(names[i]);
        settle();
        string why;
        if (!visible(names[i], why)) fail(tag + names[i] + " from the list: " + why);
        if (!p_mgr.GetPane(names[i]).IsFloating()) {
          for (size_t k = 0; k < names.size(); ++k) {
            wxAuiPaneInfo &other = p_mgr.GetPane(names[k]);
            if (k != i && other.IsOk() && other.IsShown() &&
                !other.IsFloating())
              fail(tag + names[k] + " open beside the selected " + names[i]);
          }
        }
      }
      note(tag + "list checked");
    }

    //  The viewer's share of the window.
    wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
    for (size_t i = 0; i < all.GetCount(); ++i) {
      if (all.Item(i).dock_direction == wxAUI_DOCK_CENTER) {
        note(tag + wxString::Format("viewer %d of %d px wide",
                                    all.Item(i).rect.width,
                                    GetClientSize().x).ToStdString());
      }
    }
  }

  //  Switching keeps the open panels: open two in stacked, visit the
  //  others, and check both are reachable (shown, or in the list).
  if (names.size() >= 2) {
    setPanelMode(PANELS_STACKED);
    settle();
    for (size_t i = 0; i < names.size(); ++i) {
      wxAuiPaneInfo &pane = p_mgr.GetPane(names[i]);
      if (pane.IsOk() && !pane.IsFloating()) pane.Show(i < 2);
    }
    updatePanes();
    for (int m = 0; m < 4; ++m) {
      setPanelMode(modes[m]);
      settle();
      for (size_t i = 0; i < 2; ++i) {
        wxAuiPaneInfo &pane = p_mgr.GetPane(names[i]);
        if (pane.IsFloating()) continue;
        if (modes[m] == PANELS_DETAIL) {
          if (p_detail != p_mgr.GetPane(names[0]).window &&
              p_detail != p_mgr.GetPane(names[1]).window)
            fail(string("[switch] detail shows neither of the two open panels"));
        } else if (modes[m] == PANELS_ACCORDION) {
          if (!paneWanted(pane)) fail("[switch] " + names[i] + " lost in accordion");
        } else if (!paneWanted(pane)) {
          fail(string("[switch] ") + names[i] + " lost in " + MODE_NAMES[modes[m]]);
        }
      }
    }
    note("[switch] open panels kept across layouts");
  }

  setPanelMode(PANELS_DETAIL, true);
  settle();
  note(string("reset layout -> ") + MODE_NAMES[p_panelMode]);
  if (p_panelMode != PANELS_DETAIL) fail("reset layout did not give list + detail");

  note(fails ? "RESULT FAILED " + std::to_string(fails) : string("RESULT ok"));
  fflush(out);
  fclose(out);
  if (getenv("ECCE_EXIT_AFTER_DUMP")) {
    _exit(fails ? 1 : 0);
  }
}


/**
 * ECCE_CLIP_AUDIT=<file> with ECCE_CLIP_BUILDER=1: in each panel layout open
 * every property panel and tool alone, and every choice of the radio boxes
 * in it, and report the clipped controls of the Builder window each time
 * (ewxWindowUtils::clipAuditReport).  Ends with a "DONE" line.
 *
 * One step per timer tick, so the window is laid out and painted between
 * the steps (a nested event loop inside one handler never paints).
 */
void Builder::runClipAudit()
{
  const char *path = getenv("ECCE_CLIP_AUDIT");
  if (!path || !p_calculation) return;
  typedef std::function<void()> Step;
  std::shared_ptr<std::deque<Step> > steps(new std::deque<Step>());
  vector<string> names;
  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end();
       ++it) {
    names.push_back((*it)->getName());
  }
  const PanelMode modes[] = { PANELS_CLASSIC, PANELS_STACKED,
                              PANELS_ACCORDION, PANELS_DETAIL };
  //  What is shown, so a report that does not match the screenshot is
  //  visible in the file.
  auto note = [this, path](const string& tag) {
    FILE *f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "NOTE\t%s\tmode %s;", tag.c_str(), MODE_NAMES[p_panelMode]);
    wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
    for (size_t i = 0; i < all.GetCount(); ++i)
      if (all.Item(i).IsShown())
        fprintf(f, " [%s %d,%d]", (const char*) all.Item(i).name.utf8_str(),
                all.Item(i).rect.width, all.Item(i).rect.height);
    fprintf(f, "\n");
    fclose(f);
  };
  for (int m = 0; m < 4; ++m) {
    const PanelMode mode = modes[m];
    const string tag = string(MODE_NAMES[mode]) + "-";
    steps->push_back([this, mode]() { setPanelMode(mode); });
    for (size_t i = 0; i < names.size(); ++i) {
      const string name = names[i];
      steps->push_back([this, name, mode]() {
        const int id = p_propertyMenu->FindItem(name);
        if (id == wxNOT_FOUND) return;
        wxAuiPaneInfoArray &now = p_mgr.GetAllPanes();
        for (size_t k = 0; k < now.GetCount(); ++k) {
          wxAuiPaneInfo &other = now.Item(k);
          if (dynamic_cast<PropertyPanel*>(other.window) &&
              other.name != name) {
            other.Show(false);
            p_tabHidden.erase(other.window);
          }
        }
        wxCommandEvent off(wxEVT_MENU, id);
        off.SetInt(0);
        OnPropertyMenuClick(off);
        wxCommandEvent on(wxEVT_MENU, id);
        on.SetInt(1);
        OnPropertyMenuClick(on);
        if (mode == PANELS_DETAIL) selectDetail(name);
      });
      steps->push_back([this, name, tag, steps, note]() {
        note(tag + name);
        ewxWindowUtils::clipAuditReport(this, tag + name);
        wxAuiPaneInfo &pane = p_mgr.GetPane(name);
        if (!pane.IsOk() || !pane.window) return;
        //  Every other choice of each radio box in the panel.
        vector<wxRadioBox*> boxes;
        vector<wxWindow*> todo(1, pane.window);
        while (!todo.empty()) {
          wxWindow *w = todo.back();
          todo.pop_back();
          if (wxRadioBox *rb = wxDynamicCast(w, wxRadioBox)) {
            boxes.push_back(rb);
            continue;
          }
          for (wxWindowList::compatibility_iterator n =
                   w->GetChildren().GetFirst(); n; n = n->GetNext())
            todo.push_back(n->GetData());
        }
        std::deque<Step> add;
        for (size_t b = 0; b < boxes.size(); ++b) {
          wxRadioBox *rb = boxes[b];
          const int keep = rb->GetSelection();
          auto choose = [rb](int sel) {
            rb->SetSelection(sel);
            wxCommandEvent ev(wxEVT_RADIOBOX, rb->GetId());
            ev.SetInt(sel);
            ev.SetEventObject(rb);
            rb->GetEventHandler()->ProcessEvent(ev);
          };
          for (int sel = 0; sel < (int)rb->GetCount(); ++sel) {
            if (sel == keep) continue;
            const string label = rb->GetString(sel).ToStdString();
            add.push_back([choose, sel]() { choose(sel); });
            add.push_back([this, tag, name, label]() {
              string clean;
              for (size_t c = 0; c < label.size(); ++c)
                if (label[c] != '&') clean += label[c];
              ewxWindowUtils::clipAuditReport(this, tag + name + "-" + clean);
            });
          }
          add.push_back([choose, keep]() { choose(keep); });
        }
        steps->insert(steps->begin(), add.begin(), add.end());
      });
    }
    for (int i = 0; i < p_toolCount; ++i) {
      steps->push_back([this, i, tag]() {
        wxMenuItem *item = p_toolMenu->FindItem(ID_TOOLMENU_ITEM + i);
        if (!item || !item->IsEnabled()) return;
        const wxString label = item->GetItemLabelText();
        if (label == NAME_TOOL_CONTEXT || label == NAME_TOOL_LOG) return;
        for (int k = 0; k < p_toolCount; ++k) {
          wxMenuItem *oi = p_toolMenu->FindItem(ID_TOOLMENU_ITEM + k);
          if (!oi || oi->GetItemLabelText() == label ||
              oi->GetItemLabelText() == NAME_TOOL_CONTEXT ||
              oi->GetItemLabelText() == NAME_TOOL_LOG) continue;
          wxAuiPaneInfo &other = p_mgr.GetPane(oi->GetItemLabelText());
          if (other.IsOk()) {
            other.Show(false);
            p_tabHidden.erase(other.window);
          }
        }
        wxCommandEvent on(wxEVT_MENU, ID_TOOLMENU_ITEM + i);
        on.SetInt(1);
        OnToolMenuClick(on);
        //  Reported by the step after.
        p_clipTag = tag + "tool-" + label.ToStdString();
      });
      steps->push_back([this]() {
        if (p_clipTag.empty()) return;
        ewxWindowUtils::clipAuditReport(this, p_clipTag);
        p_clipTag.clear();
      });
    }
  }
  steps->push_back([path]() {
    FILE *f = fopen(path, "a");
    if (f) { fprintf(f, "DONE\n"); fclose(f); }
  });
  wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
  timer->Bind(wxEVT_TIMER, [steps, timer](wxTimerEvent&) {
    if (steps->empty()) { timer->Stop(); return; }
    Step step = steps->front();
    steps->pop_front();
    step();
  });
  timer->Start(1200);
}
