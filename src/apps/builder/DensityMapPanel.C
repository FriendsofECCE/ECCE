#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

#include <wx/bitmap.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dcbuffer.h>
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/link.h>
#include <wx/msgdlg.h>
#include <wx/progdlg.h>
#include <wx/radiobox.h>
#include <wx/sizer.h>
#include <wx/scrolwin.h>
#include <wx/slider.h>
#include <wx/textctrl.h>
#include <wx/wrapsizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/stopwatch.h>
#include <wx/timer.h>

#include "PointNote.H"
#include "wxgui/ExportFileDialog.H"
#include "dsm/IPropCalculation.H"
#include "inv/nodes/SoCamera.H"
#include "tdat/Fragment.H"
#include "util/Event.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/PlotWindow.H"
#include "DensityFragments.H"
#include "DensityProfilePanel.H"
#include "MoPanel.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/SGPlane.H"
#include "viz/StyledPlane.H"
#include "wxviz/SGViewer.H"

#include "DensityMapDraw.H"
#include "DensityMapPanel.H"

using namespace DensityPlane;

namespace {

const wxWindowID ID_SHOW = wxNewId(), ID_SPIN = wxNewId(), ID_MO = wxNewId(),
                 ID_PLANE = wxNewId(), ID_ATOM = wxNewId(),
                 ID_PNG = wxNewId(), ID_CSV = wxNewId(), ID_FILL = wxNewId(), ID_DRAW3D = wxNewId(),
                 ID_OFFSET = wxNewId(), ID_VIEW = wxNewId(),
                 ID_FIELD = wxNewId(), ID_RESET = wxNewId(), ID_PLANETOGGLE = wxNewId(), ID_ZOOMRESET = wxNewId(), ID_DIFF = wxNewId(), ID_PERP = wxNewId();

const char *PLANE_NAME = "DensityMapPlane";
const double MARGIN = 1.5;            // A beyond the atoms' extent
const double COARSE_STEP = 0.15;      // while the slider is dragged or the map zoomed
const int ZOOM_REST_MS = 400;          // no wheel step for this long: the full grid
const int OFFSET_MAX = 500;           // slider range, +-5.00 A in 0.01 A

}  // namespace


/** Draws a Map; knows nothing of the calculation. */
class DensityMapCanvas : public wxPanel, public PlotWindow
{
  public:
    DensityMapCanvas(wxWindow *parent)
      : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                wxFULL_REPAINT_ON_RESIZE),
        p_have(false), p_fill(false), p_wheelTimer(this)
    {
      SetBackgroundStyle(wxBG_STYLE_PAINT);
      SetMinSize(wxSize(200, 200));
      Bind(wxEVT_PAINT, &DensityMapCanvas::onPaint, this);
      Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& e) {
        double u, v;
        if (e.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL) return;
        if (!p_have || !onZoom || e.GetWheelRotation() == 0 ||
            !densityMapPointAt(GetClientSize(), p_map, e.GetX(), e.GetY(), u, v)) {
          e.Skip();
          return;
        }
        if (!p_wheelTimer.IsRunning()) {
          p_wheelAnchor = wxRealPoint(u, v);
          p_wheelTimer.StartOnce(16);
        }
        const int delta = e.GetWheelDelta() > 0 ? e.GetWheelDelta() : 120;
        p_wheelSteps += e.GetWheelRotation() / (double)delta;
      });
      Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
        const double steps = p_wheelSteps;
        p_wheelSteps = 0;
        if (p_have && onZoom && steps != 0)
          onZoom(p_wheelAnchor.x, p_wheelAnchor.y, std::pow(1.25, steps));
      }, p_wheelTimer.GetId());
      Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) {
        if (onZoomReset) onZoomReset();
      });
      //  Right-drag moves a zoomed map: the plane point under the pointer
      //  follows the pointer.
      Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& e) {
        p_drag = e.GetPosition();
        p_panning = true;
        if (!HasCapture()) CaptureMouse();
      });
      Bind(wxEVT_RIGHT_UP, [this](wxMouseEvent&) { endPan(); });
      Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { p_panning = false; });
      Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
        double u0, v0, u1, v1;
        if (!p_panning || !e.RightIsDown() || !p_have || !onPan) { e.Skip(); return; }
        const wxPoint at = e.GetPosition();
        if (at == p_drag) return;
        if (densityMapPointAt(GetClientSize(), p_map, p_drag.x, p_drag.y, u0, v0) &&
            densityMapPointAt(GetClientSize(), p_map, at.x, at.y, u1, v1)) {
          p_drag = at;
          onPan(u0 - u1, v0 - v1);
        }
      });
    }

    ~DensityMapCanvas() { if (HasCapture()) ReleaseMouse(); }

    std::function<void(double, double, double)> onZoom;   // u, v, factor
    std::function<void()> onZoomReset;
    std::function<void(double, double)> onPan;   // du, dv
    void show(const Map& m) { p_map = m; p_have = true; p_message.clear(); Refresh(); }
    std::function<void()> onPaintHook;
    void say(const wxString& msg) { p_have = false; p_message = msg; Refresh(); }

    void setFill(bool on) { p_fill = on; Refresh(); }
    bool fill() const { return p_fill; }

    void draw(wxDC& dc, const wxSize& size) const
    {
      paintDensityMap(dc, size, p_have, p_map, p_message, p_fill);
    }

  private:
    void onPaint(wxPaintEvent&)
    {
      wxAutoBufferedPaintDC dc(this);
      draw(dc, GetClientSize());
      if (onPaintHook) onPaintHook();
    }

    void endPan()
    {
      p_panning = false;
      if (HasCapture()) ReleaseMouse();
    }

    Map p_map;
    bool p_have, p_fill;
    wxString p_message;
    bool p_panning = false;
    wxPoint p_drag;
    wxTimer p_wheelTimer;
    double p_wheelSteps = 0;
    wxRealPoint p_wheelAnchor;
};


IMPLEMENT_DYNAMIC_CLASS(DensityMapPanel, VizPropertyPanel)
wxFORCE_LINK_THIS_MODULE(DensityMapPanel)

DensityMapPanel::DensityMapPanel()
  : VizPropertyPanel(), p_haveMap(false), p_haveView(false), p_busy(false),
    p_inViewer(false), p_dragging(false), p_mapCoarse(false), p_show(0), p_spin(0), p_atomA(0),
    p_atomB(0), p_atomC(0), p_plane(0), p_principal(0), p_offsetField(0), p_body(0), p_moPair(0), p_offRow(0),
    p_labelA(0), p_labelB(0), p_labelC(0), p_caption(0), p_atomRow(0),
    p_viewRow(0), p_moreRow(0), p_fillRow(0), p_fillBox(0), p_planeToggle(0), p_planeOpen(true), p_planeAuto(false), p_diff(0), p_zoomed(false), p_levelTop(0), p_zoomReset(0), p_mo(0), p_offset(0), p_status(0), p_useView(0), p_canvas(0)
{
}

DensityMapPanel::DensityMapPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : DensityMapPanel()
{
  Create(calculation, parent, id, pos, size, style, name);
}

DensityMapPanel::~DensityMapPanel()
{
  p_zoomRest.Stop();
  removePlaneFromViewer();
  unsubscribe();
}

bool DensityMapPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("DensityMapPanel creation failed") );
    return false;
  }
  //  Vertical scrolling only: the rows keep their natural height and the map
  //  a minimum of its own, so a short window scrolls instead of squeezing.
  p_body = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxVSCROLL | wxTAB_TRAVERSAL);
  p_body->SetScrollRate(0, 10);
  p_body->SetSizer(new wxBoxSizer(wxVERTICAL));
  wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(p_body, 1, wxEXPAND);
  SetSizer(outer);
  subscribe();
  return true;
}

bool DensityMapPanel::isRelevant(IPropCalculation *propCalc) const
{
  return propCalc != 0 && propCalc->getProperty("MO") != 0 &&
         propCalc->getProperty("ORBOCC") != 0;
}

void DensityMapPanel::initialize()
{
  build();
}

