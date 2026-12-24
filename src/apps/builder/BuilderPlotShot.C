//  Scene-script command that pictures one property panel (the plots, #214),
//  so the look of every plot can be compared before and after a change
//  without synthetic input.  Used through ECCE_VIEWER_SCENE by
//  tests/plots/capture.py.

#include <cmath>
#include <wx/stopwatch.h>
#include <wx/aui/aui.h>
#include <wx/app.h>
#include <wx/bitmap.h>
#include <wx/dcmemory.h>
#include <wx/dcscreen.h>
#include <wx/image.h>
#include <wx/utils.h>
#include <functional>
#include "wxgui/ewxGrid.H"
#include "wxgui/TreeListCtrl.H"

#include "tdat/PropVector.H"
#include "tdat/PropVecString.H"
#include "dsm/IPropCalculation.H"

#include "util/Event.H"
#include "util/EventDispatcher.H"
#include "viz/AtomLabelsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxviz/SceneScript.H"

#include "Builder.H"
#include "PropertyPanel.H"
#include "MoPanel.H"
#include "DensityFragments.H"
#include "DensityMapPanel.H"
#include "DensityProfilePanel.H"
#include "OpdosPanel.H"
#include "XYPlotCanvas.H"


namespace {

void settle(int ms)
{
  wxLongLong end = wxGetLocalTimeMillis() + ms;
  do {
    wxTheApp->Yield(true);
    wxMilliSleep(2);
  } while (wxGetLocalTimeMillis() < end);
}

void dump(wxWindow *w, int depth)
{
  fprintf(stderr, "PLOTSHOT:   %*s%s %dx%d at %d,%d%s\n", depth * 2, "",
          (const char *)wxString(w->GetClassInfo()->GetClassName()).mb_str(),
          w->GetSize().x, w->GetSize().y, w->GetPosition().x,
          w->GetPosition().y, w->IsShown() ? "" : " hidden");
  if (depth < 4)
    for (wxWindow *c : w->GetChildren()) dump(c, depth + 1);
}

//  One line per plot canvas in the window, for tests: the axes and, per
//  curve, its name, size, last point and mean of y.
void reportPlots(wxWindow *w, const string& name)
{
  if (XYPlotCanvas *p = dynamic_cast<XYPlotCanvas*>(w)) {
    fprintf(stderr, "PLOTSHOT-PLOT %s title='%s' x='%s' y='%s' curves=%d\n",
            name.c_str(), (const char*)p->title().utf8_str(),
            (const char*)p->xAxisLabel().utf8_str(),
            (const char*)p->yAxisLabel().utf8_str(), p->curveCount());
    for (int c = 0; c < p->curveCount(); c++) {
      const int n = p->pointCount(c);
      double mean = 0;
      for (int i = 0; i < n; i++) mean += p->yAt(c, i);
      if (n) mean /= n;
      fprintf(stderr, "PLOTSHOT-CURVE %s %d name='%s' n=%d lastx=%.9g "
              "lasty=%.9g meany=%.9g\n", name.c_str(), c,
              (const char*)p->curveName(c).utf8_str(), n,
              n ? p->xAt(c, n - 1) : 0.0, n ? p->yAt(c, n - 1) : 0.0, mean);
    }
  }
  for (wxWindow *c : w->GetChildren()) reportPlots(c, name);
}

//  ECCE_PLOTSHOT_ZOOM=<notches>: wheel notches of zoom-out (negative: in)
//  on every plot before the picture, then the view range it settled on.
void zoomPlots(wxWindow *w, double notches, const string& name)
{
  if (XYPlotCanvas *p = dynamic_cast<XYPlotCanvas*>(w)) {
    p->zoomBy(std::pow(0.8, -notches));
    p->Refresh();
    p->Update();
    double x0, x1, y0, y1;
    p->viewRange(&x0, &x1, &y0, &y1);
    fprintf(stderr, "PLOTSHOT-VIEW %s x=[%.6g, %.6g] y=[%.6g, %.6g]\n",
            name.c_str(), x0, x1, y0, y1);
  }
  for (wxWindow *c : w->GetChildren()) zoomPlots(c, notches, name);
}

}  // namespace


