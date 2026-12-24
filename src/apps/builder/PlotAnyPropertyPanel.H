#ifndef PLOTANYPROPERTYPANEL_H_
#define PLOTANYPROPERTYPANEL_H_

#include <map>
  using std::map;

#include "PropertyPanel.H"

class PropVector;
class XYPlotCanvas;
class wxStaticText;

class PlotAnyPropertyPanel : public PropertyPanel
{
  DECLARE_DYNAMIC_CLASS(PlotAnyPropertyPanel)
  DECLARE_EVENT_TABLE()

  public:
    PlotAnyPropertyPanel();
    PlotAnyPropertyPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="PlotAnyPropertyPanel");
    virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="PlotAnyPropertyPanel");
    virtual ~PlotAnyPropertyPanel();

    virtual void refresh();

    //  A click on point `index`: the structure is shown by the trace panel.
    void OnPointClick(int index);

    //  Plots the series of that name on the y axis; false when it is not offered.
    bool showSeries(const wxString& name);

  protected:
    virtual void initialize();
    void refreshChoices(const wxString& lastX, const wxString& lastY);

    void OnAxisChoice(wxCommandEvent &event);
    void doAxisChoice();
    PropVector *scfConvergence();
    void refreshScfNote();

     int getSelectionSize(ewxChoice *axis);
    void getSelectionData(ewxChoice *axis, double *values);
    std::string getSelectionKey(ewxChoice *axis);
    std::string getSelectionUnits(ewxChoice *axis);
    void refreshAxisLabel(ewxChoice *axis);
    void addCellChoices(map<wxString,wxString>& axisNames);

  private:
    XYPlotCanvas *p_plotCtrl;
    ewxChoice *p_xaxis;
    ewxChoice *p_yaxis;
    ewxChoice *p_energyUnit;  // the shared energy unit, for an energy series
    wxStaticText *p_scfNote;  // steps whose SCF did not converge
    wxString p_timeUnit;   // set while the step axis is simulation time
};

#endif // PLOTANYPROPERTYPANEL_H_