bool DensityMapPanel::Show(bool show)
{
  const bool ret = VizPropertyPanel::Show(show);
  if (show) {
    ensureInitialized();
    //  Atoms selected before the panel opened define the plane too.
    applySelection();
    drawPlaneInViewer();
    //  Closed, or hidden for a moment by the layout, before it was refined.
    if (p_haveMap && p_mapCoarse) p_zoomRest.StartOnce(ZOOM_REST_MS);
  } else {
    p_zoomRest.Stop();
    removePlaneFromViewer();
  }
  return ret;
}

void DensityMapPanel::build()
{
  wxSizer *top = p_body->GetSizer();
  p_eval.reset(new Evaluator);
  const bool ok = p_eval->build(getCalculation());
  const int RIGHT = wxALIGN_CENTER_VERTICAL | wxRIGHT;

  //  Labels share one column width, so Show, MO and Offset line up; the
  //  controls beside them stretch, which keeps the panel no wider than the dock.
  const int labelW = GetTextExtent("Offset").GetWidth() + 8;
  auto label = [&](const wxString &t) {
    wxStaticText *l = new wxStaticText(p_body, wxID_ANY, t);
    l->SetMinSize(wxSize(labelW, -1));
    return l;
  };
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 4, 6);
  grid->AddGrowableCol(1);
  p_show = new wxChoice(p_body, ID_SHOW);
  p_show->Append("Total density");
  p_show->Append("One orbital");
  p_show->Append("Sum of the degenerate set");
  p_show->SetSelection(0);
  p_show->SetToolTip("The orbital is the one selected in the MOs panel");
  p_mo = new wxSpinCtrl(p_body, ID_MO, "1", wxDefaultPosition, wxSize(110, -1),
                        wxSP_ARROW_KEYS, 1, std::max(1, ok ? p_eval->orbitals(false) : 1),
                        std::max(1, ok ? p_eval->homo() : 1));
  //  The text given to the constructor wins over its initial value.
  p_mo->SetValue(std::max(1, ok ? p_eval->homo() : 1));
  p_mo->SetMinSize(wxSize(110, -1));   // narrower hides the + button
  p_spin = new wxChoice(p_body, ID_SPIN);
  p_spin->Append("alpha");
  p_spin->Append("beta");
  p_spin->SetSelection(0);
  //  Options and Reset follow the MO controls on the same line when they fit.
  wxWrapSizer *moPair = new wxWrapSizer(wxHORIZONTAL);
  moPair->Add(p_mo, 0, RIGHT, 8);
  moPair->Add(p_spin, 0, RIGHT, 8);
  p_moPair = moPair;
  wxBoxSizer *moRow = new wxBoxSizer(wxHORIZONTAL);
  moRow->Add(label("MO"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  moRow->Add(moPair, 1, wxEXPAND);
  grid->Add(label("Show"), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_show, 1, wxEXPAND);
  p_diff = new wxButton(p_body, ID_DIFF, "Difference...");
  p_diff->SetToolTip("Show this density minus the density of other calculations of "
                     "some of the same atoms (the fragments of a complex)");

  wxArrayString planes;
  planes.Add("Molecular plane");
  planes.Add("Through three atoms A, B, C");
  planes.Add(wxString::FromUTF8("Containing the line A\xE2\x80\x93" "B, \xE2\x8A\xA5 molecular plane"));
  planes.Add("This view (parallel to the screen)");
  p_plane = new wxRadioBox(p_body, ID_PLANE, "Plane", wxDefaultPosition,
                           wxDefaultSize, planes, 1, wxRA_SPECIFY_COLS);
  p_principal = new wxChoice(p_body, wxID_ANY);
  p_principal->SetToolTip(wxString::FromUTF8("Principal plane through the centroid. The number is the root-mean-square distance of the atoms from the plane in Å; the smaller, the better the plane fits the molecule."));
  if (ok) updatePrincipalPlanes();

  p_atomRow = new wxBoxSizer(wxHORIZONTAL);
  wxWrapSizer *atoms = new wxWrapSizer(wxHORIZONTAL);
  p_atomA = new wxChoice(p_body, ID_ATOM);
  p_atomB = new wxChoice(p_body, ID_ATOM);
  p_atomC = new wxChoice(p_body, ID_ATOM);
  for (wxChoice *c : { p_atomA, p_atomB, p_atomC }) c->SetMinSize(wxSize(70, -1));
  p_labelA = new wxStaticText(p_body, wxID_ANY, "A");
  p_labelB = new wxStaticText(p_body, wxID_ANY, "B");
  p_labelC = new wxStaticText(p_body, wxID_ANY, "C");
  atoms->Add(p_labelA, 0, RIGHT, 4);
  atoms->Add(p_atomA, 0, RIGHT, 12);
  atoms->Add(p_labelB, 0, RIGHT, 4);
  atoms->Add(p_atomB, 0, RIGHT, 12);
  atoms->Add(p_labelC, 0, RIGHT, 4);
  atoms->Add(p_atomC, 0, RIGHT, 0);
  p_atomRow->Add(atoms, 1, wxEXPAND);
  if (ok) {
    const vector<string> labels = p_eval->atomLabels();
    for (size_t i = 0; i < labels.size(); i++) {
      p_atomA->Append(wxString::FromUTF8(labels[i].c_str()));
      p_atomB->Append(wxString::FromUTF8(labels[i].c_str()));
      p_atomC->Append(wxString::FromUTF8(labels[i].c_str()));
    }
    const int n = (int)labels.size();
    p_atomA->SetSelection(0);
    p_atomB->SetSelection(std::min(1, n - 1));
    p_atomC->SetSelection(std::min(2, n - 1));
    chooseBondedB();
    //  A plane that cannot be defined is greyed out, not left to fail.
    const bool flat = isPlanar(p_eval->coordsAng);
    const bool standing = hasMolecularPlane(p_eval->coordsAng);
    p_plane->Enable(0, flat || standing);
    const bool linear = isLinear(p_eval->coordsAng);
    p_plane->Enable(2, standing || linear);
    const wxString why = labels.size() == 1
        ? wxString("One atom has no molecular plane: the map lies in the plane of the screen; turn the molecule and press \"Update from view\".")
        : wxString("This molecule is not planar: the molecular plane is the best-fit plane through all atoms.");
    if (!flat) p_plane->SetItemToolTip(0, why);
    if (linear) p_plane->SetItemToolTip(2,
        "Through the line A-B, turned 90 degrees from the plane through the axis (the plane in which the other pi orbital of a pair is not zero)");
    else if (!standing) p_plane->SetItemToolTip(2, why);
    p_plane->SetSelection(flat || standing ? 0 : 1);
    //  A lone atom has no molecular plane: start from the screen plane (the
    //  unrotated camera when the viewer is not there yet).
    if (startsOnViewPlane(labels.size())) {
      double right[3] = { 1, 0, 0 }, up[3] = { 0, 1, 0 };
      SoCamera *cam = p_vizfw ? getFW().getViewer().getCamera() : 0;
      if (cam) {
        SbVec3f r, u;
        cam->orientation.getValue().multVec(SbVec3f(1, 0, 0), r);
        cam->orientation.getValue().multVec(SbVec3f(0, 1, 0), u);
        for (int k = 0; k < 3; k++) { right[k] = r[k]; up[k] = u[k]; }
      }
      string why;
      if (makeViewPlane(p_eval->coordsAng, right, up, p_viewPlane, why)) {
        p_haveView = true;
        p_plane->SetSelection(3);
      }
    }
  }

  p_viewRow = new wxBoxSizer(wxHORIZONTAL);
  p_useView = new wxButton(p_body, ID_VIEW, "Update from view");
  p_useView->SetToolTip("Take the plane parallel to the screen, through the "
                        "molecule's centre, from the view as it is now");
  p_viewRow->Add(p_useView, 0);

  wxBoxSizer *rowOff = new wxBoxSizer(wxHORIZONTAL);
  p_offset = new wxSlider(p_body, ID_OFFSET, 0, -OFFSET_MAX, OFFSET_MAX);
  p_offset->SetMinSize(wxSize(80, -1));
  p_offsetField = new wxTextCtrl(p_body, ID_FIELD, "0.00", wxDefaultPosition,
                                 wxSize(64, -1), wxTE_PROCESS_ENTER | wxTE_RIGHT);
  p_offsetField->SetToolTip(wxString::FromUTF8("Distance along the plane's normal, in Å (0.01)"));
  rowOff->Add(label("Offset"), 0, RIGHT, 6);
  rowOff->Add(p_offset, 1, RIGHT, 6);
  rowOff->Add(p_offsetField, 0, RIGHT, 2);
  rowOff->Add(new wxStaticText(p_body, wxID_ANY, wxString::FromUTF8("\xC3\x85")), 0, wxALIGN_CENTER_VERTICAL);

  p_canvas = new DensityMapCanvas(p_body);
  p_canvas->SetMinSize(wxSize(-1, 150));
  p_canvas->onPaintHook = [this]() { ensurePlane(); };
  //  Wrapped to the panel width (relayout): an ellipsized line hid the end
  //  of the plane description at the bottom of the panel.
  p_caption = new wxStaticText(p_body, wxID_ANY, wxEmptyString);
  p_status = new wxStaticText(p_body, wxID_ANY, wxEmptyString);
  p_perp = new wxButton(p_body, ID_PERP, "Show the perpendicular plane");
  p_perp->Hide();
  //  The four actions in one grid of equal widths (as "Mode in the viewer"
  //  in the Vibrational Frequencies panel); height is what the map lacks.
  //  One Options toggle; the rarely used actions sit inside it with the
  //  plane controls, so the map keeps the height.
  p_moreRow = new wxBoxSizer(wxHORIZONTAL);
  p_moreRow->Add(p_diff, 0, RIGHT, 4);
  p_moreRow->Add(new wxButton(p_body, ID_PNG, "Export .png..."), 0, RIGHT, 4);
  p_moreRow->Add(new wxButton(p_body, ID_CSV, "Export .csv..."), 0, 0);

  top->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
  top->Add(moRow, 0, wxEXPAND | wxALL, 6);
  //  The plane controls take most of the height; the choice is remembered.
  p_planeToggle = new wxButton(p_body, ID_PLANETOGGLE, wxEmptyString,
                               wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
  p_planeToggle->SetToolTip("Show or hide the plane choice, Difference... and the exports");
  {
    bool open = true;
    ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
    if (cfg) cfg->Read("/DensityMap/PlaneControlsOpen", &open, true);
    p_planeOpen = open;
    //  Nothing remembered: a short panel starts folded (see relayout).
    p_planeAuto = !(cfg && cfg->Exists("/DensityMap/PlaneControlsOpen"));
  }
  moPair->Add(p_planeToggle, 0, RIGHT, 6);
  //  Always there and greyed out until the map is zoomed, so the layout
  //  does not jump when zooming starts.
  p_zoomReset = new wxButton(p_body, ID_ZOOMRESET, "Reset");
  p_zoomReset->SetToolTip(wxString::FromUTF8("Show the whole plane at offset 0 Å. The mouse "
                          "wheel zooms around the pointer, dragging pans; a double-click on "
                          "the map resets the zoom only"));
  p_zoomReset->Disable();
  moPair->Add(p_zoomReset, 0, wxALIGN_CENTER_VERTICAL);
  p_canvas->onZoom = [this](double u, double v, double f) { zoomAt(u, v, f, true); };
  p_canvas->onPan = [this](double du, double dv) { panBy(du, dv, true); };
  p_zoomRest.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { refineZoom(); }, p_zoomRest.GetId());
  p_canvas->onZoomReset = [this]() { resetZoom(); };
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { resetAll(); }, ID_ZOOMRESET);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { chooseFragments(); }, ID_DIFF);
  addOrbitalPointNote(p_body, top, getCalculation());
  top->Add(p_moreRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  p_fillRow = new wxBoxSizer(wxHORIZONTAL);
  p_fillBox = new wxCheckBox(p_body, ID_FILL, "Fill");
  p_fillBox->SetToolTip("Colour the plane between the contour lines on a logarithmic scale; "
                        "the lines stay on top");
  {
    bool on = false;
    ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
    if (cfg) cfg->Read("/DensityMap/Fill", &on, false);
    p_fillBox->SetValue(on);
    p_canvas->setFill(on);
  }
  p_fillRow->Add(p_fillBox, 0, wxRIGHT, 12);
  p_draw3D = new wxCheckBox(p_body, ID_DRAW3D, "Show each orbital in 3-D");
  p_draw3D->SetToolTip("One orbital: draw the orbital of the map as a surface in the 3-D view "
                       "too, with the MOs panel's colours, and select it in the MOs panel");
  {
    bool on = true;
    ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
    if (cfg) cfg->Read("/DensityMap/Show3D", &on, true);
    p_draw3D->SetValue(on);
  }
  p_fillRow->Add(p_draw3D, 0, 0);
  Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { setDraw3D(p_draw3D->GetValue()); }, ID_DRAW3D);
  top->Add(p_fillRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { setFill(p_fillBox->GetValue()); }, ID_FILL);
  top->Add(p_plane, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(p_principal, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(p_atomRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(p_viewRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(rowOff, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(p_canvas, 1, wxEXPAND);
  top->Add(p_caption, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
  top->Add(p_status, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
  top->Add(p_perp, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showPerpendicular(); }, ID_PERP);

  Bind(wxEVT_CHOICE, &DensityMapPanel::onControl, this);
  Bind(wxEVT_RADIOBOX, &DensityMapPanel::onControl, this);
  Bind(wxEVT_SPINCTRL, &DensityMapPanel::onControl, this);
  p_body->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { relayout(); e.Skip(); });
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
    if (e.IsShown()) drawPlaneInViewer();
    e.Skip();
  });
  //  Dragging computes the coarse grid; releasing, or any other change of
  //  the slider, the full one.
  p_offset->Bind(wxEVT_SCROLL_THUMBTRACK, [this](wxScrollEvent&) {
    p_dragging = true;
    updateOffsetLabel();
    compute(true);
  });
  p_offset->Bind(wxEVT_SCROLL_THUMBRELEASE, [this](wxScrollEvent&) {
    p_dragging = false;
    compute(false);
  });
  p_offset->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) {
    updateOffsetLabel();
    if (!p_dragging) compute(false);
  });
  p_offsetField->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { commitOffsetField(); });
  p_offsetField->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
    commitOffsetField();
    e.Skip();
  });
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { setPlaneControlsOpen(!p_planeOpen); },
       ID_PLANETOGGLE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { useCurrentView(); }, ID_VIEW);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export map", exportCalculation(), "density-map",
                         "PNG files (*.png)|*.png");
    if (dlg.ShowModal() == wxID_OK && !savePng(dlg.GetPath(), 1100, 820))
      wxMessageBox("The file could not be written.", "Export map", wxOK | wxICON_ERROR, this);
  }, ID_PNG);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export map values", exportCalculation(), "density-map",
                         "CSV files (*.csv)|*.csv");
    if (dlg.ShowModal() == wxID_OK && !exportCsv(dlg.GetPath()))
      wxMessageBox("The file could not be written.", "Export map values", wxOK | wxICON_ERROR, this);
  }, ID_CSV);

  updateOffsetLabel();
  p_offRow = rowOff;
  if (!ok) {
    p_canvas->say(wxString::FromUTF8(p_eval->complaint.c_str()));
    for (wxWindow *w : std::initializer_list<wxWindow*>{ p_show, p_mo, p_spin,
         p_plane, p_principal, p_atomA, p_atomB, p_atomC, p_offset, p_offsetField,
         p_draw3D, p_zoomReset, p_useView })
      w->Enable(false);
    p_principal->Hide();
    return;
  }
  p_spin->Show(p_eval->unrestricted);
  fillAtomLists();
  syncControls();
  compute();
  relayout();
  if (IsShown()) drawPlaneInViewer();
}

