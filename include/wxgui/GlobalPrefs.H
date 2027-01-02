/**
 * @file
 *
 * Global preferences dialog (Edit > Preferences in the Organizer).
 *
 * Settings apply as they are changed and are saved at once, to
 * ~/.ECCE/EcceGlobal (and ~/.ECCE/Gateway for the session items). The
 * dialog does not depend on the Gateway window; the Gateway keeps one only
 * for ECCE_GATEWAY_WINDOW=1.
 */

#ifndef _GLOBALPREFS_H_
#define _GLOBALPREFS_H_

#include <string>
#include <vector>
using std::string;
using std::vector;

#include "wx/wx.h"
#include "wx/listctrl.h"

#include "dsm/ResourceDescriptor.H"
#include "wxgui/ewxFrame.H"

class ewxButton;
class ewxCheckBox;
class ewxChoice;
class ewxNotebook;
class ewxTextCtrl;
class ewxStaticText;
class JMSPublisher;
class wxDataViewEvent;
class wxDataViewListCtrl;

class GlobalPrefs: public ewxFrame
{
public:
  GlobalPrefs(wxWindow* parent);
  ~GlobalPrefs();

  void restorePasswordPref();

  // Test hooks (the Organizer's ECCE_TEST_ORGANIZER "prefs" command): show the
  // Colours tab, choose a scheme as a click does, say which one is shown.
  void showColoursPage();
  void showDataPage();
  bool chooseColourScheme(const string& scheme);
  string colourSchemeShown() const;
  bool tickAdvanced(const string& key, bool on);   // as a click does
  string dataTest(const string& line);             // "prefs data ..."
  string windowsTest(const string& line);          // "prefs windows ..."

  // Refreshes the Windows and tabs page on showing: a tab's right-click
  // "Always open in a window" changes the setting meanwhile.
  bool Show(bool show = true) override;
  // Preferences > Codes (#1049): show the page, hidden codes first when asked.
  void showCodesPage(bool hiddenFirst);
  string codesTest(const string& line);            // "prefs codes ..."
  // Edit > Preferences > General > Seed (#953): "prefs seed set ID|clear|state|profile PATH".
  string seedTest(const string& line);
  // Stores a seed ("" shows everything) and re-applies it to open windows.
  static bool applySeed(const string& id, string& error);

  // One "command" setting: a choice of well-known programs plus a text
  // field that is editable for "Other".  Stored value is the command;
  // empty means the built-in default.
  struct ProgramRow {
    ewxChoice* choice;
    ewxTextCtrl* text;
    vector<string> presets;   // presets[0] is the default (stored as "")
    const char* prefKey;
  };

  static string programValue(const ProgramRow& row);
  static string envOverrideNote(const char* var, const char* what);

private:
  void createGeneralPage(wxWindow* page);
  void createColoursPage(wxWindow* page);
  void OnColourScheme(wxCommandEvent& event);
  void OnStateIconStyle(wxCommandEvent& event);
  void createProgramsPage(wxWindow* page);
  void createGatewayPage(wxWindow* page);
  void createDataPage(wxWindow* page);
  void createAdvancedPage(wxWindow* page);
  void createWindowsPage(wxWindow* page);
  void updateWindowsPage();
  void OnLayoutChoice(wxCommandEvent& event);
  void OnLayoutCustomize(wxCommandEvent& event);
  void createCodesPage(wxWindow* page);
  void updateCodesPage();
  void saveCodes();
  void OnChooseAdvancedFile(wxCommandEvent& event);
  void updateDataPage();
  void OnChangeDataFolder(wxCommandEvent& event);
  void OnOpenDataFolder(wxCommandEvent& event);
  void OnAddServer(wxCommandEvent& event);
  void OnEditServer(wxCommandEvent& event);
  void OnRemoveServer(wxCommandEvent& event);
  void OnChangeServerPassword(wxCommandEvent& event);
  void OnServerSelect(wxDataViewEvent& event);
  void OnRemoteSubmitToggle(wxDataViewEvent& event);
  bool loadServerCertificate(const string& address, const string& path,
                             string& error);
  void OnSaveConfiguration(wxCommandEvent& event);
  void OnLoadConfiguration(wxCommandEvent& event);
  void OnSeedText(wxCommandEvent& event);
  void OnSeedClear(wxCommandEvent& event);
  void showSeed();
  void updateServerButtons();
  long selectedServer() const;
  ProgramRow makeProgramRow(wxWindow* page, wxSizer* sizer,
                            const wxString& label,
                            const vector<string>& labels,
                            const vector<string>& presets,
                            const char* prefKey);
  void setProgramRow(ProgramRow& row, const string& value);

  void OnCloseWindow(wxCloseEvent& event);
  void OnCloseButton(wxCommandEvent& event);
  void OnResetAll(wxCommandEvent& event);
  void OnGlobalChange(wxCommandEvent& event);
  void OnGatewayChange(wxCommandEvent& event);
  void OnProgramChoice(wxCommandEvent& event);
  void OnProgramText(wxCommandEvent& event);

  void saveSettings();
  void restoreSettings();

