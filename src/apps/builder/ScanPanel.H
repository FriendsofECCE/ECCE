#ifndef SCANPANEL__H
#define SCANPANEL__H

#include "PlaybackLoop.H"
#include <string>
#include <vector>
#include <wx/timer.h>
#include "VizPropertyPanel.H"
#include "util/EnergyUnitChoice.H"

class wxCheckBox;
class wxChoice;
class wxTextCtrl;
class wxGrid;
class wxRadioButton;
class wxGridEvent;
class Fragment;
class TaskJob;
class wxStaticText;
class PlaybackControl;
class PlaybackExtras;
class XYPlotCanvas;
class OptionsFold;

/**
 * Relaxed scan (#393): energy of each optimised scan point, relative to the
 * lowest, against the scanned coordinate; a click on a point shows its
 * structure in the viewer, and a button starts a calculation from it (#410).
 */
class ScanPanel : public VizPropertyPanel
{
   DECLARE_DYNAMIC_CLASS(ScanPanel)

   public:
      ScanPanel();
      ScanPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ScanPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ScanPanel");
      virtual ~ScanPanel();

      /** "Relaxed Scan" for a calculation that optimises, "Rigid Scan" for an Energy run (#818). */
      virtual bool isRelevant(IPropCalculation *propCalc) const;

      virtual int minimumHeight() const { return 320; }
      virtual int openingHeight() const { return 400; }

      /** Graph or table, as the Show choice does (and remembered). For scripts and tests. */
      void setTableView(bool table);

      /** "table=<0|1> plotShown=<0|1> gridShown=<0|1> plotH=<px> gridH=<px>". For tests. */
      std::string viewState() const;
      /// The Show switch, the panel and its top row on screen (test hook).
      std::string switchPlace() const;

      /** Number of scan points shown. */
      int points() const { return (int)p_coord.size(); }

      /**
       * What a click on plot point <index> does; returns the SCANGEOM frame
       * shown, or -1 if the point has no structure.
       */
      int clickPoint(int index) { return selectPoint(index); }

      /** Step the playback control: "first", "prev", "next", "last"; the point now selected. */
      int step(const std::string& which);

      /** Playback delay (ms per step) and Loop, as the controls do. For scripts and tests. */
      void setPlaybackSpeed(const std::string& name);
      std::string playbackSpeed() const;
      void setPlaybackRepeat(playbackloop::Repeat r);
      playbackloop::Repeat playbackRepeat() const;

      /** The points shown by <ticks> playback ticks from the first, without timers. */
      std::vector<int> playOrder(int ticks);
      /** Play or Stop, as clicked (for tests). */
      void pressPlay(bool on);

      /** The selected point (plot marker, table row, playback), -1 if none. */
      int selectedPoint() const { return p_selected; }

      /** What a click on table row <index> does. */
      void selectRow(int index);

      /** The plot marker's point, -1 if none. */
      int markerPoint() const;
      /** The row marked as the one the one-point results are of, -1 if none. */
      int propertiesMark() const;

      /** The row selected in the table, -1 if none. */
      int selectedRow() const;

      /** The status line next to the playback buttons. */
      wxString status() const;

      /** New calculation from point <index> (default: the clicked one); URL or "". */
      std::string newCalcFromPoint(int index = -1);
      /** Which run type the new calculation has, and which to choose. */
      static wxString nextRunType(const std::string& url);

      std::string counterpoiseSinglePoints(bool launch, std::string& why);
      std::string counterpoiseColumn();

      /** The scan as CSV; false if the file cannot be written. */
      bool exportCsv(const wxString& path, EnergyUnitChoice::Unit unit);

      /** Rebuilds from the calculation's current scan properties. */
      virtual void refresh();

      /**
       * Fit Morse (#858) on or off; window in the panel's energy unit above
       * the lowest point, 0 for every bound point.  Returns the state line
       * of the hook: "ok re=... De_eV=..." or "error <text>" or "off".
       */
      std::string setMorse(bool on, double window = 0);
      /** The fit's report as shown in the panel's text box. */
      wxString morseText() const;

      /** Zero mode: lowest, largest or first; false for an unknown mode. */
      bool setZero(const std::string& mode);
      /** The plot's x axis: "coordinate" (default) or "step"; false if neither. */
      bool setXAxis(const std::string& mode);
      void setJoin(bool on);
      void setSmallMultiples(bool on);

