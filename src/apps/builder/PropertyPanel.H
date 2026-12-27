#ifndef PROPERTYPANEL_H_
#define PROPERTYPANEL_H_

#include <algorithm>
#include <map>
  using std::map;
#include <set>
  using std::set;
#include <string>
  using std::string;
#include <vector>

#include "dsm/ResourceDescriptor.H"

#include <wx/scrolwin.h>

#include "wxgui/ewxStyledWindow.H"


#include "PlotRoom.H"

class Builder;
class IPropCalculation;
class PropertyPanelDescription;
class wxCustomButton;
class wxChoice;


/**
 * The main interface for any GUI displaying calculation properties.
 */
class PropertyPanel : public wxScrolledWindow, public ewxStyledWindow
{
  DECLARE_DYNAMIC_CLASS(PropertyPanel)

  public:
    PropertyPanel();
    PropertyPanel(IPropCalculation *calculation,
            wxWindow* parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="PropertyPanel");

    virtual bool Create(IPropCalculation *calculation,
            wxWindow* parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="PropertyPanel");
    virtual ~PropertyPanel();

    // wxWindow virtuals
    virtual bool Show(bool show=true);

    // PropertyPanelDescription wrappers
    string getName() const;
    string getClass() const;
    bool isConsumer() const;
    bool allowPin() const;
    set<string> getPropertyNames() const; 

    // when things change
    virtual void refresh();
    virtual void stateChange(const ResourceDescriptor::RUNSTATE& state);
    virtual void propertyUpdate(const string &propKey);
    virtual void attributeUpdate(const string &attrKey);

    virtual bool isRelevant(IPropCalculation *propCalc) const;

    /**
     * Should this panel open as a floating window rather than docked?
     *
     * The side docks are built for a narrow column -- addPropertyPanel()
     * floors their width at 200 and the panels themselves ask for 400 --
     * which suits a scalar readout or a table and does not suit anything
     * wide.  A correlation diagram is three columns side by side and is
     * unreadable in a dock.
     *
     * Opt-in, so no existing panel changes.  The pane is still an AUI
     * pane and can be docked by hand afterwards; only where it starts
     * differs.
     */
    virtual bool prefersFloating() const;

    /**
     * Smallest height the dock may squeeze this panel to, 0 for the
     * default floor.  For a panel whose content is a plot that is
     * unreadable below some height.
     */
    virtual int minimumHeight() const { return 0; }

    /**
     * Height the panel gets when it is opened in the list + detail layout:
     * the Properties list gives way down to its floor so the panel shows
     * this much.  Only a floor at opening; the sash still moves.
     */
    virtual int openingHeight() const { return std::max(300, minimumHeight()); }

    /** Size for a panel that opens floating. */
    virtual wxSize preferredFloatingSize() const;

    // getters
    PropertyPanelDescription* getDescription() const;
    IPropCalculation* getCalculation() const;
    //  The calculation's name, for ExportFileDialog; empty without one.
    std::string exportCalculation() const;
    bool needsInitialization() const;
    bool needsRefresh() const;
    //  The registry holds every panel in the process; in one program
    //  (#983) two Builders or Viewers can show the same calculation, so a
    //  Builder passes itself as owner to see only the panels it created.
    static set<PropertyPanel*> getPanels(const string& url="",
                                         const string& name="",
                                         const wxWindow *owner=0);
    static set<PropertyPanel*> getPanelsForPropertyName(const string& url="",
                                                        const string& key="",
                                                        const wxWindow *owner=0);
    static void removePanels(const string& url="", const string& name="");
    static bool panelExists(const string& url, const string& name,
                            const wxWindow *owner=0);
    wxWindow *getOwner() const { return p_owner; }
    //  The Builder or Viewer that created this panel (0 if none).
    Builder *builder() const;

    // setters
    void setDescription(PropertyPanelDescription *description);

    void ensureInitialized();

    /**
     * Holds the window's minimum height at the docked pane's floor.  The
     * panels' own SetSizeHints() (in Create, initialize, refresh) would
     * raise it to the content's height, and AUI's dock sizer floors a pane
     * at its window's minimum, so two tall panels left the next one only
     * its caption.  0 lets SetMinSize() through unchanged.
     */
    void setPaneMinHeight(int height);
    virtual void SetMinSize(const wxSize& size) override;

    /**
     * A panel with a plot (PlotWindow.H) scrolls when it is too low for its
     * content, and its first plot then comes first, at a height that can be
     * read.  Other panels are laid out at the size of their pane.
     */
    virtual bool Layout() override;
    /** Whether content higher than the pane is scrolled to when no plot shows;
        otherwise it is squeezed into the pane. */
    virtual bool scrollsWithoutPlot() const { return false; }
    virtual wxSize GetBestVirtualSize() const override;
    /** Height at which the first plot is in view without scrolling; -1 without one. */
    int plotRoomHeight() const { return p_plotRoom; }

    /**
     * Panels that share one row of the Properties list (<entry> in
     * PropertyPanelDescriptor.xml, one method each) put a choice of method
     * at their top; the Builder fills it with the panels the calculation has.
     */
    void addEntryChoice();
    void setEntryChoices(const std::vector<string>& names);
    const std::vector<string>& entryChoices() const { return p_entryNames; }
    wxChoice *entryChoice() const { return p_entryChoice; }

  protected:
    virtual void initialize();
    virtual wxSize DoGetBestSize() const override;
    //  A click in a plot must not move it.
    virtual bool ShouldScrollToChildOnFocus(wxWindow *child) override;

  private:
    PropertyPanelDescription *p_description;
    IPropCalculation *p_calculation;
    //  The parent at Create(): tabs reparent a panel, its owner stays.
    wxWindow *p_owner = 0;

    bool p_needsInitialization;
    bool p_needsRefresh;
    int p_paneMinHeight;
    int p_plotRoom = -1;
    int p_contentHeight = 0;     // what the content needs, 0 when it does not scroll
    bool p_inLayout = false;
    PlotRoom::Order p_order;
    wxChoice *p_entryChoice = 0;
    std::vector<string> p_entryNames;

    static set<PropertyPanel*> p_allPropertyPanels;
    static map<string, set<PropertyPanel*> > p_propertyPanels;
};

#endif // PROPERTYPANEL_H_
