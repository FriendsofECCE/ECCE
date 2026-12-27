#ifndef THERMOPANEL__H
#define THERMOPANEL__H

#include <memory>
#include <string>
#include <wx/scrolwin.h>
#include <wx/string.h>
#include "PropertyPanel.H"
#include "util/ThermoRun.H"

class wxChoice;
class wxGrid;
class wxStaticText;
class wxTextCtrl;
class wxTimer;

/**
 * Thermochemistry (#692) for a frequency calculation: H, S and G recomputed
 * by ecce-thermo from the stored frequencies with a chosen low-frequency
 * treatment, temperature and standard state, next to the values the code
 * itself printed (which are left as they are).
 */
class ThermoPanel : public PropertyPanel
{
   DECLARE_DYNAMIC_CLASS(ThermoPanel)

   public:
      ThermoPanel();
      ThermoPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ThermoPanel");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="ThermoPanel");
      virtual ~ThermoPanel();

      virtual int minimumHeight() const { return 220; }
      // Leave room below the property list for wrapped controls and the grid.
      virtual int openingHeight() const { return 460; }

      /** Test hook: set the controls (treatment by ecce-thermo name). */
      bool setChoice(const std::string& treatment, double kelvin, bool oneMolar,
                     int waitMs = 60000);
      /** Test hook: symmetry number override (0 = as used) and rotor (0 auto, 1 linear, 2 non-linear). */
      void setSymmetry(int sigma, int rotor);
      /** The notes shown above the table (symmetry line, warnings). */
      std::string noteText() const { return std::string(p_note.utf8_str()); }
      /** What the table shows: recomputed H, S, G; false if there are none. */
      bool shown(ThermoValue *v) const;
      std::string errorText() const { return p_error; }
      /** Shows the running calculation's values, waiting at most this long
       *  for them; false if they are not there yet (they come later). */
      bool finish(int milliseconds);
      /** Test hook: the contributions table as shown, one "label|cell|..." line per row. */
      std::string contribText() const;
      /** Test hook: the scrolled body that holds the controls and both grids. */
      wxScrolledWindow *body() const { return p_body; }

   protected:
      /** Starts ecce-thermo for the present choices. */
      void fill();
      void show(const ThermoRunResult& result);
      /** The contributions, energies in the shared unit; nothing is recomputed. */
      void fillContributions();
      void rewrap();
      void OnChange(wxCommandEvent& event);

   private:
      wxChoice *p_treatment, *p_state, *p_rotor, *p_unit;
      wxTextCtrl *p_temp, *p_sigma;
      wxStaticText *p_text;
      wxString p_note;
      int p_wrapWidth = 0;
      wxGrid *p_grid;
      wxGrid *p_contrib;   ///< U, S, Cv by contribution (#1044)
      /** Everything but the frame scrolls vertically, so both grids keep all their rows. */
      wxScrolledWindow *p_body = nullptr;
      struct Job;
      std::shared_ptr<Job> p_job;   ///< running; empty when the table is current
      wxTimer *p_timer = nullptr;
      std::string p_error;
      bool p_have;
      ThermoValue p_value;
};

#endif
