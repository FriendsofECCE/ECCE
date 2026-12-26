/**
 * @file
 *
 *
 */

#ifndef PROJECTCONTEXTPANEL_HH
#define PROJECTCONTEXTPANEL_HH

#include <vector>
  using std::vector;

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "util/InvalidException.H"
#include "util/EcceURL.H"

#include <set>
#include "wx/timer.h"
#include "wxgui/WxGridView.H"

#include "ProjectContextPanelGUI.H"
#include "ContextPanelInterface.H"
#include "ContextPanelFactory.H"


class CalcMgr;
class PropertyView;
class Resource;
class WxResourceTreeItemData;


/**
 * Default project view.  Displays a view of the
 * resources contained in an ecce project.  The
 * set of properties displayed for the resources
 * is defined in the Resource Descriptor file.
 */
class ProjectContextPanel : public ProjectContextPanelGUI
                          , public ContextPanelInterface
{
  DECLARE_CLASS(ProjectContextPanel)
  DECLARE_EVENT_TABLE()

  public:

    friend class ContextPanelFactory;
    friend class SessionProjectContextPanel;

    ~ProjectContextPanel();

    void refresh();

    // A progress or contact message for the calculation: its Progress and
    // State cells only.
    void updateProgress(const EcceURL &url);

    // "name=text" of every row's Progress cell, and how many times a
    // cell was set after the table was built (tests).
    vector<string> progressCells();
    int rowCount() const { return p_projectView ? p_projectView->getRowCount() : 0; }
    // The same for the State column (the stored state, or "running?").
    vector<string> stateCells();
    // Column headings, and the Total energy cells as "name=text" (tests).
    vector<string> columnHeadings();
    vector<string> energyCells(int sort = 0);
    int progressPaints() const { return p_progressSets; }

    vector<EcceURL> getSelections();
    int firstVisibleRow();
    void scrollToRow(int row);

    void clearSelections();

    void selectResource(const EcceURL &url);
    void selectResources(const vector<EcceURL>& urls);
    void clickRow(int row, bool ctrl, bool shift);
    /// "X Y URL": the screen centre of that row's first cell (test hook).
    string rowAt(int row);

    void loseFocus();
    void nodeDeleted()
    {
      p_project = 0;
      p_energyTimer.Stop();
      p_energyPending.clear();
    }

  protected:
    vector<string> columnCells(int type);
    string stateCellText(Resource *resource) const;


    ProjectContextPanel(CalcMgr *calcmgr,
            WxResourceTreeItemData *project,
            wxWindow* parent, 
            wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxSUNKEN_BORDER|wxTAB_TRAVERSAL);

    void initialize();
    void rebuild(bool reread);
    void saveSelections();

    // On a data server each energy is a round trip: the table is shown
    // first and its energies follow in short slices.
    void readEnergies(long milliseconds);
    void energyTick(wxTimerEvent& event);
    void writeSnapshot();

    void gridCellLeftDClick(wxGridEvent& event);
    void gridCellRightClick(wxGridEvent& event);
    void gridRangeSelect(wxGridRangeSelectEvent& event);
    //void gridCellChange(wxGridEvent& event);
    void gridLabelLeftClick(wxGridEvent& event);
    void gridOnKeyDown(wxKeyEvent& event);
    void onExport(wxCommandEvent& event);

    void getContextMenu(wxMenu & menu);

    void saveSortSettings();
    void restoreSortSettings();



    CalcMgr *p_calcMgr;  /**< Pointer to CalcMgr window */
    int p_progressSets = 0;
    wxTimer p_energyTimer;
    std::set<Resource*> p_energyPending;  /**< rows whose energy is not read yet */
    int p_tableBuilds = 0;                /**< tells a slice its rows are gone */

    WxResourceTreeItemData 
      *p_project;        /**< A project tree item.  Property data for the 
                              resources contained by the project will be
                              presented. */

    WxGridView 
      *p_projectView;    /**< Pointer to a WxGridView object, that is responsible 
                              for presenting the property data for the resources
                              contained by the project. */

    bool p_initialized;  /**< If true, indicates the panel has been initialized
                              meaning the grid has been created and populated
                              with resource information. */

    //int p_renameCol;
                         /**< Identifies the editable column in the project
                              panel's grid.  This should be the resource
                              name column, allowing a user to rename the
                              resource within the project panel. */

    PropertyView
      *p_propertyView;   /**< Current selecion of properties being viewed on panel. */  

    vector<EcceURL>
      p_selections;     /**< Currently selected resources on the grid */


};


#endif

