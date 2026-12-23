#ifndef DENSITYMAPPANEL__H
#define DENSITYMAPPANEL__H

#include <memory>
#include <string>
#include <vector>

#include <wx/timer.h>

#include "tdat/DensityPlane.H"
#include "util/Listener.H"
#include "VizPropertyPanel.H"

class wxButton;
class wxChoice;
class wxRadioBox;
class wxTextCtrl;
class wxBoxSizer;
class wxSlider;
class wxScrolledWindow;
class wxSizer;
class wxSpinCtrl;
class wxCheckBox;
class wxStaticText;
class wxDC;
class DensityMapCanvas;
class MoPanel;

/**
 * The electron density, or one molecular orbital, drawn as contour lines
 * on a plane through the molecule (#215).  The numbers come from
 * DensityPlane, from the stored MO coefficients and basis, so it works
 * for every code whose MOs ECCE reads; this class only gathers the
 * options and draws.
 *
 * The plane is a point and a normal, set by atoms picked in the 3-D view
 * (three, or two for "through this bond, perpendicular to the molecular
 * plane"; the molecular plane is the first guess) or by the current view
 * ("Use this view", stored as a plane), plus an offset along the normal.
 * The plane is drawn in the viewer while the panel is shown.  The orbital
 * follows the MOs panel's selection.
 */
class DensityMapPanel : public VizPropertyPanel, public ecce::Listener
{
   DECLARE_DYNAMIC_CLASS(DensityMapPanel)