  bool isDefaultGlobalPref();
  bool isDefaultAdvanced();
  bool isDefaultGatewayPref();
  bool isDefaultPrograms();
  void updateResetButton();


  // heading: the group (CodeEntry::heading()); rows stay in grouped order.
  struct CodeRow { std::string name; ewxCheckBox* box; wxSizer* row;
                   std::string heading; };
  vector<CodeRow> p_codeRows;
  // One bold line per group, and "Hidden" over hidden codes put first.
  vector<std::pair<std::string, wxWindow*> > p_codeHeadings;
  void layoutCodeRows(const vector<CodeRow>& rows, size_t hidden = 0);
  wxBoxSizer* p_codesList;
  ewxStaticText* p_codesNote;
  wxWindow* p_codesPage;

  JMSPublisher* p_publisher;
  ewxNotebook* p_book;

  ewxChoice* p_fontSize;
  ewxChoice* p_dateFormat;
  ewxChoice* p_timeFormat;
  ewxChoice* p_unit;
  ewxChoice* p_elementColours;
  ewxChoice* p_stateIconStyle;  // 0 Flat, 1 Shaded
  ewxCheckBox* p_systemFont;
  ewxCheckBox* p_beepError;
  ewxCheckBox* p_beepWarn;
  ewxCheckBox* p_focus;
  ewxCheckBox* p_quickTransp;
  ewxCheckBox* p_ecceQmMoDiagram;
  ewxCheckBox* p_updateCheck;
  ewxCheckBox* p_updatePreviews;
  bool p_updateLocked;
  void updateUpdateControls();
  ewxCheckBox* p_confirmExit;
  ewxCheckBox* p_closeShells;
  ewxCheckBox* p_savePasswords;

  // Gateway window page; all NULL unless ECCE_GATEWAY_WINDOW is set.
  ewxCheckBox* p_showBusy;
  ewxCheckBox* p_alwaysOnTop;
  ewxCheckBox* p_leftClickNewApp;
  ewxChoice* p_orientation;

  // Data folder page (#216); saved at once, never touched by Reset All.
  ewxTextCtrl* p_localFolder;
  ewxButton* p_changeFolder;
  ewxButton* p_openFolder;
  ewxStaticText* p_localNote;
  ewxCheckBox* p_discardBinaries;
  // The Servers box: the user's ServerList plus what the installation or an
  // earlier start set, which are shown but not stored in it.
  struct ServerRow {
    enum { LISTED, ADMIN, EARLIER };
    int kind;
    string name, type, address, username;
    bool remoteSubmit;
  };
  vector<ServerRow> p_serverRows;
  wxDataViewListCtrl* p_serverList;
  ewxButton* p_addServer;
  ewxButton* p_editServer;
  ewxButton* p_removeServer;
  ewxButton* p_changeServerPassword;
  ewxButton* p_saveConfiguration;
  ewxButton* p_loadConfiguration;
  wxTextCtrl* p_seed;
  ewxStaticText* p_seedName;
  ewxButton* p_seedClear;

  // Advanced page (#307): one row per EnvSwitches::all() entry.
  struct AdvancedRow {
    ewxCheckBox* box;
    ewxTextCtrl* file;     // NULL unless the switch takes a file
    ewxButton* choose;
  };
  vector<AdvancedRow> p_advanced;
  ewxChoice* p_layout = nullptr;          // Windows and tabs preset
  ewxStaticText* p_layoutRows = nullptr;  // which tools are tabs / windows
  ewxChoice* p_glPath;     // Automatic / Software-safe / Hardware (#566)

  ProgramRow p_editor;
  ProgramRow p_terminal;
  ProgramRow p_browser;
  ProgramRow p_povray;

  ewxButton* p_resetAll;

  bool p_restoring;

  const static int p_fontSizeDefault = 1;  // Medium
  const static int p_dateFormatDefault = 0;
  const static int p_timeFormatDefault = 2;  // TDateTime::HMS24
  // Default units family is DEFAULT_UNIT_FAMILY which is the 3rd one.
  const static int p_unitDefault = 2;
  const static int p_elementColoursDefault = 0;  // Jmol
  const static int p_stateIconStyleDefault = 1;  // Shaded
  const static bool p_systemFontDefault = false;
  const static bool p_beepErrorDefault = true;
  const static bool p_beepWarnDefault = true;
  const static bool p_focusDefault = false;
  const static bool p_quickTranspDefault = false;
  const static bool p_ecceQmMoDiagramDefault = true;
  //  The programs' binary files stay with results.h5 until it has proven itself.
  const static bool p_discardBinariesDefault = false;
  const static bool p_updateCheckDefault = true;
  const static bool p_updatePreviewsDefault = false;
  const static bool p_confirmExitDefault = true;
  const static bool p_showBusyDefault = true;
  const static bool p_alwaysOnTopDefault = false;
  const static bool p_leftClickNewAppDefault = false;
  const static bool p_closeShellsDefault = false;
  const static bool p_savePasswordsDefault = false;
  const static int p_orientationDefault = 0;

};

#endif