bool Builder::plotShotCommand(SceneScript& s, const vector<string>& w,
                              const string& outdir)
{
  if (w.size() < 5)
    return s.fail("plotshot <name> <width> <height> <panel name>");
  string panel;
  for (size_t i = 4; i < w.size(); i++) panel += (i > 4 ? " " : "") + w[i];
  //  "MOs:plot" / "MOs:plotsym": the MO panel's energy-level plots rather
  //  than its table.
  string mode;
  const size_t colon = panel.find(':');
  if (colon != string::npos) {
    mode = panel.substr(colon + 1);
    panel = panel.substr(0, colon);
  }
  //  "docked": leave the pane where the layout put it, at its default size.
  bool docked = false;
  if (mode.compare(0, 6, "docked") == 0) {
    docked = true;
    mode = mode.substr(6);
  }
  const int width = atoi(w[2].c_str()), height = atoi(w[3].c_str());

  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }

  wxAuiPaneInfo &pane = p_mgr.GetPane(wxString(panel));
  if (!pane.IsOk()) return s.fail("plotshot: no panel named '" + panel + "'");
  pane.Show(true);
  for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
    wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
    if (item != 0 && item->GetItemLabelText() == panel) item->Check(true);
  }
  //  As a click on the list does: the panel becomes the detail pane.
  if (docked && p_panelMode == PANELS_DETAIL) selectDetail(panel);
  updatePanes(true);
  if (!mode.empty()) {
    MoPanel *mo = 0;
    set<PropertyPanel*> panels =
        PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
    for (set<PropertyPanel*>::iterator it = panels.begin();
         it != panels.end() && !mo; ++it)
      mo = dynamic_cast<MoPanel*>(*it);
    if (!mo) return s.fail("plotshot: no MO panel for '" + mode + "'");
    mo->ensureInitialized();
    if ((mode == "loctable" || mode == "locsort") &&
        !mo->selectFieldType("Localised MO"))
      return s.fail("plotshot: no Localised MO for this calculation");
    if (mode == "locsort" && !mo->sortByHeading("Bond type", true))
      return s.fail("plotshot: no Bond type column to sort");
    if (mode == "spin" && !mo->selectFieldType("Spin Density"))
      return s.fail("plotshot: no Spin Density for this calculation");
    //  "spinpaint": the atom colours before, with Show on structure on, and
    //  after turning it off again (#616).
    if (mode == "spinpaint") {
      if (!mo->selectFieldType("Spin Density"))
        return s.fail("plotshot: no Spin Density for this calculation");
      for (int step = 0; step < 3; step++) {
        if (step) mo->paintSpin(step == 1);
        fprintf(stderr, "PLOTSHOT-SPINCOLOURS %s %s\n", w[1].c_str(),
                step == 0 ? "before" : step == 1 ? "on" : "off");
        for (const string& r : mo->atomColourRows())
          fprintf(stderr, "PLOTSHOT-SPINCOLOUR %s\n", r.c_str());
        settle(300);
      }
    }
    wxCommandEvent ev(wxEVT_MENU, mode == "plotsym" ? MoPanel::PLOTSYM
                                 : mode == "plot" ? MoPanel::PLOT
                                                  : MoPanel::TABLE);
    mo->GetEventHandler()->ProcessEvent(ev);
  }
  //  ECCE_PLOTSHOT_POS="x,y" moves the floating panel clear of the
  //  Builder's own windows, which a screen blit would otherwise include.
  int px = 20, py = 20;
  if (const char *pos = getenv("ECCE_PLOTSHOT_POS")) sscanf(pos, "%d,%d", &px, &py);
  if (docked) {
    settle(1500);
  } else {
  pane.Float().FloatingPosition(wxPoint(px, py))
      .BestSize(wxSize(width, height)).MinSize(wxSize(100, 100))
      .FloatingSize(wxSize(width, height + 40));
  p_mgr.Update();
  settle(800);
  if (pane.frame) {
    pane.frame->SetClientSize(wxSize(width, height));
    pane.frame->Layout();
  }
  pane.window->SetSize(wxSize(width, height));
  pane.window->Layout();
  settle(800);
  }
  pane.window->Refresh();
  pane.window->Update();
  settle(1500);

  if (const char *z = getenv("ECCE_PLOTSHOT_ZOOM")) {
    zoomPlots(pane.window, atof(z), w[1]);
    settle(800);
  }
  if (getenv("ECCE_PLOTSHOT_DUMP")) dump(pane.window, 0);
  reportPlots(pane.window, w[1]);
  if (docked) {
    //  Where the layout put every shown pane, for the column-height checks.
    wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
    fprintf(stderr, "PLOTSHOT-PANES %s client %dx%d\n", w[1].c_str(),
            GetClientSize().x, GetClientSize().y);
    for (size_t i = 0; i < all.GetCount(); ++i) {
      const wxAuiPaneInfo &p = all.Item(i);
      if (!p.IsShown() || p.IsToolbar() || p.IsFloating() || !p.window) continue;
      fprintf(stderr, "PLOTSHOT-PANE %s x=%d y=%d w=%d h=%d min=%d prop=%d\n",
              (const char*)p.name.utf8_str(), p.rect.x, p.rect.y, p.rect.width,
              p.rect.height, p.min_size.y, p.dock_proportion);
    }
  }
  if (MoPanel *mo = dynamic_cast<MoPanel*>(pane.window)) {
    const string st = mo->tableState();
    fprintf(stderr, "PLOTSHOT-MOTABLE %s\n%s", w[1].c_str(), st.c_str());
  }
  const wxRect r = pane.window->GetScreenRect();
  fprintf(stderr, "PLOTSHOT: asked %dx%d, window %dx%d, frame %dx%d\n", width,
          height, pane.window->GetSize().x, pane.window->GetSize().y,
          pane.frame ? pane.frame->GetSize().x : -1,
          pane.frame ? pane.frame->GetSize().y : -1);
  wxBitmap bmp(r.width, r.height);
  {
    wxMemoryDC mdc(bmp);
    wxScreenDC screen;
    mdc.Blit(0, 0, r.width, r.height, &screen, r.x, r.y);
  }
  if (!bmp.SaveFile(wxString(outdir + "/" + w[1] + ".png"), wxBITMAP_TYPE_PNG))
    return s.fail("plotshot: cannot write " + w[1] + ".png");
  if (!docked) pane.Dock();
  if (!(docked && p_panelMode == PANELS_DETAIL)) pane.Hide();   // the next detail replaces it
  p_mgr.Update();
  settle(300);
  fprintf(stderr, "PLOTSHOT: %s %dx%d\n", w[1].c_str(), r.width, r.height);
  return true;
}


