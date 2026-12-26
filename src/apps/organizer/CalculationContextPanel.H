/**
 * @file
 *
 * @author Jeff Daily
 *
 *
 */

#ifndef CALCULATIONCONTEXTPANEL_H
#define CALCULATIONCONTEXTPANEL_H

#include <utility>

#include "wxgui/ewxScrolledWindow.H"

#include "ContextPanelInterface.H"


class CalcMgr;
class WxState;
class EcceMap;
class EcceTool;
class WxResourceTreeItemData;
class ContextPanelFactory;
class wxBoxSizer;
class wxStaticBoxSizer;
class ProgressBox;


/**
 * Calculation view.
 * Displays all of the available information about the calculation in context.
 * Any unavailable text fields are left blank.  Buttons conveniently allow the
 * user to alter calculation properties without having to use the menu bar.
 * Properties displayed are updated once the user saves them outside of the
 * Organizer.
 */
class CalculationContextPanel : public ewxScrolledWindow,
                                public ContextPanelInterface
{
  public:

    friend class ContextPanelFactory;

    ~CalculationContextPanel();

    void refresh();

    /** The last refresh's timing line, and a pane field's text (hook, #1237). */
    static std::string lastRefreshTimings();
    std::string fieldText(const std::string &name);

    /** The calculation shown, for routing progress messages to it. */
    EcceURL getUrl() const { return p_url; }

    void nodeDeleted() { p_itemData = 0; }

    /**
     * Shows the newest progress (#284): CalcMgr's live snapshot if one has
     * arrived, else the stored one.  Repaints only the box unless it
     * appears, disappears or changes size.
     */
    void updateProgress();
    void placeProgress(bool ended);
    // For tests: the bottom of the last tool row and the top of the progress box.
    std::pair<int, int> rowOrder() const;
    void updateLaunchInfo() { refreshLaunchInfo(); }   // queue wait (#641)

    /** The Progress box, for tests; null if this calculation has none. */
    ProgressBox *getProgressBox() const { return p_progressBox; }
    WxState *getStateIcon() const { return p_state; }

  protected:

    CalculationContextPanel( CalcMgr * calcMgr,
                             WxResourceTreeItemData *itemData,
                             wxWindow *parent,
                             wxWindowID id = wxID_ANY,
                             const wxPoint& pos = wxDefaultPosition,
                             const wxSize& size = wxDefaultSize,
                             long style = wxHSCROLL | wxVSCROLL |
                             wxSUNKEN_BORDER| wxTAB_TRAVERSAL);

    // Internal helper functions
    void            createControls();
    void            refreshLaunchInfo();
    void            refreshThumbnail(const std::string &url);
    EcceTool*       createToolButton(ResourceTool* resTool);
    wxBoxSizer*     createPropLabel(ResourceProperty* resProp);
    wxBoxSizer*     createPropHolder(ResourceProperty* resProp);
    void            setPropValue(ResourceProperty* resProp);

    // Callbacks
    void OnButtonClick(wxCommandEvent &event);

  private:

    /** Pointer to a tree item containing the property data. */
    WxResourceTreeItemData *p_itemData;

    /** The calculation's URL, kept by value: p_itemData can go first. */
    EcceURL p_url;

    /** Pointer to the state icon. */
    WxState *p_state;

    /** Pointer to resource's own properties. */
    EcceMap *p_properties;

    /** If an MDTask, searches input providers for missing properties.*/
    EcceMap *p_inpProvProps;

    /** The Progress box, after the Launcher row, and its frame. */
    ProgressBox *p_progressBox;
    bool p_energyRead = false;
    wxBoxSizer *p_progressSizer;
    wxSizer *p_launcherRow = NULL;
    wxSizer *p_lastToolRow = NULL;
    wxSizer *p_progressAfter = NULL;   // the row p_progressSizer follows
    wxBoxSizer *p_launchHolder;  // the Launch Info block (#648)
    EcceTool *p_launchTool;      // its button; the tooltip says why not ready
    std::vector<wxFlexGridSizer*> p_firstGrids;  // first property grid of each tool
    // Whether createControls made the Basis Set rows: the code can change
    // after that (xTB calculation re-set up for ORCA), and refresh must only
    // fill rows that exist.
    bool p_basisRows = false;

    /** The stored snapshot (ecce:progress) as of the last refresh. */
    std::string p_storedProgress;
};

#endif // CALCULATIONCONTEXTPANEL_H

