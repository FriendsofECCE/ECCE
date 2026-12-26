// Tools > Compare Docking... (#1373): one window per folder, one row per
// ligand of a docking series. The rows are DockSeries', the same ones
// ecce-dock-compare prints, so the window and the command cannot drift apart.
#ifndef DOCKCOMPAREWINDOW_H
#define DOCKCOMPAREWINDOW_H

#include <string>
#include <vector>
#include <wx/frame.h>

#include "dsm/DockSeries.H"
#include "util/EcceURL.H"

class ScatterPlot;
class wxChoice;
class wxGrid;
class wxNotebook;
class wxSpinCtrlDouble;
class wxStaticText;

class DockCompareWindow : public wxFrame
{
public:
  /// `at` is a folder of docking calculations, or one of them (which names
  /// its folder). `window` is the band below the best pose counted by the
  /// "within" column.
  DockCompareWindow(wxWindow *parent, const EcceURL& at, double window = 1.0);

  bool ok(std::string& why) const { why = p_why; return p_ok; }
  /// The folder read, the key of "one window per folder".
  std::string folderKey(void) const { return p_report.folderUrl; }

  /// Read the series again with another window. False and `why` on failure,
  /// and what was shown stays shown.
  bool setWindow(double kcal, std::string& why);
  double window(void) const { return p_report.window; }

  /// The table as shown, headings first: what Copy table puts on the
  /// clipboard and Save writes.
  std::string csv(void) const;
  /// The lines around the table: what was read, the box, the units, the caveat.
  std::string headline(void) const;

  /// Sort by a column, as clicking its heading does; the same column again
  /// reverses it. Ligands with no score stay last either way, since the
  /// columns they would sort on are empty.
  void sortBy(int column);
  int sortColumn(void) const { return p_sortColumn; }
  bool sortDescending(void) const { return p_descending; }

  /// The measured columns that can be plotted: those with a number for at
  /// least two ligands that also have a score.
  std::vector<std::string> plottable(void) const;
  /// Plot the measured column `key`; "" plots the first that can be.
  bool plotMeasured(const std::string& key);
  /// The column plotted now.
  std::string plotted(void) const { return p_plotted; }
  /// The points as plotted: ligand, score, value.
  std::vector<std::pair<std::string, std::pair<double, double> > > points(void) const;
  /// What the plot says under itself: how many points, the rank agreement,
  /// and who was left out.
  std::string statistics(void) const { return p_statistics; }

  /// Row count and one cell, for a test that drives the window itself.
  int rows(void) const;
  std::string cell(int row, int column) const;
  std::vector<std::string> columns(void) const { return p_head; }

private:
  void build(void);
  void fill(void);
  void applySort(void);
  void layoutRows(void);
  void save(void);
  void drawPlot(void);
  void showRow(const std::string& name);

  DockSeries::Report p_report;
  std::vector<std::string> p_head;
  std::vector<size_t> p_order;        ///< rows in display order
  int p_sortColumn = -1;              ///< -1: the report's own order
  bool p_descending = false;
  bool p_ok = false;
  std::string p_why;

  std::string p_plotted;
  std::string p_statistics;
  std::vector<std::pair<std::string, std::pair<double, double> > > p_points;

  wxNotebook *p_book = nullptr;
  wxGrid *p_grid = nullptr;
  ScatterPlot *p_plot = nullptr;
  wxChoice *p_measured = nullptr;
  wxStaticText *p_stats = nullptr;
  wxStaticText *p_what = nullptr;
  wxStaticText *p_box = nullptr;
  wxStaticText *p_units = nullptr;
  wxSpinCtrlDouble *p_window = nullptr;
};

#endif
