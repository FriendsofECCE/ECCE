#ifndef TABLEPLOTPROPERTYPANEL_H_
#define TABLEPLOTPROPERTYPANEL_H_

#include "PropertyPanel.H"

class XYPlotCanvas;

/**
 * Plots a PropTable: a curve per column against the row labels.  What it plots
 * and the axis titles come from the panel's descriptor, so a code pack can
 * bring a plotted table as data only (its properties/panels.xml, #1177).
 */
class TablePlotPropertyPanel : public PropertyPanel
{
  DECLARE_DYNAMIC_CLASS(TablePlotPropertyPanel)

  public:
    TablePlotPropertyPanel();
    virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="TablePlotPropertyPanel");
    virtual ~TablePlotPropertyPanel();
    virtual void refresh();

  private:
    XYPlotCanvas *p_plot;
};

#endif // TABLEPLOTPROPERTYPANEL_H_
