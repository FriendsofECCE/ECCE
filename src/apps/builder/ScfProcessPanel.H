#ifndef SCFPROCESSPANEL__H
#define SCFPROCESSPANEL__H

#include <string>
#include <vector>
#include "PropertyPanel.H"

class wxButton;
class wxSlider;
class wxStaticText;
class wxTextCtrl;
class PlaybackControl;
class PlaybackExtras;
class XYPlotCanvas;

/**
 * The self-consistent field step by step, for teaching: energy terms and
 * orbital levels against the step, a slider and play buttons, and what the
 * shown step did in plain words.  Reads SCFSTEPS, SCFLEVELS and SCFLEVELOCC
 * (and the BETA forms) and SCFEQUATIONS, which a run stores only when asked to.
 */
class ScfProcessPanel : public PropertyPanel
{
   DECLARE_DYNAMIC_CLASS(ScfProcessPanel)

   public:
      ScfProcessPanel();
      virtual ~ScfProcessPanel();
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ScfProcessPanel");

      int steps() const { return (int)p_steps.size(); }
      /** The shown step, from 1. */
      int step() const { return p_step + 1; }
      void showStep(int step);
      void play(bool on);
      bool playing() const;
      /** The sentences and the sum for the shown step. */
      wxString text() const { return p_words + "\n" + p_sum; }
      /** What the fold Equations says, a sentence on each line; empty for an
          output written before the engine gave it. */
      wxString equations() const { return p_equations; }
      void unfold(bool open);

   private:
      //  Hartree, as SCFSTEPS: seven terms, total, change, largest gradient.
      enum { ONE, COULOMB, EXCHANGE, XC, NUCLEAR, SOLVENT, DISPERSION, TOTAL, CHANGE, GRADIENT, COLUMNS };
      struct Levels {
        std::vector<std::vector<double> > energy;   // eV; step, level
        std::vector<double> occupation;
      };

      void OnPlayback(wxCommandEvent& event);
      void load();
      Levels levels(const char *key, const char *occupationKey) const;
      void draw();
      void wrapText();

      std::vector<std::vector<double> > p_steps;
      std::vector<Levels> p_levels;   // one, or alpha and beta
      int p_step = 0, p_delay = 800, p_wrapped = 0;
      wxString p_words, p_sum, p_equations;
      wxButton *p_fold = 0;
      wxTextCtrl *p_equationText = 0;
      wxStaticText *p_wordsText = 0, *p_sumText = 0, *p_note = 0;
      wxSlider *p_slider = 0;
      PlaybackControl *p_playback = 0;
      PlaybackExtras *p_extras = 0;
      XYPlotCanvas *p_energyPlot = 0, *p_levelPlot = 0;
};

#endif
