#ifndef NMODEPANEL__H
#define NMODEPANEL__H

#include <memory>
#include <vector>
#include "wxgui/TearableContentProvider.H"
#include "util/Listener.H"

#include "NModesGUI.H"
#include "SpectrumCanvas.H"
#include "tdat/VibAnalysis.H"
#include "tdat/VibPed.H"

#include <wx/frame.h>
#include <wx/weakref.h>
#include <wx/dialog.h>

class wxCheckBox;
class wxToggleButton;
class wxRadioButton;
class wxButton;
class wxWrapSizer;
class wxGrid;
class wxTextCtrl;
class PropVector;

/**
 * A panel for viewing normal mode animations and vectors.
 */
class NModePanel : public NModesGUI,
                   public TearableContentProvider,
                   public SpectrumClickTarget,
                   public ecce::Listener
{
   DECLARE_DYNAMIC_CLASS(NModePanel)
   DECLARE_EVENT_TABLE()

   enum MenuIds {GRAPH=9740, TABLE };

   static const wxWindowID ID_SLIDER;

   public:
      //  Test hook: the small-imaginary-mode note (#1042).
      bool softNoteShown() const { return p_softNote && p_softNote->IsShown(); }
      wxString softNoteText() const { return p_softNote ? p_softNote->GetLabel() : wxString(); }
      //  Test hook: the frequencies seen without a click or a scroll (#1568).
      wxString visibleFrequencies();
      //  The height the panel's other controls leave for the spectrum.
      int spectrumRoom();
      NModePanel();
      NModePanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="NModeVizPropertyPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="NModeVizPropertyPanel");
      virtual ~NModePanel();
      int getSelectedMode() const;
      void selectMode(int index);
      void showMode(int index);
      void processStep(int step);
      void nextStep();
      void previousStep();
      void start();
      void stop();
      /// Upper end of the slider: arrow length in Vector, amplitude in
      /// Animation (beyond 1.5 the molecule flies apart).
      static constexpr double MAX_SCALE = 5.0;
      static constexpr double MAX_AMPLITUDE = 1.5;
      double maxScale();
      double sliderValue();
      void restoreHome();
      /// A value typed into the slider's field, as the panel then uses it.
      double typeScale(double value);
      /** Space in the viewer: pause or resume a running Animation.
          False, and nothing done, when no animation is running or paused. */
      bool togglePause();
      bool isAnimating() const { return p_animating; }
      bool isPaused() const { return p_paused; }
      virtual bool isPlaying() const override { return p_animating || p_paused; }
      int animationDelay();
      bool isGraphShown();

      void showAnimationMode();
      void showVectorMode();
      void updateVectors();
      void showTable();
      void showGraph();

      /** Room for the compact spectrum, not just a grip. */
      virtual int minimumHeight() const { return 360; }
      virtual int openingHeight() const { return 440; }

      virtual void receiveFocus();
      virtual void loseFocus();

      /** A peak in the spectrum was clicked: select and animate that mode. */
      virtual void modeClicked(int mode);

      /** The spectrum as CSV (#392); false if the file cannot be written.
          The curve covers the data's full wavenumber range at 1 cm-1.
          Without that kind the first there is is written: ask hasSpectrum(). */
      bool exportSpectrumCsv(const wxString& path, VibKind kind);
      bool hasSpectrum(VibKind kind) const;

      /** Test hook (#445): a left click on mode `mode` (0-based) in the
          graph; `mismatch` gets the share of canvas pixels on screen that
          differ from the layout the click is tested on, `selected` the
          mode selected afterwards.  False if the graph is hidden or the
          mode has no stick. */
      bool scriptSpectrumClick(int mode, double *mismatch, int *selected);
      wxString scriptSpectrumFactor(const wxString& text);

      /** Another calculation of the same folder as a second curve in the
          spectrum (#173); "" removes it.  False if there is no such
          calculation with IR or Raman data. */
      bool compareWith(const string& name);
      /** The same with several (#562), at most VibSpectrum::MAX_COMPARE;
          these replace the ones drawn.  False, and nothing changed, if one
          of them has no spectrum. */
      bool compareWith(const vector<string>& names);

      /** Spectrum extras (#707).  An experimental spectrum from a CSV file
          (kind "auto", "absorbance" or "transmittance"), read by
          ecce-spectrum --parse-exp; "" as path removes it.  The difference
          curve (the compared calculation minus this one) on or off.  A
          zoom to [lo, hi] cm-1. */
      bool importExperimental(const string& path, const string& kind,
                              wxString *error = 0);
      void setShowDifference(bool on);
      void zoomSpectrum(double lo, double hi);
      VibKind spectrumKindShown() const;

      /** The Mode composition window (#486): a read-only assignment table.
          chBends -1 takes the remembered state of "Include C-H bends",
          0/1 sets it.  False, with `error` set, if the calculation has no
          modes. */
      bool showComposition(int chBends, wxString *error = 0);
      /** Match this calculation's bands with another one's in the same
          folder (#707) by ecce-bandshift and show the table; `atoms` is the
          tool's --atoms ("" = all, needs equal atom counts).  False, with
          `error` set, if it could not be done. */
      bool matchBands(const string& other, const string& atoms,
                      wxString *error = 0);
      /// The rows of the band table as shown, tab-separated, one per line.
      wxString bandTableText() const;
      /// Click a row of the band table; returns the mode now selected (1-based).
      int scriptBandClick(int row);
      /// New calculation(s) next to this one, the structure displaced along
      /// mode (0-based row; -1 = all imaginary modes) by `amplitude`
      /// Angstrom at the largest atom (0: ecce-displace's default, larger
      /// for a soft mode, #1072), sign "+", "-" or "both" (#618).
      /// Returns "" and the new calculations' URLs, or the reason it failed.
      string displaceCalculation(int mode, double amplitude, const string& sign,
                                 vector<string> *urls = 0);
      void displaceDialog();

      /** Colour the spectrum by the share of each mode in the atoms
          (0-based) selected in the viewer; fewer than two clears it.
          Returns the key text shown ("" when cleared).  Also called by the
          viewer's selection events. */
      std::string highlightAtoms(const std::vector<int>& atoms);

      virtual void eventMCB(const ecce::Event& event);

      /** Test hook (#486): the composition table as text ("coords" line,
          then one line per mode); optionally the window's picture. */
      bool scriptComposition(int chBends, const wxString& textPath,
                             const wxString& pngPath);

      /** The structure in the viewer is the one these modes belong to:
          as many atoms as the modes, of the calculation's elements. */
      bool modesApply();

   protected:
      bool checkStructure();
      void initialize();
      void setSlider();
      void fillTable();
      /** Irreps and descriptions of the modes (VibAnalysis) into p_vib. */
      void analyseModes();
      /** The potential energy distribution (#486) from the stored Hessian:
          here when small, on a thread above ~40 atoms; applyPed() puts the
          numbers into the Mode column, the window and the spectrum. */
      void startPed();
      void applyPed();
      /** Mode column width and text for the grid's current width. */
      void fitModeColumn();
      void showModeDetail(int row);
      /** Sets a description label to `text`, wrapped to two lines at its width. */
      void wrapAll(wxStaticText *label, const std::vector<wxString>& parts);
      void wrapText(wxStaticText *label, const wxString& full);
      static void setWrapped(wxStaticText *label, const std::vector<wxString>& parts);
      void dumpTableIfRequested();
      void dumpCompositionIfRequested();
      bool compositionRows(bool chBends, VibComposition& comp,
                           vector<double>& freqs, wxString *error);
      void fillComposition();
      wxString compositionText(char sep) const;
      wxString cellTip(int row, int col) const;
      void OnGridMotion(wxMouseEvent& event);
      void OnLabelMotion(wxMouseEvent& event);
      bool fillGraph();
      void createSpectrumPane();
      void openSpectrumWindow();
      void dumpSpectrumIfRequested();
      void exportSpectrumDialog(const wxString& path = wxString());
      void compareDialog();
      void syncCompareWindow();
      wxWeakRef<wxDialog> p_compareWin;      // the open "Compare" list, if any
      void matchBandsDialog(IPropCalculation *other);
      /** Remove every other spectrum: the comparison, the difference and the experimental curve. */
      void removeOtherSpectra();
      bool hasOtherSpectra() const { return !p_compare.empty() || !p_expX.empty(); }
      /** The panel's own layout: view toggle, viewer group, bottom row. */
      void buildLayout();
      /** The notes, the table and the controls need more than a low pane. */
      virtual bool scrollsWithoutPlot() const override { return true; }
      void syncViewControls();
      void showStyle(bool animation);
      void importExperimentalDialog();
      bool writeModesFile(IPropCalculation *calc, const string& path,
                          wxString *error);
      vector<IPropCalculation*> comparableCalculations(bool needSpectrum = true);
      void createWindowControls(wxWindow *pane, wxBoxSizer *col);
      void applySpectrumSettings(wxTextCtrl *width = nullptr, wxTextCtrl *factor = nullptr);
      void updateVectors(int mode,
                         float amplitude,
                         bool sign,
                         string color);


      virtual wxWindow* GetTearableContent();

      void OnMenuClick( wxCommandEvent& event );
      void OnMenuButtonClick( wxCommandEvent& event );
      void OnTextctrlNmodeDelayEnter( wxCommandEvent& event );
      void OnButtonNmodeVeccolorClick( wxCommandEvent& event );
      void OnEndSliderMotion(wxScrollEvent& event);
      void OnSliderTextEnter(wxCommandEvent& event);
      void OnRadioboxSelected( wxCommandEvent& event );
      /** Graph-or-table for the frequency list (ID_RADIOBOX_NMODE_DATAVIEW). */
      void OnDataViewSelected( wxCommandEvent& event );
      void OnRadioboxUpdateUI( wxUpdateUIEvent& event );
      void OnModeSelection( wxGridEvent& event );
      void OnCheckboxNmodeVecsignClick( wxCommandEvent& event );
      void OnTimer( wxTimerEvent& event );

   private:

      /* The report oriented table showing modes */
      wxGrid *p_grid;  
      SpectrumCanvas *p_spectrum;
      bool p_spectrumDumped = false;
      wxWeakRef<wxFrame> p_spectrumFrame;        // "Open in window"
      wxWeakRef<SpectrumCanvas> p_spectrumPop;
      wxWeakRef<wxFrame> p_compFrame;            // Mode composition (#486)
      wxGrid *p_compGrid = 0;
      wxWeakRef<wxFrame> p_bandFrame;            // Matched bands (#707)
      wxGrid *p_bandGrid = 0;
      vector<double> p_expX, p_expY;             // experimental spectrum (#707)
      string p_expLabel;
      bool p_showDiff = false;
      wxToggleButton *p_viewSpectrum = 0, *p_viewTable = 0;
      //  The page asked for (preference or a click) and the page shown can
      //  differ: a low panel shows the table instead of the spectrum (#1568).
      bool p_wantGraph = true;
      bool p_insist = false;          // Spectrum was clicked: shown however low
      wxSizer *p_noRoomRow = 0;       // the note above the table when low
      void applyView();
      bool spectrumFits();
      wxButton *p_exportBtn = 0;
      wxRadioButton *p_animRadio = 0, *p_vecRadio = 0;
      wxCheckBox *p_showCheck = 0;
      wxBoxSizer *p_viewerRow = 0;
      wxStaticText *p_bandNote = 0;
      wxCheckBox *p_compCH = 0;
      std::vector<int> p_picked;          // atoms selected in the 3-D view, 0-based
      wxStaticText *p_compNote = 0;
      void fitCompColumn();
      std::shared_ptr<VibPedResult> p_ped;       // null: none (yet)
      bool p_pedBusy = false;
      //  Copies in, result out: all the worker has. Its timer is the panel's.
      struct PedJob;
      std::shared_ptr<PedJob> p_pedJob;
      wxTimer *p_pedTimer = 0;
      void finishPed(bool ok, const std::shared_ptr<VibPedResult>& result);
      wxStaticText *p_compIntro = 0;
      wxString p_pedWhy;                         // one sentence: which measure and why
      vector<string> p_shortLabels;              // the symmetry description, before the PED
      vector<string> p_compLabels;               // short label per mode, as in the table
      VibComposition p_comp;
      vector<double> p_compFreqs;
      struct Compared { std::shared_ptr<VibSpectrum> spec; string name, code; };
      std::vector<Compared> p_compare;   // the other curves, in drawing order

      wxTimer *p_timer;
      std::vector<double> p_home;   // atoms as they were before the animation
      bool p_active = false;     // the panel has taken the viewer
      bool p_paused = false;     // Space stopped the timer, mode still Animation
      bool p_animating;          // from Start until Stop or a structure change

      /* scaling factor */
      SliderCombo *p_slider;

      /* currently selected row; GetSelected* methods don't work */
      int p_selectedRow;
      int p_initialMode = -1;   // the row the panel opened on, for the dump

      int         p_loopSpeed;
      int         p_currentStep;
      //  Grid columns for the optional Infrared/Raman properties, or -1
      //  when the code did not produce them. Tracked because skipping one
      //  shifts the other.
      int p_irColumn;
      int p_ramanColumn;
      int p_symColumn = -1;
      int p_modeColumn = -1;
      int p_modeUserWidth = 0;   ///< set once the user drags the Mode column
      /** ECCE's own analysis of each mode, and what the code printed. */
      VibResult p_vib;
      vector<string> p_codeSym;
      vector<wxString> p_modeFull;   // untruncated Mode cells
      //  The selected mode's frequency and description: under the table, and
      //  under the plot in the Graph view, frequency first (p_graphParts).
      wxCheckBox *p_zeroCheck = NULL; // rows of translations and rotations
      void showZeroRows();
      wxPanel *p_modeBox = NULL;      // the box around p_modeDetail
      wxStaticText *p_modeDetail = NULL;
      wxStaticText *p_graphDetail = NULL;
      wxPanel *p_graphBox = NULL;     // its own box under the plot
      std::vector<wxString> p_detailParts;
      std::vector<wxString> p_graphParts;
      wxString p_graphText;           // the box under the plot, \n between its two lines
      wxString p_detailText;          // unwrapped, for re-wrapping on a resize
      int         p_mode;
      int         p_numAnimations;
      bool        p_isValid;
      int         p_lastRadioSel;
      float       p_vecAmplitude; // varies for vector vs animation
      float       p_aniAmplitude; // varies for vector vs animation
      //  Atomic numbers of the calculation's structure, in atom order.
      vector<int> p_calcElements;
      bool        p_structureOk;
      wxStaticText *p_staleNote;
      wxStaticText *p_softNote;

};

#endif // NMODEPANEL_H

