#ifndef GMXANALYSISPANEL__H
#define GMXANALYSISPANEL__H

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "VizPropertyPanel.H"
#include "util/MdAnalysisRun.H"
#include "util/MiniJson.H"
#include "util/EnergyUnitChoice.H"

class wxButton;
class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxComboBox;
class wxFlexGridSizer;
class wxGauge;
class wxListCtrl;
class wxStaticText;
class wxTextCtrl;
class wxTimer;
class wxTimerEvent;
class XYPlotCanvas;

/**
 * MD Analysis of a GROMACS or ECCE-MD calculation (#877, #1181): gmx rdf, energy, rms, gyrate,
 * rmsf, density and hbond on the run's stored traj.xtc, topol.tpr and ener.edr;
 * for ECCE-MD rdf, energy and density, on its eccemd.gro and without gmx.
 * The numbers are ecce-gmxanalysis's (scripts/ecce_gmxanalysis.py, --json);
 * the panel picks the groups, runs the command in the background and draws.
 */
class GmxAnalysisPanel : public VizPropertyPanel
{
   DECLARE_DYNAMIC_CLASS(GmxAnalysisPanel)

   public:
      GmxAnalysisPanel();
      GmxAnalysisPanel(IPropCalculation *calculation, wxWindow *parent,
                 wxWindowID id=wxID_ANY, const wxPoint& pos=wxDefaultPosition,
                 const wxSize& size=wxDefaultSize, long style=wxTAB_TRAVERSAL,
                 const wxString& name="GmxAnalysisPanel");
      virtual ~GmxAnalysisPanel();
      virtual bool Create(IPropCalculation *calculation, wxWindow *parent,
                 wxWindowID id=wxID_ANY, const wxPoint& pos=wxDefaultPosition,
                 const wxSize& size=wxDefaultSize, long style=wxTAB_TRAVERSAL,
                 const wxString& name="GmxAnalysisPanel");
      virtual bool isRelevant(IPropCalculation *propCalc) const;

      //  Script and test hooks (BuilderScript "gmxa ...").
      /** rdf, energy, rms, rmsf, gyrate, density or hbond; false for another. */
      bool setAnalysis(const std::string& key);
      std::string analysis() const;
      /** ref, sel, group, fit, rmax, bin, axis, slices, dens, terms, plot,
          per (atom|residue), colour (on|off), distance, angle, begin, end:
          "ok" or why not. plot: cn, correlation or a name in the list. */
      std::string setField(const std::string& name, const std::string& value);
      /** Starts the command; false (status says why) if it cannot. */
      bool run(bool add = false);
      bool busy() const { return (bool)p_job; }
      bool exportCsv(const wxString& path, EnergyUnitChoice::Unit unit = EnergyUnitChoice::KJ);
      /** The curves drawn: one line per curve, "name|x y;x y;...". */
      std::string plotDump() const;
      /** The donor-acceptor table shown, its cells "|"-separated, or empty. */
      std::string tableDump() const;
      wxString status() const;
      bool canRun() const;
      wxString resultsText() const;
      /** The --json the last run printed. */
      const std::string& lastJson() const { return p_lastJson; }
      /** The choices the group pickers offer, "|"-separated. */
      std::string groupChoices() const;
      std::string energyTerms() const;
      /** "r g b;r g b;..." of every atom while coloured by RMSF, else empty. */
      std::string atomColours();
      XYPlotCanvas *plot() const { return p_plot; }

      //  Only the RMSF colours are drawn there, and only when ticked: opening
      //  this panel must not take the viewer from another one.
      virtual bool drawsInViewer() const { return false; }

      struct Job;

   protected:
      virtual void receiveFocus();
      virtual void loseFocus();

   private:
      void build();
      std::string calcFolder();
      std::vector<std::string> command(const std::vector<std::string>& args) const;
      void startJob(const std::vector<std::string>& args, const wxString& what,
                    int kind);
      void finish(std::shared_ptr<Job> job);
      void fillPickers(const MiniJson& groups);
      /** Adds the analyses of code packs that fit this run to the choice. */
      void addOffers(const MiniJson& offers);
      /** An analysis of a code pack: its result says what to draw. */
      bool fromPack(const std::string& key) const;
      void showPlots();
      void showFields();
      /** Why the chosen analysis cannot run on this computer; empty if it can. */
      std::string blocked() const;
      /** Run is grey, and the message says why, while blocked(). */
      void updateRun();
      void redraw();
      /** The energy unit choice is there only where a number has that unit. */
      void showUnitChoice();
      bool hasEnergies() const;
      void fillTable();
      /** Ticks or unticks the colouring; false (status says why) if it cannot. */
      bool colourAtoms(bool on);
      void paintAtoms(bool on);
      std::vector<std::string> runArgs(std::string& problem);
      void setStatus(const wxString& text);
      void onAnalysis(wxCommandEvent&);
      void onRun(wxCommandEvent&);
      void onExport(wxCommandEvent&);
      void onPlotChoice(wxCommandEvent&);
      void onTimer(wxTimerEvent&);

      wxChoice *p_analysis;
      std::vector<std::string> p_keys;     // the analyses offered, in its order
      size_t p_ownKeys;                    // of them ECCE's own, before those of packs
      bool p_offered;                      // not GROMACS: p_offer says what there is
      MdAnalysisRun::Offer p_offer;
      wxStaticText *p_rmaxLabel, *p_binLabel, *p_timeLabel, *p_toLabel;   // name the units
      wxString p_timeText;                 // of p_timeLabel, for ECCE's own analyses
      wxFlexGridSizer *p_fields;
      wxComboBox *p_ref, *p_sel, *p_group;
      wxTextCtrl *p_rmax, *p_bin, *p_slices, *p_begin, *p_end, *p_distance, *p_angle;
      wxChoice *p_axis, *p_dens, *p_show, *p_unit = nullptr, *p_per, *p_against;
      wxTextCtrl *p_againstText;
      wxCheckBox *p_colour;
      wxCheckListBox *p_terms;
      wxButton *p_run, *p_export;
      XYPlotCanvas *p_plot;
      wxListCtrl *p_table;                 // hydrogen-bond pairs
      wxTextCtrl *p_results;
      wxStaticText *p_unitLabel = nullptr, *p_status, *p_showLabel;
      wxGauge *p_gauge;
      std::unique_ptr<wxTimer> p_timer;
      std::shared_ptr<Job> p_job;
      std::string p_folder, p_scratch;
      std::string p_lastJson;
      MiniJson p_result;
      std::vector<MiniJson> p_kept;   // earlier g(r) results of this calculation, kept by Add to plot
      bool p_adding;
      wxButton *p_add;
      wxTextCtrl *p_tstar;
      wxStaticText *p_tstarLabel;
      wxTextCtrl *p_qRef, *p_qSel;
      wxStaticText *p_qLabel, *p_qLabel2;
      bool p_haveResult;
      std::map<std::string, std::string> p_needsGmx;   // analysis to why, where gmx is missing
      bool p_saysWhy = false;                          // the message is one of those
      long p_started;
      wxString p_autoBegin;    // the production start put into "From" by a result
      bool p_painted;                      // atoms wear the RMSF colours
      std::vector<float> p_savedColours;   // the colours before
      int p_savedBinding;
};

#endif
