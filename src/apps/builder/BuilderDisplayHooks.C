//  The Display panel (#881): construction, Render > Display Settings..., and
//  the scene-script hook "display <form>" that calls every control:
//    display open | info <name> | reset
//    display style <name> | scheme <name> | slider <sphscl|cylrad|sphrq|cylrq|opacity> <n>
//    display auto <sphrq|cylrq> <on|off> | background r g b | foreground r g b
//    display lobes r g b r g b | preset 0-3 | surface solid|mesh|contour|cloud
//    display dots <number>   (in the cloud)
//    display opacity <percent> | cell r g b | celllabels on|off
//    display atomlabels <0-6> | bondlabels|residuelabels|summary|axes on|off
//    display polyhedra on|off | polyhedra centres <El.. TM selection>
//    display polyhedra cutoffs <El=A ..>

#include <fstream>

#include <wx/aui/aui.h>

#include "dsm/IPropCalculation.H"
#include "viz/ForegroundCmd.H"
#include "viz/SGContainer.H"
#include "viz/CoordPolyhedra.H"
#include "wxviz/SGViewer.H"
#include "wxviz/SGContainerManager.H"
#include "util/EventDispatcher.H"
#include "util/Event.H"
#include "wxgui/ewxConfig.H"
#include "wxviz/SceneScript.H"
#include "wxviz/VizStyleChooser.H"
#include "wxviz/ViewerEvtHandler.H"

#include "Builder.H"
#include "tdat/PropVector.H"
#include "tdat/PropVecString.H"
#include "Cube.H"
#include "DisplayPanel.H"
#include "MoPanel.H"
#include "PropertyPanel.H"
#include "SurfaceStyle.H"

static const wxWindowID ID_DISPLAY_SETTINGS = wxNewId();
static const char *DISPLAY_PANE = "Display";

void Builder::createDisplayPanel()
{
  SurfaceStyle::applyCell();
  SurfaceStyle::applyPolyhedra();
  DisplayHost h;
  h.chooser = [this]() { return p_viewerEvtHandler->styleChooser(); };
  h.openCustomStyle = [this]() { p_viewerEvtHandler->openStyleChooser(); };
  h.menuAction = [this](int id, bool check, bool on) {
    wxCommandEvent ev(wxEVT_MENU, id);
    if (check) ev.SetInt(on ? 1 : 0);
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
  };
  h.checked = [this](int id) { return getToolState(id); };
  h.getBackground = [this](double rgb[3]) {
    SbColor c = getViewer().getBackgroundColor();
    for (int i = 0; i < 3; i++) rgb[i] = c[i];
  };
  h.getForeground = [this](double rgb[3]) {
    ForegroundCmd cmd("Foreground", getSG());
    rgb[0] = cmd.getParameter("red")->getDouble();
    rgb[1] = cmd.getParameter("green")->getDouble();
    rgb[2] = cmd.getParameter("blue")->getDouble();
  };
  h.setBackground = [this](double r, double g, double b) {
    p_viewerEvtHandler->setBackground(r, g, b);
  };
  h.setForeground = [this](double r, double g, double b) {
    ForegroundCmd cmd("Foreground", getSG());
    cmd.getParameter("red")->setDouble(r);
    cmd.getParameter("green")->setDouble(g);
    cmd.getParameter("blue")->setDouble(b);
    cmd.execute();
  };
  h.surfacesChanged = [this]() {
    if (getSG()) getSG()->touchLattice();
    if (!p_calculation) return;
    for (PropertyPanel *p :
         PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this)) {
      if (!p->IsShownOnScreen()) continue;
      if (MoPanel *mo = dynamic_cast<MoPanel*>(p)) mo->surfaceStyleChanged();
      else if (Cube *cube = dynamic_cast<Cube*>(p)) cube->surfaceStyleChanged();
    }
  };
  h.resetAll = [this]() {
    ewxConfig::getConfig("vizstyles.ini")->DeleteEntry("Ball And Stick");
    p_viewerEvtHandler->doStyleChange("Ball And Stick");
    p_viewerEvtHandler->setBackground(1, 1, 1);
  };
  // Every Builder and Viewer tab, this one included, redraws (eventMCB).
  h.polyhedraChanged = [](bool valid) {
    ecce::EventDispatcher::getDispatcher().publish(
        ecce::Event("PolyhedraChanged", valid ? "valid" : "unread"));
  };
  h.polyhedraReport = [this]() -> std::string {
    if (!getSG()) return "count 0 faces 0 edges 0";
    CoordPolyhedra::Drawn d = getSG()->polyhedraDrawn();
    return "count " + std::to_string(d.count) + " faces " +
           std::to_string(d.faces) + " edges " + std::to_string(d.edges);
  };
  p_displayPanel = new DisplayPanel(this, h);
  // Polyhedra kept on from the last session need the blend now.
  applyPolyhedraTransparency();
  wxAuiPaneInfo info;
  info.Name(DISPLAY_PANE).Caption("Display").CaptionVisible(true).Right()
      .Layer(2).Resizable(true).CloseButton(true).Floatable(true)
      .MinSize(wxSize(260, 200)).BestSize(wxSize(320, 640)).Show(false);
  p_mgr.AddPane(p_displayPanel, info);

  p_renderMenu->Append(ID_DISPLAY_SETTINGS, _("Display Settings..."), _T(""),
                       wxITEM_NORMAL);
  Bind(wxEVT_MENU, [this](wxCommandEvent&) { showDisplayPanel(); },
       ID_DISPLAY_SETTINGS);

  // Polyhedra are a way of drawing the structure, so Render > Style offers
  // them too, not only the Display Settings section.
  wxMenuItem *styleItem = p_renderMenu->FindItem(ViewerEvtHandler::ID_STYLE);
  if (wxMenu *style = styleItem ? styleItem->GetSubMenu() : 0) {
    const wxWindowID idShow = wxWindow::NewControlId();
    const wxWindowID idSettings = wxWindow::NewControlId();
    style->AppendSeparator();
    style->AppendCheckItem(idShow, _("Coordination Polyhedra"),
        _("Draw the convex hull of the atoms around each centre atom"));
    style->Append(idSettings, _("Coordination Polyhedra Settings..."),
        _("Centres and cut-offs, in Display Settings"));
    Bind(wxEVT_MENU, [](wxCommandEvent& e) {
      bool show;
      std::string centres, cutoffs;
      SurfaceStyle::polyhedra(show, centres, cutoffs);
      SurfaceStyle::setPolyhedra(!show, centres, cutoffs);
      ecce::EventDispatcher::getDispatcher().publish(
          ecce::Event("PolyhedraChanged", "valid"));
    }, idShow);
    Bind(wxEVT_UPDATE_UI, [](wxUpdateUIEvent& e) {
      e.Check(CoordPolyhedra::settings().show);
    }, idShow);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
      showDisplayPanel();
      p_displayPanel->showPolyhedra();
    }, idSettings);
  }
}

