#include <wx/link.h>
#include <wx/sizer.h>

#include "util/UnitDisplay.H"

#include "tdat/PropTable.H"
#include "tdat/TProperty.H"

#include "dsm/IPropCalculation.H"

#include "XYPlotCanvas.H"
#include "StepPlotAxes.H"
#include "TablePlotSeries.H"
#include "PropertyPanelFactory.H"

#include "TablePlotPropertyPanel.H"


wxFORCE_LINK_THIS_MODULE(TablePlotPropertyPanel)


IMPLEMENT_DYNAMIC_CLASS(TablePlotPropertyPanel, PropertyPanel)


TablePlotPropertyPanel::TablePlotPropertyPanel()
  : PropertyPanel(),
    p_plot(NULL)
{
}


bool TablePlotPropertyPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("TablePlotPropertyPanel creation failed") );
    return false;
  }

  if (!GetSizer()) {
    SetSizer(new wxBoxSizer(wxVERTICAL));
  }
  p_plot = new XYPlotCanvas(this);
  p_plot->setShowKey(true);
  p_plot->setKeyMaxRows(3);
  GetSizer()->Add(p_plot, 1, wxEXPAND);

  refresh();

  GetSizer()->Fit(this);
  GetSizer()->SetSizeHints(this);

  return true;
}


void TablePlotPropertyPanel::refresh()
{
  if (!p_plot) return;
  p_plot->clearCurves();

  PropTable *table = NULL;
  const set<string> names = getPropertyNames();
  for (set<string>::const_iterator it = names.begin(); !table && it != names.end(); ++it)
    table = dynamic_cast<PropTable*>(getCalculation()->getProperty(*it));

  TablePlotSeries::Plot plot;
  if (table) {
    const vector<string> none;
    const vector<string> *rows = table->rowLabels(), *cols = table->colLabels();
    plot = TablePlotSeries::make(table->rows(), table->columns(), table->values(),
                                 rows ? *rows : none, cols ? *cols : none);
  }
  p_plot->setMessage(plot.curves.empty() ? "No data to plot" : "");
  if (plot.curves.empty()) return;

  const PropertyPanelDescription *about = getDescription();
  // Points only where a curve would otherwise be a dot or two.
  const XYPlotCanvas::Style style = plot.x.size() > 30 ? XYPlotCanvas::LINE
                                                       : XYPlotCanvas::LINE_MARKERS;
  for (size_t i = 0; i < plot.curves.size(); i++)
    p_plot->addCurve(plot.x, plot.curves[i].y,
                     wxString::FromUTF8(plot.curves[i].name.c_str()), -1, style);

  // Labels that are not numbers give the row's number, which has no unit.
  p_plot->setIntegerX(!plot.numeric);
  p_plot->setXAxisLabel(!plot.numeric ? wxString("Row")
      : wxString::FromUTF8((about && !about->xAxis.empty() ? about->xAxis
                                                          : table->rowLabel()).c_str()));
  p_plot->setYAxisLabel(about && !about->yAxis.empty()
      ? wxString::FromUTF8(about->yAxis.c_str())
      : StepPlotAxes::unitText(table->units()));
}


TablePlotPropertyPanel::~TablePlotPropertyPanel()
{
}