//  Scene commands for the Density Map panel (#215); each GUI action has one:
//    densitymap <name> <w> <h> <orbital|0|sumN> <alpha|beta> <plane 0-3> [a b c]
//    dmfill on|off        the Fill tick (colour between the contours)
//    dm3d on|off          the "Show each orbital in 3-D" tick
//    dmshow 0|1|2         the Show choice: total density, one orbital, the sum
//    dmstep N...          the MO number stepped to each N without a pause
//    dmspin alpha|beta    the spin choice
//    dmpoint              the panels rebuilt as for another scan or IRC point
//    dmdiff [NAME ...]    density minus the named calculations of this folder (none: plain)
//    dmpick A B [C]       atoms picked in the 3-D view (1-based)
//    dmoffset X [drag]    the offset slider, A
//    dmview rx ry rz ux uy uz | dmviewcurrent     "Use this view"
//    dmfollow N           select MO N in the MOs panel
//    dmcsv <name> | dmpng <name> <w> <h> | dmzoom F U V|@N | dmzoomreset | dmreset | dmstate | dmhide | dmclose | dmopen | dmlayout W | dmplane N | dmperp
bool Builder::densityMapCommand(SceneScript& s, const vector<string>& w,
                                const string& outdir)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane("Density Map");
  if (!pane.IsOk()) return s.fail(w[0] + ": no Density Map panel");
  if (w[0] == "dmhide") {
    //  As the menu's untick does; a ticked entry would bring the pane back.
    for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
      wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
      if (item != 0 && item->GetItemLabelText() == "Density Map") item->Check(false);
    }
    pane.Hide();
    updatePanes(true);
    return true;
  }
  if (!pane.IsShown() && w[0] != "dmstate") {
    pane.Show(true);
    for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
      wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
      if (item != 0 && item->GetItemLabelText() == "Density Map") item->Check(true);
    }
    updatePanes(true);
  }
  DensityMapPanel *dm = 0;
  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin();
       it != panels.end() && !dm; ++it)
    dm = dynamic_cast<DensityMapPanel*>(*it);
  if (!dm) return s.fail(w[0] + ": no Density Map panel for this calculation");
  dm->ensureInitialized();
  const std::string& cmd = w[0];
  bool ok = true;
  if (cmd == "densitymap") {
    if (w.size() < 7)
      return s.fail("densitymap <name> <w> <h> <orbital|0|sumN> <alpha|beta> "
                    "<plane 0-3> [a b c]");
    const bool sum = w[4].compare(0, 3, "sum") == 0;
    const int orbital = atoi(w[4].c_str() + (sum ? 3 : 0));
    const int a = w.size() > 7 ? atoi(w[7].c_str()) : 0;
    const int b = w.size() > 8 ? atoi(w[8].c_str()) : 0;
    const int c = w.size() > 9 ? atoi(w[9].c_str()) : 0;
    if (!dm->setView(orbital, w[5] == "beta", atoi(w[6].c_str()), a, b, c, sum))
      return s.fail("densitymap: the plane or orbital was refused");
    if (!dm->savePng(wxString(outdir + "/" + w[1] + ".png"), atoi(w[2].c_str()),
                     atoi(w[3].c_str())))
      return s.fail("densitymap: cannot write " + w[1] + ".png");
  } else if (cmd == "dmfill" && w.size() == 2) {
    dm->setFill(w[1] == "on" || w[1] == "1");
  } else if (cmd == "dm3d" && w.size() == 2) {
    dm->setDraw3D(w[1] == "on" || w[1] == "1");
  } else if (cmd == "dmshow" && w.size() == 2) {
    dm->pickShow(atoi(w[1].c_str()));
  } else if (cmd == "dmstep" && w.size() >= 2) {
    for (size_t i = 1; i < w.size(); i++) dm->stepMo(atoi(w[i].c_str()));
  } else if (cmd == "dmspin" && w.size() == 2) {
    dm->pickSpin(w[1] == "beta");
  } else if (cmd == "dmpoint") {
    for (PropertyPanel *p : panels) {
      if (MoPanel *mo = dynamic_cast<MoPanel*>(p)) mo->orbitalPointChanged();
      else if (p == dm) dm->orbitalPointChanged();
    }
  } else if (cmd == "dmdiff") {
    vector<string> names(w.begin() + 1, w.end()), urls;
    string why;
    ok = DensityFragments::resolve(p_calculation, names, urls, why) &&
         dm->setFragments(urls, why);
    if (!ok) fprintf(stderr, "dmdiff: %s\n", why.c_str());
  } else if (cmd == "dmpick" && w.size() >= 3) {
    vector<int> atoms;
    for (size_t i = 1; i < w.size(); i++) atoms.push_back(atoi(w[i].c_str()));
    ok = dm->pickAtoms(atoms);
  } else if (cmd == "dmoffset" && w.size() >= 2) {
    ok = dm->setOffset(atof(w[1].c_str()), w.size() > 2 && w[2] == "drag");
  } else if (cmd == "dmview" && w.size() == 7) {
    const double r[3] = { atof(w[1].c_str()), atof(w[2].c_str()), atof(w[3].c_str()) };
    const double u[3] = { atof(w[4].c_str()), atof(w[5].c_str()), atof(w[6].c_str()) };
    ok = dm->useView(r, u);
  } else if (cmd == "dmviewcurrent") {
    ok = dm->useCurrentView();
  } else if (cmd == "dmfollow" && w.size() >= 2) {
    set<PropertyPanel*> all =
        PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
    ok = false;
    for (set<PropertyPanel*>::iterator it = all.begin(); it != all.end(); ++it)
      if (MoPanel *mo = dynamic_cast<MoPanel*>(*it))
        ok = mo->selectRowForMo(atoi(w[1].c_str()));
  } else if (cmd == "dmcsv" && w.size() == 2) {
    ok = dm->exportCsv(wxString(outdir + "/" + w[1] + ".csv"));
  } else if (cmd == "dmpng" && w.size() == 4) {
    ok = dm->savePng(wxString(outdir + "/" + w[1] + ".png"), atoi(w[2].c_str()),
                     atoi(w[3].c_str()));
  } else if (cmd == "dmlayout" && w.size() == 2) {
    //  Each control's rectangle at that panel width; clipped ones fail.
    const std::string report = dm->layoutReport(atoi(w[1].c_str()));
    fprintf(stderr, "DENSITYMAP layout\n%s", report.c_str());
    ok = report.find("layout ok") != std::string::npos;
  } else if (cmd == "dmopen") {
    dm->Show(true);
  } else if (cmd == "dmplane" && w.size() == 2) {
    //  The plane radio box, as a click on entry N does.
    ok = dm->choosePlane(atoi(w[1].c_str()));
  } else if (cmd == "dmperp") {
    //  The "Show the perpendicular plane" button; refused when it is not offered.
    ok = dm->showPerpendicular();
  } else if (cmd == "dmcollapse" && w.size() == 2) {
    //  The "Hide/Show plane controls" button: 1 = collapsed.
    dm->setPlaneControlsOpen(w[1] == "0");
  } else if ((cmd == "dmzoom" || cmd == "dmwheel") && w.size() >= 3) {
    //  dmzoom F U V (plane coordinates, A) | dmzoom F @N (atom N, 1-based);
    //  dmwheel: as the mouse wheel, a coarse grid until dmrefine
    //  (what the panel's timer does when the zooming rests).
    double u = 0, v = 0;
    if (w[2][0] == '@') ok = dm->atomPoint(atoi(w[2].c_str() + 1), u, v);
    else if (w.size() >= 4) { u = atof(w[2].c_str()); v = atof(w[3].c_str()); }
    else ok = false;
    ok = ok && dm->zoomAt(u, v, atof(w[1].c_str()), cmd == "dmwheel");
  } else if ((cmd == "dmpan" || cmd == "dmdrag") && w.size() == 3) {
    //  dmpan DU DV (A); dmdrag: as a right-drag, a coarse grid until dmrefine.
    ok = dm->panBy(atof(w[1].c_str()), atof(w[2].c_str()), cmd == "dmdrag");
  } else if (cmd == "dmrefine") {
    dm->refineZoom();
  } else if (cmd == "dmreset" || cmd == "dmresetoffset") {
    //  The one Reset button: whole plane, offset 0.
    dm->resetAll();
  } else if (cmd == "dmzoomreset") {
    dm->resetZoom();
  } else if (cmd == "dmclose") {
    //  What setDetail does to a panel another one replaces.
    dm->Show(false);
  } else if (cmd != "dmstate") {
    return s.fail("unknown density map command: " + cmd);
  }
  if (!ok) return s.fail(cmd + ": refused");
  const std::string st = dm->state();
  fprintf(stderr, "DENSITYMAP: %s\n%s", cmd.c_str(), st.c_str());
  return true;
}