   public:
      //  The scan/IRC point whose orbitals the calculation returns changed.
      void orbitalPointChanged();
      DensityMapPanel();
      DensityMapPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Density Map");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Density Map");
      virtual ~DensityMapPanel();

      virtual bool isRelevant(IPropCalculation *propCalc) const;
      //  The MOs panel owns the orbital surface in the viewer; this one
      //  only adds its plane, and must not take the focus from it.
      virtual bool drawsInViewer() const { return false; }
      virtual void openedByUser() override;
      virtual void closedByUser() override { giveBackViewer(); }
      virtual int openingHeight() const { return 560; }
      virtual bool Show(bool show=true);

      /**
       * What the controls do, for a script or a test.  `orbital` 0 is the
       * total density; plane 0 molecular, 1 three atoms, 2 two atoms
       * perpendicular to the molecular plane, 3 the stored view (atoms
       * 1-based as labelled).  `sum` shows the sum over the orbitals
       * degenerate with `orbital`.  False if the plane or orbital is refused.
       */
      bool setView(int orbital, bool beta, int plane, int a, int b, int c,
                   bool sum = false);

      /** As picking atoms in the 3-D view does: 2 or 3 atoms, 1-based. */
      bool pickAtoms(const std::vector<int>& atoms);
      /** The offset slider, A; `drag` computes the coarse grid only. */
      bool setOffset(double angstrom, bool drag = false);
      /** "Use this view": the screen axes in the stored frame. */
      bool useView(const double right[3], const double up[3]);
      bool useCurrentView();
      /** The button under the message: the plane turned 90 degrees (the molecular plane <-> the one standing on it). */
      bool showPerpendicular();
      /** A click on plane entry N (0-3): resets the offset, picks defaults. */
      bool choosePlane(int n);
      /** Show or hide the plane controls (radio box, atoms, view); remembered. */
      void setPlaneControlsOpen(bool open);
      bool planeControlsOpen() const { return p_planeOpen; }
      /** The Fill tick (under Options): colour between the contours; remembered. */
      void setFill(bool on);
      /** The "Show each orbital in 3-D" tick (under Options); remembered. */
      void setDraw3D(bool on);
      /** The Show choice, the MO number or the spin changed as by the user. */
      void pickShow(int what);
      void stepMo(int number);
      void pickSpin(bool beta);
      /** Zoom the map about plane point (u, v), A; factor > 1 zooms in.  The
       *  window is recomputed at the same contour levels.  Interactive (the
       *  mouse wheel): a coarse grid at once, the full one when the zooming
       *  has rested (refineZoom). */
      void outerWindow(double out[4]) const;
    bool zoomAt(double u, double v, double factor, bool interactive = false);
      /** Move the zoomed window by (du, dv), A, staying on the plane;
       *  interactive as for zoomAt.  No-op when not zoomed. */
      /** The plane through the 2 or 3 atoms selected in the viewer. */
      void applySelection();
      bool panBy(double du, double dv, bool interactive = false);
      /** The full grid in place of a coarse one; no-op when it is full. */
      void refineZoom();
      /** Back to the whole plane. */
      void resetZoom();
      void resetAll();
      void updateResetButton();
      bool zoomed() const { return p_zoomed; }
      /** Plane coordinates of atom N (1-based) in the current map. */
      bool atomPoint(int n, double& u, double& v) const;
      /** Where each control sits at a given panel width, and which are clipped. */
      std::string layoutReport(int width);
      /**
       * Show the total density as a difference: this calculation minus the
       * calculations at `urls` (empty: the plain density).  False, with the
       * reason in `why`, if a fragment does not match (#726).
       */
      bool setFragments(const std::vector<std::string>& urls, std::string& why);
      const std::vector<std::string>& fragments() const { return p_fragments; }
      /** The MOs panel's selection (1-based, alpha or beta). */
      void followMo(int mo, bool beta);

      /** The picture, drawn the way the panel draws it. */
      bool savePng(const wxString& path, int width, int height);
      bool exportCsv(const wxString& path);

      /** "key value" lines for headless checks. */
      std::string state() const;

      const DensityPlane::Map& map() const { return p_map; }

      virtual void eventMCB(const ecce::Event& event);

   protected:
      virtual void initialize();
      virtual void closedWithoutFocus() override;

   private:
      void build();
      void compute(bool coarse = false, bool progressInPanel = false);
      void syncControls();
      void updatePrincipalPlanes();
      bool currentPlane(DensityPlane::Plane& plane, std::string& why);
      void onChanged();
      void onPicked();
      //  One orbital: the MOs panel draws the map's orbital as a surface.
      //  `asked`: the tick itself, which also undoes an unticked Show surface.
      void drawIn3D(bool asked = false);
      //  Take that surface away; then the panel that had the viewer before
      //  it gets it back.
      void release3D();
      void giveBackViewer();
      bool canGiveBack() const;
      void not3D(const std::string& why);
      MoPanel *moPanel() const;
      void drawPlaneInViewer();
      void removePlaneFromViewer();
      void updateOffsetLabel();
      double offsetAngstrom() const;
      void newPlane();                 // offset back to 0
      void fillAtomLists();
      void chooseBondedB();
      void onControl(wxCommandEvent& event);
      void commitOffsetField();
      void ensurePlane();
      void setCaption();
      void relayout();
      std::string zoomKey(const DensityPlane::Plane& plane, int what,
                          int orbital, bool beta) const;

      std::vector<std::string> p_fragments;
      wxButton *p_diff;
      void chooseFragments();
      void updateDiffButton();

      bool p_zoomed;
      double p_zoomWin[4], p_fullWin[4], p_levelTop;
      std::string p_zoomKey;
      wxButton *p_zoomReset;
      std::string p_statusText;
      std::unique_ptr<DensityPlane::Evaluator> p_eval;
      DensityPlane::Map p_map;
      DensityPlane::Plane p_viewPlane;
      bool p_haveMap, p_haveView, p_busy, p_inViewer, p_dragging, p_mapCoarse;
      wxTimer p_zoomRest;

      wxChoice *p_show, *p_spin, *p_atomA, *p_atomB, *p_atomC;
      wxRadioBox *p_plane;
      wxChoice *p_principal;
      std::vector<DensityPlane::Plane> p_principalPlanes;
      wxTextCtrl *p_offsetField;
      wxScrolledWindow *p_body;
      wxSizer *p_moPair, *p_offRow;
      wxStaticText *p_labelA, *p_labelB, *p_labelC, *p_caption;
      wxBoxSizer *p_atomRow, *p_viewRow, *p_moreRow, *p_fillRow;
      wxCheckBox *p_fillBox;
      wxCheckBox *p_draw3D = nullptr;
      bool p_stepping = false;   // the MOs panel is following this one
      bool p_drew3D = false;     // the surface was asked for from here
      VizPropertyPanel *p_before = nullptr;   // had the viewer; may be gone
      std::string p_why3D;       // why the last step drew nothing in 3-D
      bool p_stale = false;      // followed another panel while closed
      int p_mapCount = 0;        // maps computed, for tests
      wxButton *p_planeToggle;
      bool p_planeOpen, p_planeAuto;
      wxSpinCtrl *p_mo;
      wxSlider *p_offset;
      wxStaticText *p_status;
      wxButton *p_useView;
      wxButton *p_perp = nullptr;   // offered when the orbital is zero in the plane
      int perpendicularPlane() const;
      DensityMapCanvas *p_canvas;
};

#endif