double DensityMapPanel::offsetAngstrom() const
{
  return p_offset ? 0.01 * p_offset->GetValue() : 0.0;
}

void DensityMapPanel::updateResetButton()
{
  if (p_zoomReset) p_zoomReset->Enable(p_zoomed || (p_offset && p_offset->GetValue() != 0));
}

void DensityMapPanel::resetAll()
{
  p_zoomRest.Stop();
  p_zoomed = false;
  if (p_offset && p_offset->GetValue() != 0) setOffset(0.0);
  else compute();
}

void DensityMapPanel::updateOffsetLabel()
{
  updateResetButton();
  if (p_offsetField) p_offsetField->ChangeValue(wxString::Format("%.2f", offsetAngstrom()));
}

void DensityMapPanel::commitOffsetField()
{
  if (!p_offsetField || !p_eval) return;
  double v;
  if (!p_offsetField->GetValue().ToDouble(&v)) { updateOffsetLabel(); return; }
  if (fabs(v - offsetAngstrom()) > 0.0049) setOffset(v);
  else updateOffsetLabel();
}

void DensityMapPanel::newPlane()
{
  p_offset->SetValue(0);
  updateOffsetLabel();
}

void DensityMapPanel::fillAtomLists()
{
  if (!p_eval || p_atomB->GetCount() == 0) return;
  const vector<string> labels = p_eval->atomLabels();
  const int a = p_atomA->GetSelection();
  const int b = p_atomB->GetSelection();
  const bool line = p_plane->GetSelection() == 2;
  for (size_t i = 0; i < labels.size(); i++) {
    wxString text = wxString::FromUTF8(labels[i].c_str());
    if (line && (int)i != a && !bonded(p_eval->symbols, p_eval->coordsAng, a, (int)i))
      text += " (not bonded)";
    p_atomB->SetString((unsigned)i, text);
  }
  p_atomB->SetSelection(b);
}