bool Builder::selectOverlayCommand(SceneScript& s, const vector<string>& w)
{
  string err;
  return selectOverlay(w, err) || s.fail(err);
}


//  Shared by the scene script and the Builder script that Viewer tabs run.
bool Builder::selectOverlay(const vector<string>& w, string& err)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag) { err = "selectoverlay: no structure"; return false; }
  vector<int> atoms;
  if (!scriptAtoms(w, 1, atoms)) { err = "selectoverlay: no such atom"; return false; }
  frag->m_bondHighLight.clear();
  frag->m_atomHighLight = atoms;
  publishSelection();
  updateSelectionText();
  fprintf(stderr, "SELOVERLAY: %zu [%s]\n", frag->m_atomHighLight.size(),
          p_viewer->getLLeftText().c_str());
  return true;
}


//  atomnumbers N [panel name]: atom N (from 1) selected, every atom labelled
//  with element and number; reports the status line, N's label and, with a
//  panel, the rows of its first table that start with N.
bool Builder::atomNumbersCommand(SceneScript& s, const vector<string>& w)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  const int n = w.size() > 1 ? atoi(w[1].c_str()) : 0;
  if (!frag || n < 1 || n > (int)frag->numAtoms()) return s.fail("atomnumbers: no such atom");
  frag->m_bondHighLight.clear();
  frag->m_atomHighLight.assign(1, n - 1);
  updateSelectionText();
  const string status = p_viewer->getLLeftText();
  frag->m_atomHighLight.clear();
  publishSelection();
  AtomLabelsCmd labels("AtomLabel", getSG());
  labels.getParameter("type")->setInteger(AtomLabelsCmd::ELEMENT);
  labels.execute();
  fprintf(stderr, "ATOMNUMBERS: %d status=[%s] label=[%s]\n", n, status.c_str(),
          frag->atomRef(n - 1)->displayLabel().c_str());
  if (w.size() > 2) {
    string panel;
    for (size_t i = 2; i < w.size(); i++) panel += (i > 2 ? " " : "") + w[i];
    wxAuiPaneInfo &pane = p_mgr.GetPane(wxString(panel));
    if (!pane.IsOk()) return s.fail("atomnumbers: no panel named '" + panel + "'");
    pane.Show(true);
    updatePanes(true);
    settle(1500);
    //  The charge panels list atoms in a tree list (atom number in column
    //  1, element in 2) and the others in a grid (number in column 0).
    std::function<wxWindow*(wxWindow*)> find = [&find](wxWindow *win) -> wxWindow* {
      if (dynamic_cast<ewxTreeListCtrl*>(win) || dynamic_cast<ewxGrid*>(win)) return win;
      for (wxWindow *c : win->GetChildren())
        if (wxWindow *f = find(c)) return f;
      return 0;
    };
    wxWindow *table = pane.window ? find(pane.window) : 0;
    if (!table) return s.fail("atomnumbers: no table in " + panel);
    const wxString first = wxString::Format("%d", n);
    if (ewxTreeListCtrl *tl = dynamic_cast<ewxTreeListCtrl*>(table)) {
      wxTreeItemIdValue cookie;
      for (wxTreeItemId it = tl->GetFirstChild(tl->GetRootItem(), cookie); it.IsOk();
           it = tl->GetNextChild(tl->GetRootItem(), cookie))
        if (tl->GetItemText(it, 1) == first)
          fprintf(stderr, "ATOMNUMBERS: table %s row [%s] [%s]\n", panel.c_str(),
                  tl->GetItemText(it, 1).utf8_str().data(), tl->GetItemText(it, 2).utf8_str().data());
    } else {
      ewxGrid *grid = static_cast<ewxGrid*>(table);
      for (int r = 0; r < grid->GetNumberRows(); r++)
        if (grid->GetCellValue(r, 0) == first)
          fprintf(stderr, "ATOMNUMBERS: table %s row [%s] [%s]\n", panel.c_str(),
                  grid->GetCellValue(r, 0).utf8_str().data(), grid->GetCellValue(r, 1).utf8_str().data());
    }
  }
  return true;
}