void Builder::refreshSelectionPolyhedra()
{
  if (getSG() && CoordPolyhedra::settings().show && CoordPolyhedra::usesSelection())
    getSG()->updatePolyhedra();
}

void Builder::polyhedraSettingsChanged(bool clearUnread)
{
  if (p_displayPanel) p_displayPanel->syncPolyhedra(clearUnread);
  // Every structure open in this Builder, not only the one on screen: a
  // context switch shows another scene graph without rebuilding it.
  if (p_sgMgr) p_sgMgr->updatePolyhedra();
  applyPolyhedraTransparency();
}

// The viewer's default request, SCREEN_DOOR, is depth-peeled blending in a
// Coin build on hardware GL. Where it cannot peel (software GL, no alpha, a
// slow scene) the render area would stipple, which leaves the far faces of
// a polyhedron invisible, and the orbital panels ask for additive blending
// as they close, which washes them out; with polyhedra shown the render
// area blends instead. Off again (Reset), the panels' requests apply as
// they were.
void Builder::applyPolyhedraTransparency()
{
  // The lattice planes of this structure are see-through as well (#992).
  const bool on = CoordPolyhedra::settings().show ||
                  (getSG() && getSG()->latticePlanes()->polygons() > 0);
  getViewer().setBlendInsteadOfStipple(on);
  // The scene script's own capture viewer draws the same scene graph.
  if (p_sceneViewer) p_sceneViewer->setBlendInsteadOfStipple(on);
}

void Builder::showDisplayPanel()
{
  if (!p_displayPanel) return;
  p_displayPanel->refresh();
  p_mgr.GetPane(DISPLAY_PANE).Show(true);
  p_mgr.Update();
}

bool Builder::displayCommand(SceneScript& s, const vector<string>& w,
                             const string& outdir)
{
  if (!p_displayPanel) return s.fail("display: no panel");
  if (w.size() < 2) return s.fail("display: form missing");
  if (w[1] == "open") {
    showDisplayPanel();
  } else if (w[1] == "info" && w.size() == 3) {
    showDisplayPanel();
    std::ofstream(outdir + "/" + w[2] + ".txt") << p_displayPanel->info();
  } else {
    string err;
    vector<string> rest(w.begin() + 1, w.end());
    if (!p_displayPanel->script(rest, err)) return s.fail(err);
  }
  return true;
}