void DensityMapPanel::chooseBondedB()
{
  const int n = (int)p_eval->symbols.size();
  const int a = p_atomA->GetSelection();
  int pick = -1;
  for (int j = 0; j < n && pick < 0; j++)
    if (j != a && bonded(p_eval->symbols, p_eval->coordsAng, a, j)) pick = j;
  if (pick < 0) pick = (a + 1) % std::max(1, n);
  p_atomB->SetSelection(pick);
  fillAtomLists();
}

string DensityMapPanel::zoomKey(const Plane& plane, int what, int orbital,
                                bool beta) const
{
  char b[400];
  snprintf(b, sizeof b, "%d %d %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
           what, orbital, beta, plane.origin[0], plane.origin[1], plane.origin[2],
           plane.u[0], plane.u[1], plane.u[2], plane.v[0], plane.v[1], plane.v[2]);
  return b;
}

bool DensityMapPanel::atomPoint(int n, double& u, double& v) const
{
  if (!p_haveMap || n < 1 || n > (int)p_map.atoms.size()) return false;
  u = p_map.atoms[n - 1].u;
  v = p_map.atoms[n - 1].v;
  return true;
}

//  The farthest a zoomed or panned window may reach: the whole plane grown
//  by one and a half of its widths on every side.
void DensityMapPanel::outerWindow(double out[4]) const
{
  const double gw = 1.5 * (p_fullWin[1] - p_fullWin[0]);
  const double gh = 1.5 * (p_fullWin[3] - p_fullWin[2]);
  out[0] = p_fullWin[0] - gw;  out[1] = p_fullWin[1] + gw;
  out[2] = p_fullWin[2] - gh;  out[3] = p_fullWin[3] + gh;
}


bool DensityMapPanel::zoomAt(double u, double v, double factor, bool interactive)
{
  if (!p_haveMap || !p_eval || factor <= 0) return false;
  if (!p_zoomed) {
    //  The whole plane's window and level ladder, kept while zoomed.
    p_fullWin[0] = p_map.u0;  p_fullWin[1] = p_map.u(p_map.nu - 1);
    p_fullWin[2] = p_map.v0;  p_fullWin[3] = p_map.v(p_map.nv - 1);
    std::copy(p_fullWin, p_fullWin + 4, p_zoomWin);
    p_levelTop = p_map.levelTop > 0 ? p_map.levelTop
        : p_map.quantity == ORBITAL ? std::max(fabs(p_map.zmin), fabs(p_map.zmax))
        : p_map.zmax;
    string why;
    Plane plane;
    if (!currentPlane(plane, why)) return false;
    const int what = p_show->GetSelection();
    p_zoomKey = zoomKey(plane, what, what == 0 ? 0 : p_mo->GetValue(),
                        p_spin->GetSelection() == 1);
  }
  double w = (p_zoomWin[1] - p_zoomWin[0]) / factor;
  double h = (p_zoomWin[3] - p_zoomWin[2]) / factor;
  //  Zooming out may go past the whole plane: its margin is a fixed 1.5 A,
  //  too small for the diffuse orbitals of an atom or a small molecule.
  double outer[4];
  outerWindow(outer);
  const double outW = outer[1] - outer[0], outH = outer[3] - outer[2];
  if (w > outW || h > outH) {
    const double k = std::min(outW / w, outH / h);
    w *= k;  h *= k;
  }
  if (std::min(w, h) < 0.3) {
    const double k = 0.3 / std::min(w, h);
    w *= k;  h *= k;
  }
  //  The pointer keeps its place in the window; the window stays on the plane.
  const double fu = (u - p_zoomWin[0]) / (p_zoomWin[1] - p_zoomWin[0]);
  const double fv = (v - p_zoomWin[2]) / (p_zoomWin[3] - p_zoomWin[2]);
  double u0 = u - fu * w, v0 = v - fv * h;
  u0 = std::min(std::max(u0, outer[0]), outer[1] - w);
  v0 = std::min(std::max(v0, outer[2]), outer[3] - h);
  p_zoomWin[0] = u0;  p_zoomWin[1] = u0 + w;
  p_zoomWin[2] = v0;  p_zoomWin[3] = v0 + h;
  p_zoomed = true;
  if (interactive) {
    //  Each wheel step at full resolution made zooming crawl.
    compute(true);
    p_zoomRest.StartOnce(ZOOM_REST_MS);
  } else {
    compute();
  }
  return p_haveMap;
}

bool DensityMapPanel::panBy(double du, double dv, bool interactive)
{
  if (!p_haveMap || !p_eval || !p_zoomed) return false;
  const double w = p_zoomWin[1] - p_zoomWin[0], h = p_zoomWin[3] - p_zoomWin[2];
  double outer[4];
  outerWindow(outer);
  const double u0 = std::min(std::max(p_zoomWin[0] + du, outer[0]), outer[1] - w);
  const double v0 = std::min(std::max(p_zoomWin[2] + dv, outer[2]), outer[3] - h);
  if (u0 == p_zoomWin[0] && v0 == p_zoomWin[2]) return true;
  p_zoomWin[0] = u0;  p_zoomWin[1] = u0 + w;
  p_zoomWin[2] = v0;  p_zoomWin[3] = v0 + h;
  if (interactive) {
    compute(true);
    p_zoomRest.StartOnce(ZOOM_REST_MS);
  } else {
    compute();
  }
  return p_haveMap;
}

void DensityMapPanel::refineZoom()
{
  p_zoomRest.Stop();
  if (p_haveMap && p_mapCoarse && !p_dragging) compute(false, true);
}

void DensityMapPanel::resetZoom()
{
  p_zoomRest.Stop();
  if (!p_zoomed) return;
  p_zoomed = false;
  compute();
}

void DensityMapPanel::relayout()
{
  if (!p_caption) return;
  if (p_planeAuto && p_show) {
    const bool open = p_body->GetClientSize().y >= 560;
    if (open != p_planeOpen) { p_planeOpen = open; syncControls(); }
  }
  setCaption();
  p_status->SetLabel(wxString::FromUTF8(p_statusText.c_str()));
  p_status->SetToolTip(wxString::FromUTF8(p_statusText.c_str()));
  const int w = std::max(100, p_body->GetClientSize().x - 12);
  p_caption->Wrap(w);
  p_status->Wrap(w);
  p_body->Layout();
  p_body->FitInside();
}

void DensityMapPanel::setCaption()
{
  if (!p_caption) return;
  wxString text;
  if (p_haveMap)
    text = wxString::FromUTF8((p_map.title + "; " + p_map.plane.description).c_str());
  if (p_haveMap && p_zoomed)
    text += wxString::Format(" (zoom x%.1f)", (p_fullWin[1] - p_fullWin[0]) /
                                              (p_zoomWin[1] - p_zoomWin[0]));
  p_caption->SetLabel(text);
  p_caption->Wrap(std::max(100, p_body->GetClientSize().x - 12));
  p_caption->SetToolTip(text);
}