//  Scene commands for the Density Profile panel; each GUI action has one:
//    dpopen | dpclose
//    dpmode line|atom
//    dpselect A [B] (viewer selection + event) | dppick A [B] | dpatoms A B | dpmargin ANGSTROM | dpcentre N     (atoms 1-based as labelled)
//    dpquantity density|psi2|psi|plane (line) or radial|avg (atom)
//    dpcylinder ANGSTROM    plane integral only within this radius of the line (0: whole plane)
//    dpshow all|totalselected|selected|total
//    dpmo N,N,...|none    exactly these orbitals ticked
//    dpspin alpha|beta|both | dpunit A|bohr | dpcombine 0|1 | dpclip 0|1
//    dpxaxis linear|sqrt|log (atom) | dpyaxis linear|log|sqrt
//    dpshift ANGSTROM [in|out] (line) | dpzoom whole|fit|in|out | dpmore 0|1
//    dplayout W    visible controls and rectangles at panel width W (fails if clipped)
//    dpfollow N [beta]    what a click on an MO Diagram level does
//    dpcancelafter MS    press Cancel in the next command's progress dialog
//    dpdiff [NAME ...]    density minus the named calculations of this folder (none: plain)
//    dpcsv <name> | dppng <name> <w> <h> | dpstate
bool Builder::densityProfileCommand(SceneScript& s, const vector<string>& w,
                                    const string& outdir)
{
  //  How long the GUI thread is held: opening the panel and its init, then
  //  the command itself (the curves come from a worker, waited for after).
  wxStopWatch clock;
  static long cancelAfterMs = -1;
  wxAuiPaneInfo &pane = p_mgr.GetPane("Density Profile");
  if (!pane.IsOk()) return s.fail(w[0] + ": no Density Profile panel");
  if (w[0] == "dpclose") {
    pane.Hide();
    updatePanes(true);
    return true;
  }
  if (!pane.IsShown()) {
    pane.Show(true);
    for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
      wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
      if (item != 0 && item->GetItemLabelText() == "Density Profile") item->Check(true);
    }
    updatePanes(true);
  }
  DensityProfilePanel *dp = 0;
  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin();
       it != panels.end() && !dp; ++it)
    dp = dynamic_cast<DensityProfilePanel*>(*it);
  if (!dp) return s.fail(w[0] + ": no Density Profile panel for this calculation");
  dp->ensureInitialized();
  const long initMs = clock.Time();
  dp->waitForCompute();
  clock.Start();
  const std::string& cmd = w[0];
  bool ok = true;
  if (cmd == "dpmode" && w.size() == 2) {
    ok = dp->setMode(w[1] == "atom");
  } else if (cmd == "dpatoms" && w.size() == 3) {
    ok = dp->setAtoms(atoi(w[1].c_str()), atoi(w[2].c_str()));
  } else if (cmd == "dpselect" && w.size() >= 2) {
    //  The viewer's selection set to these atoms and announced as a click does.
    SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
    if (!frag) return s.fail("dpselect: no structure");
    vector<int> atoms;
    if (!scriptAtoms(w, 1, atoms)) return s.fail("dpselect: no such atom");
    frag->m_atomHighLight = atoms;
    publishSelection();
  } else if (cmd == "dppick" && w.size() >= 2) {
    vector<int> atoms;
    for (size_t i = 1; i < w.size(); i++) atoms.push_back(atoi(w[i].c_str()));
    ok = dp->pickAtoms(atoms);
  } else if (cmd == "dpmargin" && w.size() == 2) {
    ok = dp->setMargin(atof(w[1].c_str()));
  } else if (cmd == "dpcentre" && w.size() == 2) {
    ok = dp->setCentre(atoi(w[1].c_str()));
  } else if (cmd == "dpquantity" && w.size() == 2) {
    ok = dp->setQuantity(w[1]);
  } else if (cmd == "dpshow" && w.size() == 2) {
    ok = dp->setShow(w[1]);
  } else if (cmd == "dpmo" && w.size() == 2) {
    vector<int> mos;
    if (w[1] != "none") {
      size_t at = 0;
      while (at < w[1].size()) {
        mos.push_back(atoi(w[1].c_str() + at));
        const size_t comma = w[1].find(',', at);
        if (comma == string::npos) break;
        at = comma + 1;
      }
    }
    ok = dp->setOrbitals(mos);
  } else if (cmd == "dpspin" && w.size() == 2) {
    ok = dp->setSpin(w[1]);
  } else if (cmd == "dpunit" && w.size() == 2) {
    ok = dp->setBohr(w[1] == "bohr");
  } else if (cmd == "dpcombine" && w.size() == 2) {
    ok = dp->setCombine(w[1] != "0");
  } else if (cmd == "dpclip" && w.size() == 2) {
    ok = dp->setClip(w[1] != "0");
  } else if (cmd == "dpxaxis" && w.size() == 2) {
    ok = dp->setXAxis(w[1]);
  } else if (cmd == "dpyaxis" && w.size() == 2) {
    ok = dp->setYAxis(w[1]);
  } else if (cmd == "dpcylinder" && w.size() == 2) {
    ok = dp->setCylinder(atof(w[1].c_str()));
  } else if (cmd == "dpshift" && w.size() >= 2) {
    ok = dp->setShift(atof(w[1].c_str()), w.size() < 3 || w[2] != "in");
  } else if (cmd == "dpzoom" && w.size() == 2) {
    ok = dp->zoom(w[1]);
  } else if (cmd == "dpmark" && w.size() >= 2) {
    //  dpmark CURVE INDEX: as a click on that point; dpmark off removes the marker.
    if (w[1] == "off") { dp->clearMarker(); ok = true; }
    else ok = w.size() == 3 && dp->markPoint(atoi(w[1].c_str()), atoi(w[2].c_str()));
  } else if (cmd == "dplayout" && w.size() == 2) {
    //  The visible controls at that panel width (Options folded or open).
    const std::string report = dp->layoutReport(atoi(w[1].c_str()));
    fprintf(stderr, "DENSITYPROFILE layout\n%s", report.c_str());
    ok = report.find("layout ok") != std::string::npos;
  } else if (cmd == "dpmore" && w.size() == 2) {
    ok = dp->setMoreOpen(w[1] != "0");
  } else if (cmd == "dpfollow" && w.size() >= 2) {
    dp->followMo(atoi(w[1].c_str()), w.size() > 2 && w[2] == "beta");
  } else if (cmd == "dpdiff") {
    vector<string> names(w.begin() + 1, w.end()), urls;
    string why;
    ok = DensityFragments::resolve(p_calculation, names, urls, why) &&
         dp->setFragments(urls, why);
    if (!ok) fprintf(stderr, "dpdiff: %s\n", why.c_str());
  } else if (cmd == "dpcsv" && w.size() == 2) {
    ok = dp->exportCsv(wxString(outdir + "/" + w[1] + ".csv"));
  } else if (cmd == "dppng" && w.size() == 4) {
    ok = dp->savePng(wxString(outdir + "/" + w[1] + ".png"), atoi(w[2].c_str()),
                     atoi(w[3].c_str()));
  } else if (cmd == "dpcancelafter" && w.size() == 2) {
    cancelAfterMs = atol(w[1].c_str());       // Cancel in the next command's dialog
  } else if (cmd != "dpopen" && cmd != "dpstate") {
    return s.fail("unknown density profile command: " + cmd);
  }
  const long blockMs = clock.Time();
  if (!ok) return s.fail(cmd + ": refused");
  if (cmd != "dpcancelafter") {
    dp->waitForCompute(cancelAfterMs);
    cancelAfterMs = -1;
  }
  fprintf(stderr, "DENSITYPROFILE-BLOCK: %s init %ld ms, command %ld ms\n", cmd.c_str(),
          initMs, blockMs);
  fprintf(stderr, "DENSITYPROFILE: %s\n%s", cmd.c_str(), dp->state().c_str());
  return true;
}


