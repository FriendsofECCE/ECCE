#ifndef NWCHEMMDPANEL_H_
#define NWCHEMMDPANEL_H_

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "util/EnergyUnitChoice.H"
#include "util/NwchemMdFiles.H"
#include "PropertyPanel.H"

class wxCheckBox;
class wxChoice;
class wxListBox;
class wxTextCtrl;
class XYPlotCanvas;

/**
 * Plots of NWChem's own MD output files: any property of the .prp files
 * against any other, and the coordinate and energy records of the .pmf
 * files (#869, #1156).
 */
class NwchemMdPanel : public PropertyPanel
{
  DECLARE_DYNAMIC_CLASS(NwchemMdPanel)

  public:
    enum Kind { PROPERTIES, PMF_ENERGY, PMF_COORDINATES, PMF_ENERGIES };

    NwchemMdPanel();

    virtual bool isRelevant(IPropCalculation *propCalc) const;
    virtual void refresh();

    /** One script command (docs/AGENTS.md, "mdfiles"); returns the answer. */
    std::string script(const std::string& line);

    bool exportCsv(const wxString& path,
                     EnergyUnitChoice::Unit unit = EnergyUnitChoice::KJ) const;
    bool savePng(const wxString& path) const;

  protected:
    virtual void initialize();

  private:
    void readFiles();
    void fillKinds();
    void fillList(bool y);
    void fillPmf();
    void showControls();
    void takeYSelection();
    void draw();
    void drawProperties();
    void drawPmf();
    void setPlots(size_t count);
    void say(const wxString& text);
    Kind kind() const;
    int directive() const;
    std::vector<size_t> chosenFrames() const;

    NwchemMdFiles::Properties p_props;
    std::vector<NwchemMdFiles::PmfFrame> p_frames;
    std::vector<int> p_directives;
    wxString p_fileNotes;

    std::vector<Kind> p_kinds;       // the entries of p_kind
    std::vector<int> p_xShown, p_yShown;  // property of each list row
    int p_x;
    std::set<int> p_y;
    std::vector<std::pair<std::string, NwchemMdFiles::Column> > p_columns;

    wxPanel *p_plotArea, *p_prpBox, *p_pmfBox;
    std::vector<XYPlotCanvas*> p_plots;
    wxChoice *p_kind, *p_style, *p_directive;
    wxListBox *p_xList, *p_yList, *p_frameList;
    wxTextCtrl *p_xFilter, *p_yFilter, *p_text;
    wxCheckBox *p_logX, *p_logY, *p_separate;
};

#endif
