#ifndef DENSITYPROFILEPANEL__H
#define DENSITYPROFILEPANEL__H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "tdat/DensityPlane.H"
#include "tdat/LineProfile.H"
#include "tdat/RadialDist.H"
#include "util/Listener.H"
#include "VizPropertyPanel.H"

class wxButton;
class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxPanel;
class wxSpinCtrlDouble;
class wxSplitterWindow;
class wxProgressDialog;
class wxStaticText;
class wxTimer;
class wxTimerEvent;
class wxTextCtrl;
class XYPlotCanvas;

/**
 * The electron density and the orbitals as a plot against one length:
 * along a line through two atoms (LineProfile), or averaged over spheres
 * about one atom (RadialDist).  The main view is the total and each
 * orbital's occupation-weighted contribution, labelled by shell for an atom;
 * the numbers come from the stored MO coefficients and basis, so it works
 * for every code whose MOs ECCE reads.  This class only gathers the options
 * and draws.
 */
class DensityProfilePanel : public VizPropertyPanel, public ecce::Listener
{
   DECLARE_DYNAMIC_CLASS(DensityProfilePanel)

   public:
      //  The scan/IRC point whose orbitals the calculation returns changed.
      void orbitalPointChanged();
      DensityProfilePanel();
      DensityProfilePanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Density Profile");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Density Profile");
      virtual ~DensityProfilePanel();

      virtual bool isRelevant(IPropCalculation *propCalc) const;
      //  Only listens to the viewer's selection; the MOs panel keeps the surface.
      virtual bool drawsInViewer() const { return false; }
      virtual int minimumHeight() const { return 400; }
      virtual int openingHeight() const { return 540; }

      enum Mode { LINE, ATOM };
      enum Show { TOTAL_ALL, TOTAL_SELECTED, SELECTED, TOTAL_ONLY };

      /**
       * What the controls do, for a script or a test; false if refused.
       * Quantity names: density psi2 psi (line), radial avg (atom).
       * Show names: all totalselected selected total.
       */
      bool setMode(bool atomMode);
      /** Atoms picked in the viewer: two = a line, one = about that atom. */
      bool pickAtoms(const std::vector<int>& atoms);
      bool setAtoms(int a, int b);                    // the line, 1-based
      bool setMargin(double angstrom);
      bool setCentre(int atom);                       // 1-based
      bool setQuantity(const std::string& name);
      bool setShow(const std::string& name);
      bool setOrbitals(const std::vector<int>& mos);  // exactly these ticked
      bool setSpin(const std::string& name);          // alpha beta both
      bool setBohr(bool bohr);
      bool setCombine(bool on);
      bool setClip(bool on);                          // clip the nuclear peaks
      /** The total density as a difference from the calculations at `urls`
       *  (none: plain), #726; false and `why` if a fragment does not match. */
      bool setFragments(const std::vector<std::string>& urls, std::string& why);
      const std::vector<std::string>& fragments() const { return p_fragments; }
      bool setXAxis(const std::string& name);         // linear sqrt log (atom mode)
      bool setYAxis(const std::string& name);         // linear log
      bool setShift(double angstrom, bool outOfPlane);  // sideways, line mode
      bool setCylinder(double angstrom);              // plane integral radius, 0 = whole plane
      bool zoom(const std::string& what);             // whole fit in out
      bool setMoreOpen(bool open);                    // the folded controls
      /** Which controls are visible, with rectangles, at a panel width (hook/test). */
      std::string layoutReport(int width);

      /** The orbital chosen in the MO list or MO Diagram: shown alone. */
      void followMo(int mo, bool beta);

      bool savePng(const wxString& path, int width, int height);
      bool exportCsv(const wxString& path);

      /** Blocks until a running average has been drawn (hooks and tests only). */
      void waitForCompute(long cancelAfterMs = -1);
      bool p_progressShown = false;        // the progress dialog appeared (hooks)

      /** Show point `index` of curve `curve` in the 3-D view (a click in the plot
       *  does this); a second one moves the marker, false removes it. */
      bool markPoint(int curve, int index);
      void clearMarker();

      /** "key value" lines for headless checks. */
      std::string state() const;

   protected:
      virtual void initialize();
      virtual void eventMCB(const ecce::Event& event);

   private:
      void build();
      void fillOrbitals();
      void chooseDefaults();
      void fillQuantities(bool resetShow = false);
      void recompute();
      //  The curves (line and atom average) are computed on a worker thread;
      //  a result is drawn only while its job is still the current one.
      struct AverageJob;
      void startJob(const wxString& message, std::function<bool(AverageJob&)> work,
            std::function<void(AverageJob&)> finish);
      void cancelAverage();
      void finishAverage(const std::shared_ptr<AverageJob>& job);
      static void deliver(std::shared_ptr<DensityProfilePanel*> alive,
            std::shared_ptr<AverageJob> job);
      void onTimer(wxTimerEvent& event);
      void applySelection();
      bool applyPick(const std::vector<int>& atoms);
      void startRanking(bool bohr);
      void onControl(wxCommandEvent& event);
      void syncControls();
      bool densityLike() const;
      std::string showName() const;
      void selectShow(const std::string& name);
      void ensureSelection();
      void remember() const;

      std::shared_ptr<DensityPlane::Evaluator> p_eval;   // the worker keeps its own reference
      std::shared_ptr<AverageJob> p_job;
      std::shared_ptr<AverageJob> p_deferred;    // finished during the dialog's Update
      std::shared_ptr<DensityProfilePanel*> p_alive;     // nulled in the destructor
      std::unique_ptr<wxTimer> p_timer;
      std::unique_ptr<wxProgressDialog> p_progress;
      bool p_inProgressUpdate;
      std::vector<std::string> p_shell;          // "2s" of an atom's occupied MOs
      std::vector<std::string> p_sym;            // the code's symmetry labels
      bool tagsUnique() const { return !p_shell.empty(); }
      const std::vector<std::string>& tags() const { return p_shell.empty() ? p_sym : p_shell; }
      std::vector<int> p_occupied;               // 1-based
      std::vector<double> p_axis;
      //  What the last computation was drawn from, to turn a plot x into a place.
      bool p_lastAtomMode = false;
      LineProfile::Line p_lastLine;
      double p_lastCentre[3] = {0, 0, 0};
      double p_axisToAng = 1.0;
      wxString p_resultText;
      bool p_marked = false;
      double p_markAt[3] = {0, 0, 0}, p_markRadius = 0;   // radius > 0: a shell about the centre
      std::vector<RadialDist::Curve> p_shown;
      std::vector<LineProfile::Mark> p_marks;
      double p_sumError;                         // negative: not applicable
      double p_sumPeak;
      bool p_ok, p_busy, p_atomsOnly;
      std::vector<std::string> p_fragments;
      wxButton *p_diff = nullptr;
      void chooseFragments();
      bool differenceOn() const;                 // fragments set and a density is plotted
      bool p_ranked = false;                     // the ranking for this recompute is done
      bool p_autoActive;                         // Total + the largest contributors
      wxString p_autoNote;
      bool p_showDensityList;                    // which Show list is in the choice
      bool p_moreOpen;

      wxChoice *p_mode, *p_atomA, *p_atomB, *p_centre, *p_quantity, *p_show,
               *p_spin, *p_unit, *p_xaxis, *p_yaxis, *p_shiftDir;
      wxSpinCtrlDouble *p_margin, *p_shift, *p_cylinder = nullptr;
      wxStaticText *p_labelCylinder = nullptr;
      wxPanel *p_more;
      wxButton *p_moreButton, *p_whole = nullptr;
      wxSplitterWindow *p_outer, *p_inner;
      wxStaticText *p_labelXAxis, *p_labelYAxis;
      wxStaticText *p_labelA, *p_labelB, *p_labelCentre, *p_labelMargin;
      wxCheckListBox *p_list;
      wxCheckBox *p_combine, *p_clip;
      wxTextCtrl *p_text;
      XYPlotCanvas *p_plot;
};

#endif