//  Scene commands for the Density of States (OPDOS) panel (#171):
//    opdosopen | opdosatoms "A" "B" | opdosselect A|B A1 A2 ... (viewer selection, then Use selection)
//    opdoswidth EV | opdossticks 0|1 | opdosoccupied 0|1 | opdosint 0|1
//    opdosshape gaussian|lorentzian | opdosshow ROW (double-click on MO list row, 0-based)
//    opdosclick EV | opdoscsv <name> | opdospng <name> <w> <h> | opdosstate
//    opdosatoms "A" "B" [A|B]: with an atom in both, the named group keeps it (default A)
//    opdosmore 0|1 (Options) | opdoslayout W (visible controls at panel width W)
//    opdoswindow (open both plots in a window; opdosstate then prints window_*) |
//    opdoswinshot <name> (picture of that window) | opdoswinclose
bool Builder::opdosCommand(SceneScript& s, const vector<string>& w, const string& outdir)
{
  const string name = "Density of States (OPDOS)";
  wxAuiPaneInfo &pane = p_mgr.GetPane(name);
  if (!pane.IsOk()) return s.fail(w[0] + ": no OPDOS panel");
  if (!pane.IsShown()) {
    pane.Show(true);
    for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
      wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
      if (item != 0 && item->GetItemLabelText() == name) item->Check(true);
    }
    updatePanes(true);
  }
  OpdosPanel *op = 0;
  set<PropertyPanel*> panels = PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end() && !op; ++it)
    op = dynamic_cast<OpdosPanel*>(*it);
  if (!op) return s.fail(w[0] + ": no OPDOS panel for this calculation");
  op->ensureInitialized();
  const string& cmd = w[0];
  bool ok = true;
  if (cmd == "opdosatoms" && w.size() == 3) {
    ok = op->setAtoms(w[1], w[2]);
  } else if (cmd == "opdosatoms" && w.size() == 4) {
    ok = op->setAtoms(w[1], w[2], w[3] == "B" ? 1 : 0);
  } else if (cmd == "opdosmore" && w.size() == 2) {
    ok = op->setMoreOpen(w[1] != "0");
  } else if (cmd == "opdoslayout" && w.size() == 2) {
    const std::string report = op->layoutReport(atoi(w[1].c_str()));
    fprintf(stderr, "OPDOS layout\n%s", report.c_str());
    ok = report.find("layout ok") != std::string::npos;
  } else if (cmd == "opdoswindow" && w.size() == 1) {
    ok = op->openWindow();
  } else if (cmd == "opdoswinshot" && w.size() == 2) {
    ok = op->saveWindowShot(wxString(outdir + "/" + w[1] + ".png"));
  } else if (cmd == "opdoswinclose" && w.size() == 1) {
    op->closeWindow();
  } else if (cmd == "opdosselect" && w.size() >= 3) {
    SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
    if (!frag) return s.fail("opdosselect: no structure");
    vector<int> atoms;
    if (!scriptAtoms(w, 2, atoms)) return s.fail("opdosselect: no such atom");
    frag->m_atomHighLight = atoms;
    publishSelection();
    ok = op->useSelection(w[1] == "B" ? 1 : 0);
  } else if (cmd == "opdoswidth" && w.size() == 2) {
    ok = op->setWidth(atof(w[1].c_str()));
  } else if (cmd == "opdossticks" && w.size() == 2) {
    ok = op->setSticks(w[1] != "0");
  } else if (cmd == "opdosoccupied" && w.size() == 2) {
    ok = op->setOccupiedOnly(w[1] != "0");
  } else if (cmd == "opdosint" && w.size() == 2) {
    ok = op->setIntegrated(w[1] != "0");
  } else if (cmd == "opdosrange" && w.size() == 3) {
    ok = op->setWindow(atof(w[1].c_str()), atof(w[2].c_str()));
  } else if (cmd == "opdosreset" && w.size() == 1) {
    ok = op->resetWindow();
  } else if (cmd == "opdosshape" && w.size() == 2) {
    ok = op->setLineShape(w[1] == "lorentzian");
  } else if (cmd == "opdosshow" && w.size() == 2) {
    ok = op->showListedMo(atoi(w[1].c_str()));
  } else if (cmd == "opdosclick" && w.size() == 2) {
    ok = op->clickEnergy(atof(w[1].c_str()));
  } else if (cmd == "opdoscsv" && w.size() == 2) {
    ok = op->exportCsv(wxString(outdir + "/" + w[1] + ".csv"));
  } else if (cmd == "opdospng" && w.size() == 4) {
    ok = op->savePng(wxString(outdir + "/" + w[1] + ".png"), atoi(w[2].c_str()), atoi(w[3].c_str()));
  } else if (cmd != "opdosopen" && cmd != "opdosstate") {
    return s.fail("unknown opdos command: " + cmd);
  }
  if (!ok) return s.fail(cmd + ": refused");
  fprintf(stderr, "OPDOS: %s\n%s", cmd.c_str(), op->state().c_str());
  return true;
}
