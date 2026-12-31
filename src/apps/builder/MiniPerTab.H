#ifndef _MINIPERTABGUI_H_
#define _MINIPERTABGUI_H_

#include <functional>
#include <string>
using std::string;
#include <vector>
using std::vector;

#include "util/Listener.H"
#include "util/Event.H"
using namespace ecce;

#include "wxgui/ewxPanel.H"
#include "wxviz/WxVizTool.H"

#include <wx/sizer.h>
#include <wx/weakref.h>
#include <wx/window.h>

#include <wx/button.h>
class wxBoxSizer;
class wxWrapSizer;
class wxToggleButton;
class ImageDropDown;
class wxConfigBase;

/*!
 * Control identifiers
 */

////@begin control identifiers
#define SYMBOL_MINIPERTABGUI_TITLE _("Dialog")
#define SYMBOL_MINIPERTABGUI_IDNAME ID_DIALOG
////@end control identifiers

enum {
  NUM_ELT_BTN = 10,
  ELT_FIRST_REPLACEABLE = 6,  // slots from here on follow the user's picks
  ID_ELT_BASE = 8000,  // Need to reserve at least a range of 10
  ID_SHOW_TABLE = 8100,
  ID_BOND_SEL,
  ID_SHAPE_SEL,
  ID_REFINE
};
  

class MiniPerTab : public ewxPanel,
                   public WxVizTool,
                   public Listener
{    
DECLARE_DYNAMIC_CLASS( MiniPerTab)
DECLARE_EVENT_TABLE()

public:
  MiniPerTab( );
  MiniPerTab( wxWindow* parent, wxWindowID id = -1,
              const wxPoint& pos = wxDefaultPosition,
              const wxSize& size = wxDefaultSize,
              long style = wxSUNKEN_BORDER );
  ~MiniPerTab();
  void setElements();
  void addRow();

  vector<string> getElements();

  //virtual wxWindow *getExtensionPanel();

  // Listener virtual(s)
  void eventMCB(const Event& event);

  /// The periodic table popup the table button opened (null if none)
  wxWindow *tablePanel() const { return p_table.get(); }

  /// The Refine button (a quick optimisation, #1616); the Builder sets what a
  /// click does, as the pane can sit in a frame of its own.
  void setRefineHandler(std::function<void()> handler) { p_refineHandler = handler; }
  wxButton *refineButton() const { return p_refineButton; }

protected:
  //void OnOpenCloseClick( wxCommandEvent& event );

  /// Creation
  bool Create( wxWindow* parent, wxWindowID id = -1, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize, long style = wxSUNKEN_BORDER );
  /* common interface for initializing and saving preferences.  */
  virtual void restoreSettings(wxConfigBase * config);
  virtual void saveSettings(wxConfigBase * config);

  void OnAddhClick(wxCommandEvent &event);
  void OnRemovehClick(wxCommandEvent &event);
  void OnCleanClick(wxCommandEvent &event);
  void OnRemoveClick(wxCommandEvent &event);
  void OnMoreClick(wxCommandEvent &event);
  void OnBondSel(wxCommandEvent &event);
  void OnShapeSel(wxCommandEvent &event);
  void OnElementClick(wxCommandEvent &event);
  void onElementChanged(string elt);
  //  void OnChildFocus(wxChildFocusEvent &event);
  /// Creates the controls and sizers
  void CreateControls();

  /// Should we show tooltips?
  static bool ShowToolTips();

  ewxPanel *p_extensionPanel;
  wxSizer* p_sizer;
  wxFlexGridSizer *p_gridSizer;

  string p_elements[NUM_ELT_BTN];
  wxToggleButton * p_eltBtns[NUM_ELT_BTN];
  int p_replaceIndex;

  ImageDropDown * p_bonds;
  ImageDropDown * p_shapes;
  wxWeakRef<wxWindow> p_table;
  wxButton *p_refineButton = 0;
  std::function<void()> p_refineHandler;
};

#endif