void DensityMapPanel::onControl(wxCommandEvent& event)
{
  if (!p_eval || !p_show || !p_show->IsEnabled()) return;
  const int id = event.GetId();
  if (id == ID_PLANE) {
    newPlane();
    if (p_plane->GetSelection() == 2) chooseBondedB();
    else fillAtomLists();
    if (p_plane->GetSelection() == 3) { useCurrentView(); return; }
  } else if (event.GetEventObject() == p_principal) {
    newPlane();
  } else if (id == ID_ATOM) {
    newPlane();
    if (p_plane->GetSelection() == 2 && event.GetEventObject() == p_atomA)
      chooseBondedB();
    else fillAtomLists();
  }
  syncControls();
  //  Stepping through a large molecule's orbitals: a coarse map at once, the
  //  full one when the stepping rests, as for the mouse wheel.
  const bool coarse = id == ID_MO && p_eval->symbols.size() > 20;
  //  No dialog in the way of stepping.
  compute(coarse, id == ID_MO || id == ID_SPIN);
  if (coarse) p_zoomRest.StartOnce(ZOOM_REST_MS);
  if (id == ID_SHOW || id == ID_MO || id == ID_SPIN) drawIn3D();
}

MoPanel *DensityMapPanel::moPanel() const
{
  if (!getCalculation()) return nullptr;
  for (PropertyPanel *p : PropertyPanel::getPanels(getCalculation()->getURL().toString(), "", getOwner()))
    if (MoPanel *mo = dynamic_cast<MoPanel*>(p)) return mo;
  return nullptr;
}

void DensityMapPanel::drawIn3D(bool asked)
{
  if (!p_eval || !p_vizfw || !p_draw3D) return;
  p_why3D.clear();
  if (p_show->GetSelection() != 1) {
    //  The density or a sum is not the orbital still drawn.
    release3D();
    giveBackViewer();
    return;
  }
  if (!p_draw3D->GetValue()) return;
  const int number = p_mo->GetValue();
  const bool beta = p_spin->GetSelection() == 1;
  MoPanel *mo = moPanel();
  if (!mo) return;
  VizPropertyPanel *holder = nullptr;
  for (VizPropertyPanel *p : VizPropertyPanel::getPanels(
           getCalculation()->getURL().toString(), "", getOwner())) {
    if (p->isPlaying()) {
      release3D();
      not3D("the " + p->getName() + " panel is playing.");
      return;
    }
    if (p != mo && p->hasFocus()) holder = p;
  }
  if (number > p_eval->orbitals(beta)) {
    release3D();
    return;
  }
  //  Its table answers through followMo(), also with its first selection
  //  when it is built here: this map is already right.
  p_stepping = true;
  const MoPanel::StepResult result = mo->stepTo(number, beta);
  p_stepping = false;
  if (result != MoPanel::STEPPED) {
    release3D();
    not3D(result == MoPanel::STEP_SURFACE
              ? "the MOs panel is set to a surface. Open MOs in the "
                "Properties list to go back to orbitals."
          : result == MoPanel::STEP_LOCALISED
              ? "the MOs panel lists localised orbitals. Choose the type MO "
                "there to go back."
              : "the MOs panel has no basis set or no coefficients for it.");
    return;
  }
  if (holder || !p_drew3D || !mo->hasFocus()) p_before = holder;
  p_drew3D = true;
  if (!mo->staysHidden()) return;
  if (asked) mo->setFocus(true);
  else not3D("Show surface is unticked in the MOs panel.");
}

void DensityMapPanel::not3D(const string& why)
{
  p_why3D = why;
  getFW().showMessage("The orbital is not shown in 3-D: " + why, false);
}

//  With the MOs panel closed nothing else could take the surface away; with
//  it open the surface stays, unless another panel is waiting for the viewer.
void DensityMapPanel::release3D()
{
  if (!p_drew3D) return;
  p_drew3D = false;
  MoPanel *mo = moPanel();
  if (mo && mo->showsStepped() && (!mo->IsShownOnScreen() || canGiveBack()))
    mo->hideStepped();
}

//  p_before may have been deleted since: only compared, until it is found.
bool DensityMapPanel::canGiveBack() const
{
  if (!p_before || !getCalculation()) return false;
  const std::set<VizPropertyPanel*> panels = VizPropertyPanel::getPanels(
      getCalculation()->getURL().toString(), "", getOwner());
  return panels.count(p_before) && p_before->IsShownOnScreen() &&
         !p_before->hiddenByUser();
}

void DensityMapPanel::giveBackViewer()
{
  VizPropertyPanel *before = canGiveBack() ? p_before : nullptr;
  p_before = nullptr;
  if (!before) return;
  for (VizPropertyPanel *p : VizPropertyPanel::getPanels(
           getCalculation()->getURL().toString(), "", getOwner()))
    if (p->hasFocus()) return;
  before->setFocus(true);
}

//  Also when every panel is wound down (another calculation, Quit), so the
//  viewer is given to nobody here; see closedByUser().
void DensityMapPanel::closedWithoutFocus()
{
  p_zoomRest.Stop();
  release3D();
}

void DensityMapPanel::openedByUser()
{
  if (!p_eval || !p_show || !p_show->IsEnabled()) return;
  if (p_stale) compute();
  if (p_show->GetSelection() == 1 && !p_drew3D) drawIn3D();
}

void DensityMapPanel::setDraw3D(bool on)
{
  if (!p_draw3D) return;
  p_draw3D->SetValue(on);
  ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
  if (cfg) {
    cfg->Write("/DensityMap/Show3D", on);
    cfg->Flush();
  }
  if (on) {
    drawIn3D(true);
  } else {
    release3D();
    giveBackViewer();
  }
}

void DensityMapPanel::pickShow(int what)
{
  ensureInitialized();
  p_show->SetSelection(what);
  wxCommandEvent e(wxEVT_CHOICE, ID_SHOW);
  e.SetEventObject(p_show);
  onControl(e);
}

void DensityMapPanel::stepMo(int number)
{
  ensureInitialized();
  p_mo->SetValue(number);
  wxCommandEvent e(wxEVT_SPINCTRL, ID_MO);
  e.SetEventObject(p_mo);
  onControl(e);
}

void DensityMapPanel::pickSpin(bool beta)
{
  ensureInitialized();
  p_spin->SetSelection(beta ? 1 : 0);
  wxCommandEvent e(wxEVT_CHOICE, ID_SPIN);
  e.SetEventObject(p_spin);
  onControl(e);
}

void DensityMapPanel::updatePrincipalPlanes()
{
  const int selected = std::max(0, p_principal->GetSelection());
  p_principalPlanes.clear();
  p_principal->Clear();
  const bool flat = isPlanar(p_eval->coordsAng);
  const bool standing = hasMolecularPlane(p_eval->coordsAng);
  if (!flat) p_principalPlanes = principalPlanes(p_eval->coordsAng);
  for (size_t i = 0; i < p_principalPlanes.size(); ++i)
    p_principal->Append(wxString::Format(wxString::FromUTF8("Plane %d%s: atoms %.2f Å from it (RMS)"), int(i + 1),
        i == 0 ? " (best fit)" : "", p_principalPlanes[i].rms));
  if (!p_principalPlanes.empty()) p_principal->SetSelection(std::min(selected, 2));
  p_plane->Enable(0, flat || standing);
  p_plane->Enable(2, standing);
  if (flat) p_plane->SetItemToolTip(0, wxEmptyString);
  else p_plane->SetItemToolTip(0, standing
      ? "This molecule is not planar: the molecular plane is the best-fit plane through all atoms."
      : "One atom has no molecular plane: use the screen plane.");
}

