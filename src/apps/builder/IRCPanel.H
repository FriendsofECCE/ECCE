#ifndef IRCPANEL__H
#define IRCPANEL__H

#include "PlaybackLoop.H"
#include <string>
#include <vector>
#include "VizPropertyPanel.H"
#include "util/EnergyUnitChoice.H"
#include "IRCJoin.H"

class wxChoice;
class wxGridEvent;
class wxRadioBox;
class wxStaticText;
class wxGrid;
class PlaybackControl;
class PlaybackExtras;
class XYPlotCanvas;
class OptionsFold;

/**
 * IRC path (#417): energy relative to the first point against the reaction
 * coordinate; a click on a point shows its structure in the viewer.
 */
class IRCPanel : public VizPropertyPanel
{
   DECLARE_DYNAMIC_CLASS(IRCPanel)

   public:
      IRCPanel();
      IRCPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="IRCPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="IRCPanel");
      virtual ~IRCPanel();

      virtual int minimumHeight() const { return 320; }
      virtual int openingHeight() const { return 400; }

      /** Number of scan points shown. */
      int points() const { return (int)p_coord.size(); }

      /**
       * What a click on plot point <index> does; returns the IRCGEOM frame
       * shown, or -1 if the point has none (the TS, or no usable frames).
       * For scripts and tests.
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

      /** "Show MO while playing" as the check box does. For scripts and tests. */
      void setShowMo(bool on);
      bool showMo() const;
      /** False when the calculation has no per-point orbitals to follow. */
      bool showMoAvailable() const;

      /** The ORBENG index (0-based) of the orbital followed to the selected point, -1 if none. */
      int followedMo() const { return p_followMo; }

      /** Draws the orbital surface a skipped tick left pending, now. For tests. */
      void flushFollow();

      /** The selected point (last click, row or playback step), -1 if none. */
      int selectedPoint() const { return p_selected; }

      /** A click on table row <index>. For scripts and tests. */
      void selectRow(int index);

      /** The selected table row, -1 if none. */
      int selectedRow() const;

      /** The point marked in the plot, -1 if none. For scripts and tests. */
      int markerPoint() const;
      /** The row marked as the one the one-point results are of, -1 if none. */
      int propertiesMark() const;

      /** Axis labels, table headers and the hover readout of point <index>, " | " apart. For tests. */
      std::string axisText(int index) const;

      /** The status line below the panel.  For scripts and tests. */
      std::string statusText() const;

      /** Graph or table, as the Show choice does. For scripts and tests. */
      void setTableView(bool table) { showView(table); }

      /** New calculation from point <index> (default: the clicked one); URL or "". */
      std::string newCalcFromPoint(int index = -1);

      /**
       * Adds another IRC calculation (URL, local path or a name beside this one)
       * after the path so far; a step whose end meets neither end is added only
       * with <acceptGap>.  <message> says what was done or why not.
       */
      bool addStep(const std::string& calc, bool acceptGap, std::string& message);

      /** Takes the last joined step off again; false (and why) if none is left to remove. */
      bool removeStep(std::string& message);

      /** Steps joined so far (1: this calculation only). */
      int steps() const { return p_isJoined ? (int)p_joined.stepNames.size() : 1; }

      /** The names drawn at stationary points, "point:name" separated by "; ". */
      std::string markText() const;

      /** The plot as a picture; false if it cannot be written. */
      bool savePng(const wxString& path, int width, int height);

      /** The path as CSV; false if the file cannot be written. */
      bool exportCsv(const wxString& path, EnergyUnitChoice::Unit unit);

      /** Rebuilds from the calculation's current IRC properties. */
      virtual void refresh();

   protected:
      void fill();
      void OnUnit(wxCommandEvent& event);
      void OnExport(wxCommandEvent& event);
      void OnNewCalc(wxCommandEvent& event);
      void OnAddStep(wxCommandEvent& event);
      void OnRemoveStep(wxCommandEvent& event);
      void OnPicture(wxCommandEvent& event);
      void OnRow(wxGridEvent& event);
      void OnView(wxCommandEvent& event);
      void OnPlayback(wxCommandEvent& event);
      virtual void receiveFocus();
      virtual void loseFocus();
      virtual bool isPlaying() const override;
      int selectPoint(int index);
      int showPoint(int index);
      void followMo(IPropCalculation *calc, int oldPoint);
      void drawFollowed();
      void showView(bool table);
      int showJoined(int index);

   private:
      DECLARE_EVENT_TABLE()
      std::vector<double> p_coord;
      std::vector<double> p_hartree;
      std::string p_coordUnit;
      int p_selected = -1;      // last clicked point
      std::vector<int> p_frame; // plot point -> IRCGEOM frame, -1 if none
      OptionsFold *p_options = nullptr;
      wxChoice *p_unit;
      XYPlotCanvas *p_plot;
      wxGrid *p_grid;
      wxRadioBox *p_view;
      wxStaticText *p_status;
      PlaybackControl *p_playback;
      PlaybackExtras *p_extras;
      int p_delay;
      bool p_stepping = false;  // a playback tick or step button, not a click
      std::vector<double> p_followRow;  // coefficients of the followed MO
      int p_followPoint = -1;           // table index p_followRow belongs to
      int p_followMo = -1;
      int p_pendingMo = -1;             // surface not yet drawn
      bool p_drawQueued = false;
      bool p_syncing = false;   // plot/table selection echo
      bool p_isJoined = false;
      ircjoin::Joined p_joined; // several IRC steps as one path (#1147)
      ircjoin::Step p_firstStep;
      std::vector<std::string> p_marks;
      wxStaticText *p_joinInfo = nullptr;
};

/**
 * CSV text: '#' header lines, then coordinate, absolute energy in hartree
 * and energy relative to the first point of the path in the unit given.  Numbers use the C locale.
 * A joined path (#1147) gives <step> (1, 2, ...) and <names> for two more columns.
 */
std::string ircCsv(const std::vector<double>& coord,
                   const std::vector<double>& hartree,
                   const std::string& coordUnit, EnergyUnitChoice::Unit unit,
                   const std::string& calculation,
                   const std::vector<int>& step = std::vector<int>(),
                   const std::vector<std::string>& names = std::vector<std::string>());

/**
 * Plot point -> IRCGEOM frame for a Gaussian path (frames: FORWARD points
 * nearest the TS first, then REVERSE).  All -1 unless the frame count is
 * the number of points off the TS; the TS point never has a frame.
 */
std::vector<int> ircFrameMap(const std::vector<double>& coord, int frames);

#endif
