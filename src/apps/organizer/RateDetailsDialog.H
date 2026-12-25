#ifndef RATEDETAILSDIALOG_HH
#define RATEDETAILSDIALOG_HH

#include <memory>
#include <string>

#include <wx/dialog.h>
#include <wx/timer.h>

#include "util/RateRun.H"

class wxButton;
class wxGauge;
class wxTextCtrl;
class ewxGrid;
class XYPlotCanvas;

/**
 * The Rate box's Temperature range... window (#872, #330): ecce-rate over a
 * range as an Arrhenius plot and a table, with the fits, and Save as CSV.
 * ecce-rate runs beside the window, which stays usable meanwhile.
 */
class RateDetailsDialog : public wxDialog
{
public:
  /// req.temperatures: LOW:HIGH:STEP fills the fields, anything else the default range.
  RateDetailsDialog(wxWindow *parent, const RateRequest& req);

  /// For the test hook: waits for the run, then says what the window shows.
  std::string report();
  /// Writes the shown range with `ecce-rate --csv`; the text area says the outcome.
  void saveCsv(const std::string& file);

private:
  struct Run;
  void update();
  void start(const RateRequest& req);
  void onTimer();
  void show();
  void exportCsv();

  RateRequest p_req;                 ///< of the shown result
  RateResult p_result;
  std::shared_ptr<Run> p_run;        ///< the one in progress, or null
  wxTimer p_timer;
  int p_ticks = 0;
  wxTextCtrl *p_low, *p_high, *p_step, *p_text;
  wxButton *p_update, *p_csv;
  wxGauge *p_gauge;
  XYPlotCanvas *p_plot;
  ewxGrid *p_grid;
};

#endif