void DensityMapPanel::syncControls()
{
  const bool orbital = p_show->GetSelection() != 0;
  p_mo->Enable(orbital);
  p_diff->Enable(!orbital);
  p_draw3D->Enable(p_show->GetSelection() == 1);
  p_spin->Enable(orbital && p_eval->unrestricted);
  const int plane = p_plane->GetSelection();
  const bool two = plane == 2, three = plane == 1;
  p_labelA->Show(two || three);  p_atomA->Show(two || three);
  p_labelB->Show(two || three);  p_atomB->Show(two || three);
  p_labelC->Show(three);         p_atomC->Show(three);
  p_planeToggle->SetLabel(wxString::FromUTF8(p_planeOpen ? "Options \xE2\x96\xBE" : "Options \xE2\x96\xB8"));
  p_body->GetSizer()->Show(p_moreRow, p_planeOpen, true);
  p_body->GetSizer()->Show(p_fillRow, p_planeOpen, true);
  p_body->GetSizer()->Show(p_plane, p_planeOpen, true);
  p_body->GetSizer()->Show(p_principal, p_planeOpen && plane == 0 && !p_principalPlanes.empty());
  p_body->GetSizer()->Show(p_offRow, p_planeOpen, true);
  p_body->GetSizer()->Show(p_atomRow, p_planeOpen && (two || three), true);
  p_body->GetSizer()->Show(p_viewRow, p_planeOpen && plane == 3, true);
  p_body->Layout();
  p_body->FitInside();
}

void DensityMapPanel::setFill(bool on)
{
  if (!p_canvas || !p_fillBox) return;
  p_fillBox->SetValue(on);
  p_canvas->setFill(on);
  ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
  if (cfg) {
    cfg->Write("/DensityMap/Fill", on);
    cfg->Flush();
  }
}

void DensityMapPanel::setPlaneControlsOpen(bool open)
{
  p_planeOpen = open;
  p_planeAuto = false;
  ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
  if (cfg) {
    cfg->Write("/DensityMap/PlaneControlsOpen", open);
    cfg->Flush();
  }
  if (p_eval) syncControls();
}

void DensityMapPanel::onChanged()
{
  syncControls();
  compute();
}

bool DensityMapPanel::currentPlane(Plane& plane, string& why)
{
  const int sel = p_plane->GetSelection();
  if (sel == 3) {
    if (!p_haveView) {
      why = "No view taken yet.";
      return false;
    }
    plane = p_viewPlane;
  } else if (sel == 0 && !p_principalPlanes.empty()) {
    plane = p_principalPlanes[p_principal->GetSelection()];
  } else {
    const PlaneKind kind = sel == 0 ? MOLECULAR : sel == 1 ? THREE_ATOMS : AXIAL;
    if (!makePlane(kind, p_eval->coordsAng, p_eval->atomLabels(),
                   p_atomA->GetSelection(), p_atomB->GetSelection(),
                   p_atomC->GetSelection(), plane, why))
      return false;
  }
  plane = offsetPlane(plane, offsetAngstrom());
  return true;
}

void DensityMapPanel::compute(bool coarse, bool progressInPanel)
{
  if (p_busy || !p_eval || !p_canvas) return;
  string why;
  Plane plane;
  if (!currentPlane(plane, why)) {
    p_canvas->say(wxString::FromUTF8(why.c_str()));
    p_statusText.clear();
    p_haveMap = false;
    removePlaneFromViewer();
    relayout();
    return;
  }
  const int what = p_show->GetSelection();
  const int orbital = what == 0 ? 0 : p_mo->GetValue();
  const bool beta = p_spin->GetSelection() == 1;
  if (orbital > p_eval->orbitals(beta)) {
    p_canvas->say("No such orbital.");
    p_haveMap = false;
    return;
  }
  //  Larger molecules get a coarser grid so a map stays interactive.
  const double full = p_eval->symbols.size() > 20 ? 0.1 : 0.05;
  const double step = coarse ? std::max(COARSE_STEP, 2*full) : full;

  const string key = zoomKey(plane, what, orbital, beta);
  if (p_zoomed && key != p_zoomKey) p_zoomed = false;
  double zstep = step;
  if (p_zoomed)
    zstep = std::max(0.01, step * (p_zoomWin[1] - p_zoomWin[0]) /
                     (p_fullWin[1] - p_fullWin[0]));
  updateResetButton();

  //  Shown only if the map takes long enough to be noticed.
  wxStopWatch clock;
  std::unique_ptr<wxProgressDialog> progress;
  int shownPercent = -1;
  //  A long molecule's window is widened for the panel (#1433).
  double wide[4];
  const bool slim = !p_zoomed && mapWindow(plane, p_eval->coordsAng, MARGIN,
                                           wide[0], wide[1], wide[2], wide[3]) > 0;
  p_busy = true;
  Map out;
  const bool done = p_eval->map(plane,
      what == 0 ? DENSITY : what == 1 ? ORBITAL : ORBITAL_SET, orbital, beta,
      zstep, MARGIN, out, [&](double fraction) {
        if (progressInPanel) {
          //  After a zoom: the status line, not a dialog over the map.
          const int percent = (int)(100*fraction) / 10 * 10;
          if (clock.Time() > 300 && percent != shownPercent && p_status) {
            shownPercent = percent;
            p_status->SetLabel(wxString::Format("Full grid: %d %%", percent));
            p_status->Update();
          }
          return true;
        }
        if (!progress && !coarse && clock.Time() > 500 && fraction < 0.7)
          progress.reset(new wxProgressDialog("Density map", "Evaluating...",
              100, this, wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_APP_MODAL));
        return progress ? progress->Update((int)(100*fraction)) : true;
      }, p_zoomed ? p_zoomWin : slim ? wide : nullptr, !coarse);
  p_busy = false;
  if (!done) return;
  if (p_zoomed) out.levelTop = p_levelTop;
  p_map = out;
  //  The atoms picked for the plane are marked in the picture.
  if (const int kind = p_plane->GetSelection(); kind == 1 || kind == 2) {
    const int picked[3] = { p_atomA->GetSelection(), p_atomB->GetSelection(),
                            kind == 1 ? p_atomC->GetSelection() : -1 };
    for (int i : picked)
      if (i >= 0 && i < (int)p_map.atoms.size()) p_map.atoms[i].defines = true;
  }
  p_mapCount++;
  p_haveMap = true;
  p_stale = false;
  p_mapCoarse = coarse;
  p_canvas->show(p_map);
  std::string lev;
  //  Both extremes at rounding level over the whole plane: a nodal plane
  //  (the second component of a pi pair in the plane of the first).
  const bool nodal = !p_map.difference && p_map.quantity == ORBITAL &&
      std::max(fabs(p_map.zmin), fabs(p_map.zmax)) < 1e-6 && perpendicularPlane() >= 0;
  if (p_perp) p_perp->Show(nodal);
  {
    bool scaled = false;
    vector<double> lv = mapLevels(p_map, scaled);
    std::sort(lv.begin(), lv.end());   // the ladder is extended downwards last
    const bool orb = p_map.quantity == ORBITAL;
    for (size_t k = 0; k < lv.size() && k < 4; k++) {
      if (k) lev += ", ";
      char b[32];
      snprintf(b, sizeof b, orb ? "\xC2\xB1%g" : "%g", lv[k]);
      lev += b;
    }
    if (lv.size() > 4) lev += " ...";
    if (!lv.empty())
      lev += p_map.quantity == DENSITY ? " e/bohr\xC2\xB3"
           : p_map.quantity == ORBITAL_SET ? " bohr\xE2\x81\xBB\xC2\xB3"
           : " bohr\xE2\x81\xBB\xC2\xB3\xE2\x81\x84\xC2\xB2";
  }
  if (p_map.difference) {
    char b[160];
    snprintf(b, sizeof b, "Blue: density gained, red: lost, white: unchanged; full "
             "colour at \xC2\xB1%.3g e/bohr\xC2\xB3 (the 99th percentile of the plane)",
             p_map.colourLimit);
    p_statusText = coarse ? "Coarse grid while dragging" : b;
  } else
  p_statusText = coarse ? (p_dragging ? "Coarse grid while dragging"
                                       : "Coarse grid while zooming or stepping")
      : nodal ? "Orbital " + std::to_string(p_mo->GetValue()) +
                " has a nodal plane here: it is zero in the drawn plane. "
                "Use the perpendicular plane."
      : lev.empty() ? std::string("No contour level is reached in this plane")
      : "Contours at " + lev + " (each twice the previous)" +
        (p_map.quantity == ORBITAL ? "; dashed: negative" : "");
  relayout();
  drawPlaneInViewer();
}