      /** Scans beside this one, for backwards-compatible short script names. */
      std::vector<std::string> compareCandidates();
      /** Compare calculation URLs, local paths, or sibling names; validates before changing. */
      bool setCompared(const std::vector<std::string>& names, std::string& complaint);

      /** The plot as a PNG on white. */
      bool savePng(const wxString& path, int width, int height);

   protected:
      void fill();
      void showUnit();
      void OnUnit(wxCommandEvent& event);
      void OnExport(wxCommandEvent& event);
      void OnNewCalc(wxCommandEvent& event);
      void OnRow(wxGridEvent& event);
      void OnView(wxCommandEvent& event);
      void showView(bool table);
      void OnPlayback(wxCommandEvent& event);
      void OnMorse(wxCommandEvent& event);
      void OnCompare(wxCommandEvent& event);
      void runFit();
      void OnComparisonOptions(wxCommandEvent& event);
      void rebuildCurves();
      void drawCurves();
      void markPoint(int index);
      virtual void receiveFocus();
      virtual void loseFocus();
      virtual bool isPlaying() const override;
      int showPoint(int index);
      /** Show point <index> and move the plot marker, table row and playback to it. */
      int selectPoint(int index);
      void setStatus(const wxString& text);

      DECLARE_EVENT_TABLE()

   private:
      std::string scanSnapshot() const;
      void readCounterpoise();
      bool writePointOrbitals(TaskJob *copy, const Fragment& frag);
      void setCounterpoiseNote(const std::string& text);
      std::vector<double> p_cp, p_cpRaw;
      std::vector<int> p_cpOff;       // points whose complex energy is not the scan's
      std::string p_cpNote;
      wxStaticText *p_cpNoteText = nullptr;
      int p_cpNoteWidth = -1;
      wxTimer p_cpTimer;
      std::vector<double> p_coord;
      std::vector<double> p_hartree;
      std::vector<int> p_rowPoint;   // table row -> scan step
      int rowOf(int point) const;
      std::string p_coordUnit;
      std::vector<int> p_frame; // plot point -> SCANGEOM frame, -1 if none
      int p_selected;           // last clicked point, -1 if none
      OptionsFold *p_options = nullptr;   // parent of the less-used controls
      wxChoice *p_unit;
      EnergyUnitChoice::Unit p_shownUnit = EnergyUnitChoice::DEFAULT_UNIT;  // of the window field
      XYPlotCanvas *p_plot;
      wxGrid *p_grid;
      wxRadioButton *p_graph;   // the Show switch: Graph or Table
      wxRadioButton *p_table;
      wxStaticText *p_status;
      PlaybackControl *p_playback;
      PlaybackExtras *p_extras;
      int p_delay;
      bool p_syncing;           // selectPoint is moving the row; ignore its event
      wxCheckBox *p_morse;
      wxTextCtrl *p_window;
      wxStaticText *p_windowUnit;
      wxTextCtrl *p_morseText;
      std::string p_morseState;  // the hook's line for the last fit
      std::vector<double> p_fitR, p_fitE;   // fitted curve, A and Hartree
      wxChoice *p_zero = nullptr;
      wxChoice *p_xaxis = nullptr;
      wxCheckBox *p_join = nullptr, *p_small = nullptr;
      wxWindow *p_plotArea = nullptr;
      std::vector<XYPlotCanvas*> p_plots;
      struct Compared {
        std::string name, url, elements;
        std::vector<double> coord, hartree, start;
        std::vector<int> ownPoint;
        std::vector<int> step;             // scan step per point, from 0
        std::vector<std::string> source;   // its calculation, in a joined curve
        void arrange(bool degrees, bool sorted);
        double firstEnergy = 0;
        bool interaction = false;
      };
      double plotX(const Compared& c, size_t j) const;
      bool byStepAxis() const;
      Compared readScan(IPropCalculation *calc) const;
      double referenceEnergy(const Compared& c) const;
      std::vector<Compared> p_curves;
      std::vector<Compared> p_compared;
};

/**
 * CSV text: '#' header lines, then coordinate, absolute energy in hartree
 * and relative energy in the unit given.  Numbers use the C locale.
 */
std::string scanCsv(const std::vector<double>& coord,
                    const std::vector<double>& hartree,
                    const std::string& coordUnit, EnergyUnitChoice::Unit unit,
                    const std::string& calculation);

#endif