//  The other of the two planes that stand on the molecular axis or plane,
//  or -1 when the current plane is neither or the other is not available.
int DensityMapPanel::perpendicularPlane() const
{
  const int now = p_plane ? p_plane->GetSelection() : -1;
  const int to = now == 0 ? 2 : now == 2 ? 0 : -1;
  return to >= 0 && p_plane->IsItemEnabled(to) ? to : -1;
}

bool DensityMapPanel::showPerpendicular()
{
  const int to = perpendicularPlane();
  return to >= 0 && choosePlane(to);
}

bool DensityMapPanel::setView(int orbital, bool beta, int plane, int a, int b,
                              int c, bool sum)
{
  ensureInitialized();
  if (!p_eval || !p_canvas || !p_show || !p_show->IsEnabled()) return false;
  if (orbital > 0) { p_show->SetSelection(sum ? 2 : 1); p_mo->SetValue(orbital); }
  else p_show->SetSelection(0);
  p_spin->SetSelection(beta ? 1 : 0);
  const int before[4] = { p_plane->GetSelection(), p_atomA->GetSelection(),
                          p_atomB->GetSelection(), p_atomC->GetSelection() };
  p_plane->SetSelection(plane);
  if (a > 0) p_atomA->SetSelection(a - 1);
  if (b > 0) p_atomB->SetSelection(b - 1);
  if (c > 0) p_atomC->SetSelection(c - 1);
  if (before[0] != plane || before[1] != p_atomA->GetSelection() ||
      before[2] != p_atomB->GetSelection() || before[3] != p_atomC->GetSelection())
    newPlane();
  if (plane == 3 && !p_haveView) return useCurrentView();
  fillAtomLists();
  syncControls();
  compute();
  if (p_show->GetSelection() != 1) drawIn3D();   // takes the surface away
  return p_haveMap;
}

bool DensityMapPanel::choosePlane(int n)
{
  ensureInitialized();
  if (!p_eval || n < 0 || n > 3 || !p_plane->IsItemEnabled(n)) return false;
  p_plane->SetSelection(n);
  wxCommandEvent e(wxEVT_RADIOBOX, ID_PLANE);
  e.SetEventObject(p_plane);
  onControl(e);
  return n == 3 ? p_haveView : p_haveMap;
}

bool DensityMapPanel::pickAtoms(const vector<int>& atoms)
{
  ensureInitialized();
  if (!p_eval || (atoms.size() != 2 && atoms.size() != 3)) return false;
  const int n = (int)p_eval->symbols.size();
  for (size_t i = 0; i < atoms.size(); i++)
    if (atoms[i] < 1 || atoms[i] > n) return false;
  p_atomA->SetSelection(atoms[0] - 1);
  p_atomB->SetSelection(atoms[1] - 1);
  if (atoms.size() == 3) p_atomC->SetSelection(atoms[2] - 1);
  p_plane->SetSelection(atoms.size() == 3 ? 1 : 2);
  newPlane();
  fillAtomLists();
  syncControls();
  compute();
  return p_haveMap;
}

bool DensityMapPanel::setOffset(double angstrom, bool drag)
{
  ensureInitialized();
  if (!p_eval || !p_offset) return false;
  p_offset->SetValue(std::max(-OFFSET_MAX,
                              std::min(OFFSET_MAX, (int)lround(100*angstrom))));
  updateOffsetLabel();
  compute(drag);
  return p_haveMap;
}

bool DensityMapPanel::useView(const double right[3], const double up[3])
{
  ensureInitialized();
  if (!p_eval) return false;
  string why;
  if (!makeViewPlane(p_eval->coordsAng, right, up, p_viewPlane, why)) return false;
  p_haveView = true;
  p_plane->SetSelection(3);
  fillAtomLists();
  syncControls();
  compute();
  return p_haveMap;
}

bool DensityMapPanel::useCurrentView()
{
  ensureInitialized();
  SoCamera *cam = p_vizfw ? getFW().getViewer().getCamera() : 0;
  if (!cam) return false;
  const SbRotation r = cam->orientation.getValue();
  SbVec3f right, up;
  r.multVec(SbVec3f(1, 0, 0), right);
  r.multVec(SbVec3f(0, 1, 0), up);
  const double rv[3] = { right[0], right[1], right[2] };
  const double uv[3] = { up[0], up[1], up[2] };
  return useView(rv, uv);
}

void DensityMapPanel::followMo(int mo, bool beta)
{
  //  The MO list and the MO Diagram tell this panel; the Density Profile
  //  follows the same selection through it.
  if (getCalculation()) {
    std::set<PropertyPanel*> panels = PropertyPanel::getPanels(getCalculation()->getURL().toString(), "", getOwner());
    for (std::set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end(); ++it) {
      DensityProfilePanel *dp = dynamic_cast<DensityProfilePanel*>(*it);
      if (dp) dp->followMo(mo, beta);
    }
  }
  if (p_stepping) return;
  //  Nothing new, as when a scan point rebuilds the MOs table.
  if (p_eval && p_show && p_haveMap && !p_stale && p_show->GetSelection() == 1 &&
      p_mo->GetValue() == mo && (p_spin->GetSelection() == 1) == beta) {
    ensurePlane();
    return;
  }
  p_drew3D = false;   // the surface is now the other panel's choice
  p_before = nullptr;
  if (!p_eval || !p_show || !p_show->IsEnabled() || mo < 1) return;
  if (mo > p_eval->orbitals(beta)) return;
  if (p_show->GetSelection() == 0) p_show->SetSelection(1);
  p_mo->SetValue(mo);
  p_spin->SetSelection(beta ? 1 : 0);
  syncControls();
  if (IsShown()) compute();
  else p_stale = true;
  ensurePlane();
}

void DensityMapPanel::eventMCB(const ecce::Event& event)
{
  if (event.getName() != "SelectionChanged" || !IsShown()) return;
  applySelection();
}

void DensityMapPanel::applySelection()
{
  if (!p_eval || !p_vizfw || !p_canvas) return;
  SGFragment *frag = getFW().getSceneGraph().getFragment();
  if (!frag) return;
  vector<int> picked;
  for (size_t i = 0; i < frag->m_atomHighLight.size(); i++) {
    const int a = frag->m_atomHighLight[i];
    if (a >= 0 && a < (int)p_eval->symbols.size() &&
        frag->atomRef(a)->atomicSymbol() != "Nub")
      picked.push_back(a + 1);
  }
  if (picked.size() == 2 || picked.size() == 3) pickAtoms(picked);
}

void DensityMapPanel::drawPlaneInViewer()
{
  //  A closed map can still be computed (a scan point, a timer).
  if (!p_vizfw || !p_haveMap || !p_eval || !IsShown()) return;
  SGContainer& sg = getFW().getSceneGraph();
  double u0, u1, v0, v1;
  window(p_map.plane, p_eval->coordsAng, MARGIN, u0, u1, v0, v1);
  const double us[4] = { u0, u1, u1, u0 }, vs[4] = { v0, v0, v1, v1 };
  vector<MPoint> corners;
  for (int k = 0; k < 4; k++) {
    double p[3];
    pointOn(p_map.plane, us[k], vs[k], p);
    corners.push_back(MPoint(p[0], p[1], p[2]));
  }
  StyledPlane *sp = sg.getPlane(PLANE_NAME);
  if (!sp) sp = sg.addPlane(new SGPlane(), PLANE_NAME);
  if (!sp) return;
  SGPlane *plane = sp->getPlane();
  plane->setLabel("");
  plane->setCorners(corners);
  sp->setColor(0.0f, 0.45f, 0.7f);
  sp->setTransparent(true);
  sp->show(true);
  plane->touch();
  p_inViewer = true;
  getFW().getViewer().refreshRenderArea();
}

//  The scene graph can lose the plane behind the panel's back (another
//  panel taking the viewer), so every repaint of the map checks it.
void DensityMapPanel::ensurePlane()
{
  if (!p_vizfw || !p_haveMap || !IsShownOnScreen()) return;
  if (!getFW().getSceneGraph().getPlane(PLANE_NAME)) drawPlaneInViewer();
}

string DensityMapPanel::layoutReport(int width)
{
  ensureInitialized();
  p_body->GetSizer()->SetDimension(0, 0, width, 760);
  string out = "layout width " + std::to_string(width) + "\n";
  bool clipped = false;
  for (wxWindowList::compatibility_iterator n = p_body->GetChildren().GetFirst(); n;
       n = n->GetNext()) {
    wxWindow *w = n->GetData();
    if (!w->IsShown()) continue;
    const wxRect r = w->GetRect();
    const bool bad = r.x < 0 || r.GetRight() >= width;
    clipped = clipped || bad;
    char buf[200];
    snprintf(buf, sizeof buf, "ctl %s x=%d y=%d w=%d h=%d %s\n",
             (const char*)wxString(w->GetClassInfo()->GetClassName()).utf8_str(),
             r.x, r.y, r.width, r.height, bad ? "clipped" : "ok");
    out += buf;
  }
  //  Options and Reset on the MO row when they fit; one reset button.
  if (p_mo && p_planeToggle && p_zoomReset && p_mo->IsShown()) {
    const int roww = p_mo->GetRect().y, optw = p_planeToggle->GetRect().y,
              rstw = p_zoomReset->GetRect().y;
    out += "optionsrow " + string(optw == roww ? "mo" : "wrapped") + "\n";
    out += "resetrow " + string(rstw == roww ? "mo" : "wrapped") + "\n";
    out += "offsetrow " + string(p_offset->IsShown() ? "shown" : "hidden") + "\n";
  }
  out += clipped ? "layout clipped\n" : "layout ok\n";
  p_body->Layout();
  return out;
}

void DensityMapPanel::removePlaneFromViewer()
{
  if (!p_inViewer || !p_vizfw) return;
  p_inViewer = false;
  SGContainer& sg = getFW().getSceneGraph();
  if (sg.getPlane(PLANE_NAME)) sg.deletePlane(PLANE_NAME);
  getFW().getViewer().refreshRenderArea();
}

string DensityMapPanel::state() const
{
  char buf[256];
  string s;
  s += "have " + string(p_haveMap ? "1" : "0") + "\n";
  s += "shown " + string(IsShown() ? "1" : "0") + "\n";
  s += "fill " + string(p_canvas && p_canvas->fill() ? "1" : "0") + "\n";
  s += "resetbutton " + string(p_zoomReset && p_zoomReset->IsEnabled() ? "1" : "0") + "\n";
  s += "draw3d " + string(p_draw3D && p_draw3D->GetValue() ? "1" : "0") + "\n";
  if (p_mo && p_spin)
    s += "mo " + std::to_string(p_mo->GetValue()) +
         (p_spin->GetSelection() == 1 ? " beta\n" : " alpha\n");
  s += "why3d " + p_why3D + "\n";
  s += "maps " + std::to_string(p_mapCount) + "\n";
  s += "perpbutton " + string(p_perp && p_perp->IsShown() ? "1" : "0") + "\n";
  s += "status " + p_statusText + "\n";
  s += "planeinviewer " + string(p_inViewer ? "1" : "0") + "\n";
  snprintf(buf, sizeof buf, "panel %d %d\ncanvas %d %d\n", GetSize().x, GetSize().y,
           p_canvas ? p_canvas->GetSize().x : 0, p_canvas ? p_canvas->GetSize().y : 0);
  s += buf;
  if (!p_haveMap) return s;
  snprintf(buf, sizeof buf, "zoom %d window %.3f %.3f %.3f %.3f\n", p_zoomed ? 1 : 0,
           p_map.u0, p_map.u(p_map.nu - 1), p_map.v0, p_map.v(p_map.nv - 1));
  s += buf;
  s += "title " + p_map.title + "\n";
  s += "orbitals " + string(p_eval && p_eval->fromResults ? "results.h5" : "properties") + "\n";
  snprintf(buf, sizeof buf, "difference %d fragments %d colourlimit %.6g\n",
           p_map.difference ? 1 : 0, (int)p_fragments.size(), p_map.colourLimit);
  s += buf;
  s += "plane " + p_map.plane.description + "\n";
  s += "defining";
  for (const auto& k : p_map.atoms) if (k.defines) s += " " + k.label;
  s += "\n";
  s += "labelled";
  for (const string& l : densityMapLabelled(p_map)) s += " " + l;
  s += "\n";
  snprintf(buf, sizeof buf, "offset %.3f\nnormal %.4f %.4f %.4f\norigin %.4f %.4f %.4f\n"
           "grid %d %d %.3f\nrange %.6g %.6g\n",
           p_map.plane.offset, p_map.plane.n[0], p_map.plane.n[1],
           p_map.plane.n[2], p_map.plane.origin[0], p_map.plane.origin[1],
           p_map.plane.origin[2], p_map.nu, p_map.nv, p_map.step, p_map.zmin,
           p_map.zmax);
  return s + buf;
}

bool DensityMapPanel::savePng(const wxString& path, int width, int height)
{
  if (!p_canvas) return false;
  wxInitAllImageHandlers();
  wxBitmap bmp(width, height);
  wxMemoryDC dc(bmp);
  p_canvas->draw(dc, wxSize(width, height));
  dc.SelectObject(wxNullBitmap);
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

bool DensityMapPanel::exportCsv(const wxString& path)
{
  if (!p_haveMap) return false;
  IPropCalculation *calc = getCalculation();
  const string text = csv(p_map, calc ? calc->getURL().getFilePathTail() : string());
  FILE *out = fopen(path.utf8_str(), "wb");
  if (out == 0) return false;
  const bool ok = fwrite(text.data(), 1, text.size(), out) == text.size();
  return fclose(out) == 0 && ok;
}

bool DensityMapPanel::setFragments(const std::vector<std::string>& urls, string& why)
{
  ensureInitialized();
  if (!p_eval || !p_canvas || !p_show || !p_show->IsEnabled()) {
    why = "The Density Map is not available for this calculation.";
    return false;
  }
  if (!DensityFragments::attach(*p_eval, urls, why)) {
    p_fragments.clear();
    updateDiffButton();
    compute();
    return false;
  }
  p_fragments = urls;
  updateDiffButton();
  p_zoomed = false;
  compute();
  return true;
}

void DensityMapPanel::updateDiffButton()
{
  p_diff->SetLabel(p_fragments.empty() ? wxString("Difference...")
      : wxString::Format("Difference: %d fragment%s...", (int)p_fragments.size(),
                         p_fragments.size() == 1 ? "" : "s"));
  relayout();
}

void DensityMapPanel::chooseFragments()
{
  std::vector<std::string> chosen;
  if (!DensityFragments::choose(this, getCalculation(), p_fragments, chosen)) return;
  string why;
  if (!setFragments(chosen, why))
    wxMessageBox(wxString::FromUTF8(why.c_str()), "Density difference", wxOK | wxICON_WARNING, this);
}

void DensityMapPanel::orbitalPointChanged()
{
  if (!p_eval || !p_canvas || !p_show || !p_show->IsEnabled()) return;
  p_eval.reset(new Evaluator);
  if (!p_eval->build(getCalculation())) {
    p_canvas->say(wxString::FromUTF8(p_eval->complaint.c_str()));
    p_haveMap = false;
    removePlaneFromViewer();
    release3D();
    return;
  }
  string ignored;
  if (!DensityFragments::attach(*p_eval, p_fragments, ignored)) p_fragments.clear();
  const int n = std::max(1, p_eval->orbitals(false));
  p_mo->SetRange(1, n);
  p_mo->SetValue(std::min(p_mo->GetValue(), n));
  p_spin->Show(p_eval->unrestricted);
  updatePrincipalPlanes();
  fillAtomLists();
  syncControls();
  compute();
  Layout();
  if (IsShown()) drawPlaneInViewer();
  //  The surface is the old point's.  Later: the MOs panel may still have to
  //  rebuild its table for this point.
  if (p_drew3D)
    CallAfter([this]() {
      MoPanel *mo = moPanel();
      if (p_drew3D && mo && mo->hasFocus()) drawIn3D();
    });
}
