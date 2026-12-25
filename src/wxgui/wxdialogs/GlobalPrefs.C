/**
 * @file
 *
 * Global preferences dialog; see wxgui/GlobalPrefs.H.
 */

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif
#include "wx/dirdlg.h"
#include "wx/dataview.h"
#include "wx/filedlg.h"
#include "wx/file.h"
#include "wx/scrolwin.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <thread>
#include <atomic>

#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/Preferences.H"
#include "dsm/CodeChoice.H"
#include "dsm/CodeFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/MachinePreferences.H"
#include "tdat/RefMachine.H"
#include "util/PreferenceLabels.H"
#include "util/TDateTime.H"
#include "util/UnitFactory.H"
#include "util/ReleaseCheck.H"
#include "util/Ecce.H"
#include "util/EnvSwitches.H"
#include "util/RemoteServerDir.H"
#include "util/LocalData.H"
#include "util/ServerList.H"
#include "util/Bookmark.H"
#include "util/ProcessMachine.H"
#include "tdat/ConfigFile.H"
#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "util/WindowLayout.H"

#include "dsm/ResourceDescriptor.H"
#include "dsm/CTLSSocket.H"
#include "dsm/CHTTPConnection.H"
#include "dsm/CHTTPHeader.H"
#include "dsm/CHTTPRequest.H"
#include "dsm/CHTTPResponse.H"
#include "util/EcceURL.H"
#include "dsm/CHTTPUtils.H"
#include "tdat/AuthCache.H"
#include "tdat/TPerTab.H"

#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxCheckBox.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxNotebook.H"
#include <wx/listbox.h>
#include "comm/SecretStore.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxThemeColours.H"
#include "wxgui/WxState.H"

#include "wxgui/AddServerDialog.H"
#include "wxgui/GlobalPrefs.H"
#include "wxgui/WindowShot.H"
#include "util/JsonConfigurationProfile.H"

namespace {

  // wx3.2/GTK3: Fit() can start a wxEVT_SIZE -> Layout() cascade that never
  // converges, so size events are swallowed for the length of our own
  // Fit()/Layout() and one explicit Layout() follows.
  bool g_suppressSizeEvents = false;

  class SizeEventSuppressor : public wxEventFilter
  {
  public:
    virtual int FilterEvent(wxEvent& event) wxOVERRIDE
    {
      if (g_suppressSizeEvents && event.GetEventType() == wxEVT_SIZE)
        return Event_Processed;
      return Event_Skip;
    }
  };

  SizeEventSuppressor g_sizeEventSuppressor;
  bool g_sizeEventFilterInstalled = false;

  void ensureSizeEventFilterInstalled()
  {
    if (!g_sizeEventFilterInstalled) {
      wxEvtHandler::AddFilter(&g_sizeEventSuppressor);
      g_sizeEventFilterInstalled = true;
    }
  }

  bool gatewayWindowEnabled()
  {
    const char *v = getenv("ECCE_GATEWAY_WINDOW");
    return v != 0 && *v != '\0' && *v != '0';
  }

  string trim(const string& s)
  {
    string::size_type a = s.find_first_not_of(" \t");
    if (a == string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t") - a + 1);
  }

  vector<string> splitWords(const string& s)
  {
    std::istringstream in(s);
    vector<string> words;
    string word;
    while (in >> word) words.push_back(word);
    return words;
  }

  string lowerAscii(string s)
  {
    for (size_t i = 0; i < s.size(); ++i)
      s[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
    return s;
  }

  bool safeProfileValue(const string& value, const string& localUser,
                        const string& remoteUser)
  {
    const string lower = lowerAscii(value);
    const char* sensitive[] = { "password", "passwd", "credential", "token",
                                "secret", "username", "user=", "--account",
                                "account=" };
    for (size_t i = 0; i < sizeof(sensitive)/sizeof(sensitive[0]); ++i)
      if (lower.find(sensitive[i]) != string::npos) return false;
    if ((!localUser.empty() && value.find(localUser) != string::npos) ||
        (!remoteUser.empty() && value.find(remoteUser) != string::npos))
      return false;
    return true;
  }

  string profileRequestLines(const string& lines, const string& localUser,
                             const string& remoteUser)
  {
    std::istringstream input(lines);
    string line, result;
    while (std::getline(input, line)) {
      if (!safeProfileValue(line, localUser, remoteUser)) continue;
      if (!result.empty()) result += '\n';
      result += line;
    }
    return result;
  }

  string readPinnedCertificate(const string& url)
  {
    EcceURL server(url);
    const string path = ipc::CTLSClientSocket::pinnedCertPath(
        server.getHost(), server.getPort() > 0
            ? (ipc::CTLSClientSocket::port_type)server.getPort()
            : (ipc::CTLSClientSocket::port_type)443);
    if (path.empty()) return "";
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return "";
    std::ostringstream contents;
    contents << in.rdbuf();
    return contents.str();
  }

  const wxWindowID ID_PROGRAM_CHOICE = wxNewId();
  const wxWindowID ID_PROGRAM_TEXT = wxNewId();

  const int PAD = 5;

  string utf8(const wxString& value)
  {
    wxCharBuffer bytes = value.ToUTF8();
    return bytes.data() ? string(bytes.data()) : string();
  }

  string jsonString(const string& value)
  {
    static const char hex[] = "0123456789abcdef";
    string result("\"");
    for (unsigned char c : value) {
      switch (c) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
          if (c < 0x20) {
            result += "\\u00";
            result += hex[c >> 4];
            result += hex[c & 0x0f];
          } else {
            result += (char)c;
          }
      }
    }
    result += '"';
    return result;
  }

  string base64(const string& value)
  {
    static const char alphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string result;
    for (size_t i = 0; i < value.size(); i += 3) {
      const unsigned char a = (unsigned char)value[i];
      const unsigned char b = i + 1 < value.size()
          ? (unsigned char)value[i + 1] : 0;
      const unsigned char c = i + 2 < value.size()
          ? (unsigned char)value[i + 2] : 0;
      result += alphabet[a >> 2];
      result += alphabet[((a & 0x03) << 4) | (b >> 4)];
      result += i + 1 < value.size() ? alphabet[((b & 0x0f) << 2) | (c >> 6)] : '=';
      result += i + 2 < value.size() ? alphabet[c & 0x3f] : '=';
    }
    return result;
  }

  bool sendPasswordChange(const string& address, const string& username,
                          const string& oldPassword, const string& newPassword,
                          string& error)
  {
    EcceURL url(address);
    if (url.getProtocol() != "https") {
      error = "Password changes require an HTTPS data server.";
      return false;
    }
    const string host = url.getHost();
    const unsigned short port = url.getPort() > 0
        ? (unsigned short)url.getPort() : (unsigned short)443;
    const string body = "{\"newPassword\":" + jsonString(newPassword) + "}";

    CHTTPConnection connection;
    if (!connection.connect(host, port, "", true)) {
      error = connection.certificateRejected()
          ? "The server's TLS certificate was rejected. Check the certificate saved for this server."
          : "Could not connect to " + host + ": " + connection.connectError();
      return false;
    }

    CHTTPRequest request;
    request.method(CHTTPRequest::POST);
    request.URI("/cgi-bin/ecce-change-password");
    request.HTTPVersion(CHTTPVersion(1, 1));
    CHTTPHeader header;
    string hostHeader = host;
    if (host.find(':') != string::npos && host[0] != '[')
      hostHeader = "[" + host + "]";
    if (port != 443) hostHeader += ":" + std::to_string(port);
    header.header(CHTTPHeader::HOST, hostHeader);
    header.header(CHTTPHeader::CONNECTION, "close");
    header.header(CHTTPHeader::AUTHORIZATION,
                  "Basic " + base64(username + ":" + oldPassword));
    header.header(CHTTPHeader::CONTENT_TYPE, "application/json");
    header.header(CHTTPHeader::CONTENT_LENGTH, std::to_string(body.size()));
    header.header(CHTTPHeader::ACCEPT, "application/json");
    if (!connection.sendRequest(request, header) ||
        connection.sendBody((void*)body.data(), (unsigned)body.size()) != body.size()) {
      error = "The password-change request could not be sent.";
      connection.disconnect();
      return false;
    }

    CHTTPResponse response;
    CHTTPHeader responseHeader;
    if (!connection.getResponse(response, responseHeader, 30, 0)) {
      error = "The server did not respond to the password-change request.";
      connection.disconnect();
      return false;
    }
    connection.disconnect();
    if (response.status() == CHTTPResponse::OK) return true;
    if (response.status() == CHTTPResponse::UNAUTHORIZED)
      error = "The current password was not accepted.";
    else if (response.status() == CHTTPResponse::NOT_FOUND)
      error = "This server does not support password changes. Update its ECCE data-server software first.";
    else if (response.status() == CHTTPResponse::FORBIDDEN)
      error = "The server refused the request. Password changes require its HTTPS service.";
    else
      error = "The server could not change the password (HTTP " +
              std::to_string(response.status()) + ").";
    return false;
  }

  bool askPasswordChange(wxWindow* parent, const string& initialUser,
                         string& username, string& oldPassword,
                         string& newPassword)
  {
    wxDialog dlg(parent, wxID_ANY, _("Change Data Server Password"),
                 wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE);
    wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
    wxFlexGridSizer* grid = new wxFlexGridSizer(2, PAD, PAD);
    grid->AddGrowableCol(1);
    const wxSize fieldSize = dlg.FromDIP(wxSize(280, -1));
    wxTextCtrl* user = new wxTextCtrl(&dlg, wxID_ANY,
        wxString::FromUTF8(initialUser.c_str()), wxDefaultPosition, fieldSize);
    wxTextCtrl* current = new wxTextCtrl(&dlg, wxID_ANY, wxEmptyString,
        wxDefaultPosition, fieldSize, wxTE_PASSWORD);
    wxTextCtrl* next = new wxTextCtrl(&dlg, wxID_ANY, wxEmptyString,
        wxDefaultPosition, fieldSize, wxTE_PASSWORD);
    wxTextCtrl* again = new wxTextCtrl(&dlg, wxID_ANY, wxEmptyString,
        wxDefaultPosition, fieldSize, wxTE_PASSWORD);
    grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Username:")), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(user, 1, wxGROW);
    grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Current password:")), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(current, 1, wxGROW);
    grid->Add(new wxStaticText(&dlg, wxID_ANY, _("New password:")), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(next, 1, wxGROW);
    grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Confirm new password:")), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(again, 1, wxGROW);
    top->Add(grid, 0, wxGROW|wxALL, PAD*2);
    wxStaticText* status = new wxStaticText(&dlg, wxID_ANY, wxEmptyString);
    status->SetForegroundColour(ewxThemeColours::statusText(ewxThemeColours::BAD));
    status->Show(false);
    top->Add(status, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);
    top->Add(dlg.CreateStdDialogButtonSizer(wxOK|wxCANCEL),
             0, wxGROW|wxALL, PAD*2);
    dlg.SetSizerAndFit(top);
    dlg.CentreOnParent();
    dlg.Bind(wxEVT_BUTTON, [&](wxCommandEvent& event) {
      if (user->GetValue().Trim().IsEmpty() || current->GetValue().empty() ||
          next->GetValue().empty() || next->GetValue() != again->GetValue()) {
        status->SetLabel(user->GetValue().Trim().IsEmpty()
            ? _("Enter the server username.")
            : current->GetValue().empty()
              ? _("Enter the current password.")
              : next->GetValue().empty()
                ? _("Enter a new password twice.")
                : _("The new passwords do not match."));
        status->Show(true);
        dlg.Layout();
        dlg.Fit();
        return;
      }
      event.Skip();
    }, wxID_OK);
    if (dlg.ShowModal() != wxID_OK) return false;
    username = utf8(user->GetValue().Trim().Trim(false));
    oldPassword = utf8(current->GetValue());
    newPassword = utf8(next->GetValue());
    current->Clear();
    next->Clear();
    again->Clear();
    return true;
  }
}


GlobalPrefs::GlobalPrefs(wxWindow* parent)
  : p_codesList(NULL), p_codesNote(NULL), p_codesPage(NULL),
    p_publisher(NULL), p_book(NULL),
    p_fontSize(NULL), p_dateFormat(NULL),
    p_timeFormat(NULL), p_unit(NULL), p_elementColours(NULL), p_stateIconStyle(NULL), p_systemFont(NULL), p_beepError(NULL), p_beepWarn(NULL),
    p_focus(NULL), p_quickTransp(NULL), p_ecceQmMoDiagram(NULL), p_updateCheck(NULL), p_updatePreviews(NULL), p_updateLocked(false), p_confirmExit(NULL), p_closeShells(NULL),
    p_savePasswords(NULL), p_showBusy(NULL), p_alwaysOnTop(NULL),
    p_leftClickNewApp(NULL), p_orientation(NULL),
    p_localFolder(NULL), p_changeFolder(NULL), p_openFolder(NULL),
    p_localNote(NULL), p_serverList(NULL), p_addServer(NULL),
    p_editServer(NULL), p_removeServer(NULL), p_changeServerPassword(NULL),
    p_saveConfiguration(NULL), p_loadConfiguration(NULL),
    p_resetAll(NULL), p_restoring(true)
{
  p_editor.choice = p_terminal.choice = p_browser.choice = NULL;
  p_editor.text = p_terminal.text = p_browser.text = NULL;

  ewxFrame::Create(parent, wxID_ANY, _("ECCE Preferences"), wxDefaultPosition,
                   wxDefaultSize,
                   wxCAPTION|wxSYSTEM_MENU|wxMINIMIZE_BOX|wxCLOSE_BOX);

  SetIcon(ewxBitmap::icon("gateway64.xpm"));
  SetName("Preferences");

  p_publisher = new JMSPublisher("GlobalPrefs");

  wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
  p_book = new ewxNotebook(this, wxID_ANY);

  wxPanel* general = new wxPanel(p_book);
  createGeneralPage(general);
  p_book->AddPage(general, _("General"));

  wxPanel* colours = new wxPanel(p_book);
  createColoursPage(colours);
  p_book->AddPage(colours, _("Colours"));

  wxPanel* programs = new wxPanel(p_book);
  createProgramsPage(programs);
  p_book->AddPage(programs, _("External programs"));

  wxPanel* data = new wxPanel(p_book);
  createDataPage(data);
  p_book->AddPage(data, _("Data"));

  wxPanel* codes = new wxPanel(p_book);
  createCodesPage(codes);
  p_book->AddPage(codes, _("Codes"));

  wxPanel* windows = new wxPanel(p_book);
  createWindowsPage(windows);
  p_book->AddPage(windows, _("Windows and tabs"));

  wxPanel* advanced = new wxPanel(p_book);
  createAdvancedPage(advanced);
  p_book->AddPage(advanced, _("Advanced"));

  if (gatewayWindowEnabled()) {
    wxPanel* gw = new wxPanel(p_book);
    createGatewayPage(gw);
    p_book->AddPage(gw, _("Gateway window"));
  }

  top->Add(p_book, 1, wxGROW|wxALL, PAD);

  wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer(1);
  ewxButton* close = new ewxButton(this, wxID_CLOSE, _("Close"));
  buttons->Add(close, 0, wxALL, PAD);
  buttons->AddStretchSpacer(1);
  p_resetAll = new ewxButton(this, wxID_RESET, _("Reset All"));
  buttons->Add(p_resetAll, 0, wxALL, PAD);
  buttons->AddStretchSpacer(1);
  top->Add(buttons, 0, wxGROW);

  Bind(wxEVT_CLOSE_WINDOW, &GlobalPrefs::OnCloseWindow, this);
  close->Bind(wxEVT_BUTTON, &GlobalPrefs::OnCloseButton, this);
  p_resetAll->Bind(wxEVT_BUTTON, &GlobalPrefs::OnResetAll, this);

  // Attached only once the tree is complete, so nothing lays out a
  // half-built sizer during construction.
  SetSizer(top);

  restoreSettings();
  p_restoring = false;
  updateResetButton();

  ensureSizeEventFilterInstalled();
  g_suppressSizeEvents = true;
  top->Fit(this);
  Layout();
  g_suppressSizeEvents = false;
  top->SetSizeHints(this);
  Centre();

  Show(false);
}


GlobalPrefs::~GlobalPrefs()
{
  //  No save here: every change is saved when it is made, and a copy of
  //  this window that another app (the gateway) built at its start would
  //  otherwise write its stale settings back when that app exits.
  delete p_publisher;
  p_publisher = NULL;
}


void GlobalPrefs::createGeneralPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);

  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page, _("Appearance and units"));
  wxFlexGridSizer* grid = new wxFlexGridSizer(2, PAD, PAD);
  box->Add(grid, 0, wxGROW|wxALL, PAD);

  wxWindow* sb = box->GetStaticBox();
  int c;
  // No colour theme: windows take the desktop's GTK theme (#210).
  ewxChoice** choices[] = {&p_fontSize, &p_dateFormat,
                           &p_timeFormat, &p_unit};
  const wxString labels[] = {_("Font Size:"),
                            _("Date Format:"), _("Time Format:"), _("Units:")};
  for (c = 0; c < 4; c++) {
    grid->Add(new ewxStaticText(sb, wxID_ANY, labels[c]), 0,
              wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL);
    *choices[c] = new ewxChoice(sb, wxID_ANY);
    grid->Add(*choices[c], 0, wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL);
    (*choices[c])->Bind(wxEVT_CHOICE, &GlobalPrefs::OnGlobalChange, this);
  }

  p_fontSize->Append(_("Small"));
  p_fontSize->Append(_("Medium"));
  p_fontSize->Append(_("Large"));
  p_fontSize->Append(_("Extra Large"));

  for (int i = 0; i < TDateTime::NODATE; i++) {
    p_dateFormat->Append(TDateTime::getDateFormatName
                         ((TDateTime::DateFormat)i).c_str());
  }
  for (int j = 0; j <= TDateTime::NOTIME; j++) {
    p_timeFormat->Append(TDateTime::getTimeFormatName
                         ((TDateTime::TimeFormat)j).c_str());
  }
  vector<string> unitNames = UnitFactory::getInstance().getFullFamilyNames();
  for (size_t k = 0; k < unitNames.size(); k++) {
    p_unit->Append(unitNames[k]);
  }
  // ECCE's windows are dense, so they use 10 pt unless the user asks for
  // the desktop's size.  Fonts are set when a window is created.
  p_systemFont = new ewxCheckBox(sb, wxID_ANY,
      _("Use the system font size (takes effect when applications are next started)"),
      wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_systemFont->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  box->Add(p_systemFont, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  outer->Add(box, 0, wxGROW|wxALL, PAD);

  wxStaticBoxSizer* box2 = new wxStaticBoxSizer(wxVERTICAL, page, _("Behavior"));
  wxWindow* sb2 = box2->GetStaticBox();
  ewxCheckBox** checks[] = {&p_beepError, &p_beepWarn, &p_focus,
                            &p_confirmExit, &p_closeShells, &p_savePasswords};
  const wxString clabels[] = {
    _("Beep on errors"), _("Beep on warnings"),
    _("Focus follows mouse over input fields"),
    _("Ask for confirmation on exit"),
    _("Close remote shells on exit"),
    _("Save data and compute server passwords between sessions")};
  for (c = 0; c < 6; c++) {
    *checks[c] = new ewxCheckBox(sb2, wxID_ANY, clabels[c],
                                 wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
    box2->Add(*checks[c], 0, wxALL, 3);
    // Exit and password items belong to the session, not to every app.
    (*checks[c])->Bind(wxEVT_CHECKBOX,
                       c < 3 ? &GlobalPrefs::OnGlobalChange
                             : &GlobalPrefs::OnGatewayChange, this);
  }
  p_updateCheck = new ewxCheckBox(sb2, wxID_ANY, _("Check for new releases"),
                                  wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_updateCheck->SetToolTip(_("At most once a day, ECCE asks GitHub which "
      "releases exist, sending nothing but its version. Nothing is "
      "downloaded or installed."));
  p_updateCheck->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  box2->Add(p_updateCheck, 0, wxALL, 3);
  p_updatePreviews = new ewxCheckBox(sb2, wxID_ANY,
      _("Also tell me about previews (alpha and beta releases)"),
      wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_updatePreviews->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  box2->Add(p_updatePreviews, 0, wxLEFT|wxTOP|wxBOTTOM, 3 + 2*PAD);
  p_updateCheck->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) {
    updateUpdateControls();
    e.Skip();
  });
  {
    string why;
    if (ReleaseCheck::disabledByEnvironment())
      why = "ECCE_NO_UPDATE_CHECK is set, so no check is made.";
    else if (ReleaseCheck::disabledBySite())
      why = "The administrator of this installation has switched the check off.";
    if (!why.empty()) {
      p_updateLocked = true;
      box2->Add(new ewxStaticText(sb2, wxID_ANY, wxString::FromUTF8(why.c_str())),
                0, wxLEFT|wxBOTTOM, PAD*2);
    }
  }
  outer->Add(box2, 0, wxGROW|wxALL, PAD);

  wxStaticBoxSizer* box3 = new wxStaticBoxSizer(wxVERTICAL, page, _("3D viewer"));
  p_quickTransp = new ewxCheckBox(box3->GetStaticBox(), wxID_ANY,
      _("Quick transparency (faster, less accurate where orbital lobes overlap)"),
      wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_quickTransp->SetToolTip(_("Applies the next time an orbital or isosurface "
      "is shown in the Builder. Large scenes switch to this automatically."));
  p_quickTransp->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  box3->Add(p_quickTransp, 0, wxALL, 3);
  box3->Add(new ewxStaticText(box3->GetStaticBox(), wxID_ANY,
      _("Applies the next time an orbital or isosurface is shown in the Builder.")),
      0, wxLEFT|wxBOTTOM, PAD);
  outer->Add(box3, 0, wxGROW|wxALL, PAD);

  // Off by default: in some labs students draw the ECCE-QM diagram
  // themselves.  Other codes always offer it.
  wxStaticBoxSizer* box4 = new wxStaticBoxSizer(wxVERTICAL, page, _("Molecular orbitals"));
  p_ecceQmMoDiagram = new ewxCheckBox(box4->GetStaticBox(), wxID_ANY,
      _("Show the MO diagram for ECCE-QM calculations"),
      wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_ecceQmMoDiagram->SetToolTip(_("The MO diagram is always offered for the "
      "other codes. Applies the next time a calculation is opened in the Builder."));
  p_ecceQmMoDiagram->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  box4->Add(p_ecceQmMoDiagram, 0, wxALL, 3);
  if (Ecce::ecceHideMoDiagram()) {
    p_ecceQmMoDiagram->Enable(false);
    box4->Add(new ewxStaticText(box4->GetStaticBox(), wxID_ANY,
        _("The administrator of this installation has switched the MO diagram off.")),
        0, wxLEFT|wxBOTTOM, PAD);
  }
  outer->Add(box4, 0, wxGROW|wxALL, PAD);

  wxStaticBoxSizer* profiles = new wxStaticBoxSizer(wxVERTICAL, page,
                                                     _("Configuration Profiles"));
  wxWindow* profileBox = profiles->GetStaticBox();
  profiles->Add(new ewxStaticText(profileBox, wxID_ANY,
      _("Save or load data server and compute resource settings as a JSON file.")),
      0, wxLEFT|wxRIGHT|wxTOP, PAD);
  wxBoxSizer* profileButtons = new wxBoxSizer(wxHORIZONTAL);
  p_saveConfiguration = new ewxButton(profileBox, wxID_ANY,
                                       _("Save Configuration..."));
  p_loadConfiguration = new ewxButton(profileBox, wxID_ANY,
                                       _("Load Configuration..."));
  profileButtons->Add(p_saveConfiguration, 0, wxRIGHT, PAD);
  profileButtons->Add(p_loadConfiguration, 0);
  profiles->Add(profileButtons, 0, wxALL, PAD);
  outer->Add(profiles, 0, wxGROW|wxALL, PAD);

  p_saveConfiguration->Bind(wxEVT_BUTTON, &GlobalPrefs::OnSaveConfiguration, this);
  p_loadConfiguration->Bind(wxEVT_BUTTON, &GlobalPrefs::OnLoadConfiguration, this);

  page->SetSizer(outer);
}


void GlobalPrefs::createColoursPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page, _("Element colours"));
  wxWindow* sb = box->GetStaticBox();
  wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new ewxStaticText(sb, wxID_ANY, _("Colour scheme:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_elementColours = new ewxChoice(sb, wxID_ANY);
  p_elementColours->Append(_("Jmol"));
  p_elementColours->Append(_("ECCE (classic)"));
  p_elementColours->Bind(wxEVT_CHOICE, &GlobalPrefs::OnColourScheme, this);
  row->Add(p_elementColours, 0, wxALIGN_CENTER_VERTICAL);
  box->Add(row, 0, wxALL, PAD);
  box->Add(new ewxStaticText(sb, wxID_ANY,
      _("Used for the atoms in the 3D viewer, the periodic table and\n"
        "thumbnails. An open Builder changes at once; other windows\n"
        "change when they are next opened.")), 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  outer->Add(box, 0, wxGROW|wxALL, PAD);

  wxStaticBoxSizer* box2 = new wxStaticBoxSizer(wxVERTICAL, page, _("Run-state icons"));
  wxWindow* sb2 = box2->GetStaticBox();
  wxBoxSizer* row2 = new wxBoxSizer(wxHORIZONTAL);
  row2->Add(new ewxStaticText(sb2, wxID_ANY, _("Style:")), 0,
            wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_stateIconStyle = new ewxChoice(sb2, wxID_ANY);
  p_stateIconStyle->Append(_("Flat"));
  p_stateIconStyle->Append(_("Shaded"));
  p_stateIconStyle->Bind(wxEVT_CHOICE, &GlobalPrefs::OnStateIconStyle, this);
  row2->Add(p_stateIconStyle, 0, wxALIGN_CENTER_VERTICAL);
  box2->Add(row2, 0, wxALL, PAD);
  box2->Add(new ewxStaticText(sb2, wxID_ANY,
      _("The small state icons in the Organizer tree and legend. An open\n"
        "Organizer changes at once; other windows change when they are\n"
        "next opened.")), 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  outer->Add(box2, 0, wxGROW|wxALL, PAD);
  page->SetSizer(outer);
}


void GlobalPrefs::showColoursPage()
{
  for (size_t i = 0; i < p_book->GetPageCount(); i++)
    if (p_book->GetPageText(i) == _("Colours")) p_book->SetSelection(i);
}


bool GlobalPrefs::chooseColourScheme(const string& scheme)
{
  if (scheme != "jmol" && scheme != "ecce") return false;
  p_elementColours->SetSelection(scheme == "ecce" ? 1 : 0);
  wxCommandEvent event(wxEVT_CHOICE, p_elementColours->GetId());
  event.SetEventObject(p_elementColours);
  p_elementColours->GetEventHandler()->ProcessEvent(event);
  return true;
}


string GlobalPrefs::colourSchemeShown() const
{
  return p_elementColours->GetSelection() == 1 ? "ecce" : "jmol";
}


void GlobalPrefs::OnColourScheme(wxCommandEvent& event)
{
  saveSettings();
  TPerTab::applyColourScheme();
  JMSMessage * blankMsg = p_publisher->newMessage();
  p_publisher->publish("ecce_preferences_pertab", *blankMsg);
  delete blankMsg;
}


// The Organizer subscribes to the misc message and redraws its tree.
void GlobalPrefs::OnStateIconStyle(wxCommandEvent& event)
{
  saveSettings();
  WxState::refreshStyle();
  JMSMessage * blankMsg = p_publisher->newMessage();
  p_publisher->publish("ecce_preferences_misc", *blankMsg);
  delete blankMsg;
}


GlobalPrefs::ProgramRow GlobalPrefs::makeProgramRow(wxWindow* page,
    wxSizer* sizer, const wxString& label, const vector<string>& labels,
    const vector<string>& presets, const char* prefKey)
{
  ProgramRow row;
  row.presets = presets;
  row.prefKey = prefKey;

  sizer->Add(new ewxStaticText(page, wxID_ANY, label), 0,
             wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL);
  wxBoxSizer* line = new wxBoxSizer(wxHORIZONTAL);
  row.choice = new ewxChoice(page, ID_PROGRAM_CHOICE);
  for (size_t i = 0; i < labels.size(); i++) row.choice->Append(labels[i]);
  row.text = new ewxTextCtrl(page, ID_PROGRAM_TEXT, wxEmptyString,
                             wxDefaultPosition, wxSize(220, -1));
  line->Add(row.choice, 0, wxALIGN_CENTER_VERTICAL);
  line->Add(row.text, 1, wxLEFT|wxALIGN_CENTER_VERTICAL, PAD);
  sizer->Add(line, 1, wxGROW);

  row.choice->Bind(wxEVT_CHOICE, &GlobalPrefs::OnProgramChoice, this);
  row.text->Bind(wxEVT_TEXT, &GlobalPrefs::OnProgramText, this);
  return row;
}


void GlobalPrefs::createProgramsPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page, _("External programs"));
  wxWindow* sb = box->GetStaticBox();
  wxFlexGridSizer* grid = new wxFlexGridSizer(2, PAD, PAD);
  grid->AddGrowableCol(1);
  box->Add(grid, 0, wxGROW|wxALL, PAD);

#ifdef __APPLE__
  const char* edPresets[] = {"", "open -e", "vi", "vim", "nano", "emacs -nw"};
  const char* edDefault = "Default (open -t)";
  const char* termPresets[] = {"", "xterm"};
  const char* termDefault = "Default (Terminal)";
#else
  const char* edPresets[] = {"", "vi", "vim", "nano", "emacs", "gedit",
                             "geany", "kate"};
  const char* edDefault = "Default (vi)";
  const char* termPresets[] = {"", "xterm", "x-terminal-emulator", "konsole"};
  const char* termDefault = "Default (xterm)";
#endif
  const int nEd = sizeof(edPresets)/sizeof(edPresets[0]);
  vector<string> edVals(edPresets, edPresets + nEd);
  vector<string> edLabels;
  edLabels.push_back(edDefault);
  for (int i = 1; i < nEd; i++) edLabels.push_back(edPresets[i]);
  edLabels.push_back("Other");
  p_editor = makeProgramRow(sb, grid, _("Editor:"), edLabels, edVals,
                            PrefLabels::EDITOR);
#ifdef __APPLE__
  p_editor.choice->SetToolTip(_("Default uses VISUAL or EDITOR when set, otherwise open -t"));
#else
  p_editor.choice->SetToolTip(_("Default uses VISUAL or EDITOR when set, otherwise vi"));
#endif

  const int nTerm = sizeof(termPresets)/sizeof(termPresets[0]);
  vector<string> termVals(termPresets, termPresets + nTerm);
  vector<string> termLabels;
  termLabels.push_back(termDefault);
  for (int i = 1; i < nTerm; i++) termLabels.push_back(termPresets[i]);
  termLabels.push_back("Other");
  p_terminal = makeProgramRow(sb, grid, _("Terminal:"), termLabels, termVals,
                              PrefLabels::TERMINAL);
  p_terminal.choice->SetToolTip(_("Runs terminal editors such as vi, and the shells that Organizer, Launcher and MD Prepare open, local or remote"));

  const char* brPresets[] = {"", "firefox", "firefox-esr", "chromium"};
  vector<string> brVals(brPresets, brPresets + 4);
  vector<string> brLabels;
  brLabels.push_back("Automatic");
  for (int i = 1; i < 4; i++) brLabels.push_back(brPresets[i]);
  brLabels.push_back("Other");
  p_browser = makeProgramRow(sb, grid, _("Web browser:"), brLabels, brVals,
                             PrefLabels::BROWSER);
  p_browser.choice->SetToolTip(_("Used for Help. Automatic uses xdg-open, x-www-browser or sensible-browser, whichever is found first"));

  outer->Add(box, 0, wxGROW|wxALL, PAD);

  outer->Add(new ewxStaticText(page, wxID_ANY,
#ifdef __APPLE__
      _("Default editor: VISUAL or EDITOR if set, otherwise open -t.\n"
#else
      _("Default editor: VISUAL or EDITOR if set, otherwise vi.\n"
#endif
        "Terminal editors (vi, vim, nano, emacs -nw) run in this terminal;\n"
        "Shells in a calculation directory use it too, locally and remotely.\n"
        "Choose Other to type a command; it may include arguments.")),
      0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);

  // Environment variables win over the settings above.
  string note = envOverrideNote("ECCE_EDITOR", "the editor");
  const char* more[][2] = {{"ECCE_TERMINAL", "the terminal"},
                           {"ECCE_BROWSER", "the browser"}};
  for (int i = 0; i < 2; i++) {
    string b = envOverrideNote(more[i][0], more[i][1]);
    if (!note.empty() && !b.empty()) note += "\n";
    note += b;
  }
  if (!note.empty()) {
    ewxStaticText* label = new ewxStaticText(page, wxID_ANY, note);
    outer->Add(label, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);
  }

  page->SetSizer(outer);
}


// One line for a variable that is set and so overrides its preference.
string GlobalPrefs::envOverrideNote(const char* var, const char* what)
{
  const char* v = getenv(var);
  if (v == NULL || *v == '\0') return "";
  return string(var) + "=" + v + " is set and overrides " + what +
         " setting.";
}


void GlobalPrefs::createCodesPage(wxWindow* page)
{
  p_codesPage = page;
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(new ewxStaticText(page, wxID_ANY,
      _("Tick the codes you use. Unticked codes are hidden when you make a\n"
        "new calculation (File > New, right-click New, Continue in Another\n"
        "Code, the workflow view, the Calculation Editor). Existing\n"
        "calculations of a hidden code open, rerun and analyse as before.")),
      0, wxALL, PAD);
  p_codesNote = new ewxStaticText(page, wxID_ANY, "");
  outer->Add(p_codesNote, 0, wxLEFT|wxRIGHT, PAD);

  wxScrolledWindow* scroll = new wxScrolledWindow(page, wxID_ANY,
      wxDefaultPosition, wxSize(-1, 300), wxVSCROLL);
  scroll->SetScrollRate(0, 10);
  p_codesList = new wxBoxSizer(wxVERTICAL);
  for (const CodeChoice::Info& info : CodeChoice::known()) {
    CodeRow r;
    r.name = info.name;
    wxBoxSizer* row = new wxBoxSizer(wxVERTICAL);
    wxString label = wxString::FromUTF8(info.display.c_str());
    if (!info.core) label += _(" (experimental)");
    r.box = new ewxCheckBox(scroll, wxID_ANY, label, wxDefaultPosition,
                            wxDefaultSize, wxCHK_2STATE);
    r.box->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { saveCodes(); });
    row->Add(r.box, 0, wxTOP, PAD);
    row->Add(new ewxStaticText(scroll, wxID_ANY,
        wxString::FromUTF8(info.text.c_str())), 0, wxLEFT, PAD*3);
    r.row = row;
    p_codesList->Add(row, 0, wxGROW|wxLEFT|wxRIGHT, PAD);
    p_codeRows.push_back(r);
  }
  scroll->SetSizer(p_codesList);
  outer->Add(scroll, 1, wxGROW|wxALL, PAD);

  wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
  ewxButton* all = new ewxButton(page, wxID_ANY, _("Show all"));
  ewxButton* reg = new ewxButton(page, wxID_ANY, _("Only registered"));
  all->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    for (CodeRow& r : p_codeRows) r.box->SetValue(true);
    saveCodes();
  });
  reg->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    for (CodeRow& r : p_codeRows)
      r.box->SetValue(r.name == "ECCE-QM" || CodeChoice::registeredCode(r.name));
    saveCodes();
  });
  buttons->Add(all, 0, wxRIGHT, PAD);
  buttons->Add(reg, 0);
  outer->Add(buttons, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  page->SetSizer(outer);
  updateCodesPage();
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
    if (e.IsShown()) updateCodesPage();
    e.Skip();
  });
}


void GlobalPrefs::updateCodesPage()
{
  vector<string> shown = CodeChoice::shownCodes();
  for (CodeRow& r : p_codeRows)
    r.box->SetValue(std::find(shown.begin(), shown.end(), r.name) != shown.end());
  const int hidden = CodeChoice::hiddenCount();
  p_codesNote->SetLabel(hidden == 0 ? _("All codes are offered.")
      : wxString::FromUTF8((std::to_string(hidden) + (hidden == 1 ?
          " code is hidden when making new calculations." :
          " codes are hidden when making new calculations.")).c_str()));
}


void GlobalPrefs::saveCodes()
{
  vector<string> on;
  for (CodeRow& r : p_codeRows)
    if (r.box->GetValue()) on.push_back(r.name);
  CodeChoice::setShown(on);
  updateCodesPage();
}


void GlobalPrefs::showCodesPage(bool hiddenFirst)
{
  updateCodesPage();
  // Hidden codes first when asked, then the core codes in their fixed
  // order, then the experimental ones (the order of CodeChoice::known()).
  vector<CodeRow> order;
  if (hiddenFirst)
    for (CodeRow& r : p_codeRows) if (!r.box->GetValue()) order.push_back(r);
  for (const CodeChoice::Info& info : CodeChoice::known())
    for (CodeRow& r : p_codeRows)
      if (r.name == info.name &&
          !(hiddenFirst && !r.box->GetValue())) order.push_back(r);
  for (CodeRow& r : p_codeRows) p_codesList->Detach(r.row);
  for (CodeRow& r : order)
    p_codesList->Add(r.row, 0, wxGROW|wxLEFT|wxRIGHT, PAD);
  p_codeRows = order;
  // Set the boxes again after the move so what is drawn is the stored state.
  updateCodesPage();
  p_codesList->Layout();
  p_codesPage->Layout();
  p_codesPage->Refresh();
  for (size_t i = 0; i < p_book->GetPageCount(); i++)
    if (p_book->GetPageText(i) == _("Codes")) p_book->SetSelection(i);
}


// "prefs codes list|page|tick NAME on|off|all|registered|snap PATH"
string GlobalPrefs::codesTest(const string& line)
{
  std::istringstream in(line);
  string op, name, state;
  in >> op >> name >> state;
  if (op == "page") {
    showCodesPage(name == "hiddenfirst");
    return "ok";
  }
  if (op == "tick") {
    for (CodeRow& r : p_codeRows) {
      if (r.name != name) continue;
      r.box->SetValue(state == "on");
      saveCodes();
      return "ok";
    }
    return "unknown code";
  }
  if (op == "all" || op == "registered") {
    for (CodeRow& r : p_codeRows)
      r.box->SetValue(op == "all" || r.name == "ECCE-QM" ||
                      CodeChoice::registeredCode(r.name));
    saveCodes();
    return "ok";
  }
  if (op == "list") {
    string out = "hidden=" + std::to_string(CodeChoice::hiddenCount());
    vector<string> shown = CodeChoice::shownCodes();
    for (const CodeChoice::Info& i : CodeChoice::known())
      out += " " + i.name + "=" +
             (std::find(shown.begin(), shown.end(), i.name) != shown.end()
              ? "on" : "off");
    return out;
  }
  // What the page itself holds: the rows in order with their boxes, and the
  // count line, to compare with "list".
  if (op == "page-state") {
    string out = "note=" + string(p_codesNote->GetLabel().ToUTF8()) + " rows=";
    for (CodeRow& r : p_codeRows)
      out += r.name + "=" + (r.box->GetValue() ? "on" : "off") + ",";
    return out;
  }
  return "unknown";
}


void GlobalPrefs::createAdvancedPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  ewxStaticText* intro = new ewxStaticText(page, wxID_ANY,
      _("These switches are for testing and troubleshooting; leave them\n"
        "off unless you are asked to turn one on.\n"
        "A change applies to programs started afterwards; a program that\n"
        "is already open keeps its settings until it is restarted."));
  outer->Add(intro, 0, wxALL, PAD);

  wxBoxSizer* glLine = new wxBoxSizer(wxHORIZONTAL);
  glLine->Add(new ewxStaticText(page, wxID_ANY, _("OpenGL drawing:")), 0,
              wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_glPath = new ewxChoice(page, wxID_ANY);
  p_glPath->Append(_("Automatic"));
  p_glPath->Append(_("Software-safe"));
  p_glPath->Append(_("Hardware"));
  p_glPath->SetSelection(0);
  p_glPath->Bind(wxEVT_CHOICE, &GlobalPrefs::OnGlobalChange, this);
  glLine->Add(p_glPath, 0, wxALIGN_CENTER_VERTICAL);
  outer->Add(glLine, 0, wxLEFT|wxRIGHT, PAD);
  string glNote = "Automatic picks by the OpenGL renderer the 3-D view runs on.";
  if (EnvSwitches::setExplicitly("ECCE_GL_PATH"))
    glNote += string("\nECCE_GL_PATH=") + getenv("ECCE_GL_PATH") +
              " is set in the environment and wins.";
  outer->Add(new ewxStaticText(page, wxID_ANY, wxString::FromUTF8(glNote)),
             0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*3);

  const vector<EnvSwitches::Entry>& list = EnvSwitches::all();
  for (size_t i = 0; i < list.size(); i++) {
    const EnvSwitches::Entry& e = list[i];
    AdvancedRow row;
    row.file = NULL;
    row.choose = NULL;
    row.box = new ewxCheckBox(page, wxID_ANY, wxString::FromUTF8(e.label),
                              wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
    row.box->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
    outer->Add(row.box, 0, wxLEFT|wxRIGHT|wxTOP, PAD);
    string desc = e.description;
    for (size_t j = 0; j < e.vars.size(); j++)
      if (EnvSwitches::setExplicitly(e.vars[j].name))
        desc += string("\n") + e.vars[j].name + " is set in the environment and wins.";
    outer->Add(new ewxStaticText(page, wxID_ANY, wxString::FromUTF8(desc)),
               0, wxLEFT|wxRIGHT, PAD*3);
    if (e.takesFile) {
      wxBoxSizer* line = new wxBoxSizer(wxHORIZONTAL);
      row.file = new ewxTextCtrl(page, wxID_ANY, "", wxDefaultPosition,
                                 wxSize(320, -1));
      row.file->Bind(wxEVT_TEXT, &GlobalPrefs::OnGlobalChange, this);
      row.choose = new ewxButton(page, wxID_ANY, _("Choose..."));
      row.choose->Bind(wxEVT_BUTTON, &GlobalPrefs::OnChooseAdvancedFile, this);
      line->Add(row.file, 1, wxALIGN_CENTER_VERTICAL);
      line->Add(row.choose, 0, wxLEFT, PAD);
      outer->Add(line, 0, wxGROW|wxLEFT|wxRIGHT|wxTOP, PAD*3);
    }
    p_advanced.push_back(row);
  }
  // ssh passwords kept with "Remember on this computer": host names only.
  if (SecretStore::available()) {
    wxStaticBoxSizer* rb = new wxStaticBoxSizer(wxVERTICAL, page,
                                                _("Remembered ssh logins"));
    wxListBox* list = new wxListBox(rb->GetStaticBox(), wxID_ANY);
    auto fill = [list]() {
      list->Clear();
      for (const SecretStore::Login& l : SecretStore::remembered())
        list->Append(wxString::FromUTF8((l.user + "@" + l.host + ":" +
            std::to_string(l.port) + (l.jump.empty() ? "" : " via " + l.jump)).c_str()));
    };
    fill();
    ewxButton* forget = new ewxButton(rb->GetStaticBox(), wxID_ANY, _("Forget"));
    forget->Bind(wxEVT_BUTTON, [list, fill](wxCommandEvent&) {
      int sel = list->GetSelection();
      std::vector<SecretStore::Login> all = SecretStore::remembered();
      if (sel >= 0 && sel < (int)all.size()) {
        SecretStore::forgetRemembered(all[sel]);
        fill();
      }
    });
    rb->Add(list, 1, wxGROW|wxALL, PAD);
    rb->Add(forget, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
    outer->Add(rb, 0, wxGROW|wxALL, PAD);
  }
  page->SetSizer(outer);
}


bool GlobalPrefs::tickAdvanced(const string& key, bool on)
{
  const vector<EnvSwitches::Entry>& sw = EnvSwitches::all();
  for (size_t i = 0; i < sw.size() && i < p_advanced.size(); i++) {
    if (key != sw[i].key) continue;
    p_advanced[i].box->SetValue(on);
    wxCommandEvent ev(wxEVT_CHECKBOX, p_advanced[i].box->GetId());
    OnGlobalChange(ev);
    return true;
  }
  return false;
}


void GlobalPrefs::OnChooseAdvancedFile(wxCommandEvent& event)
{
  for (size_t i = 0; i < p_advanced.size(); i++) {
    if (p_advanced[i].choose != event.GetEventObject()) continue;
    wxFileDialog dlg(this, _("Log file"), "", p_advanced[i].file->GetValue(),
                     "*", wxFD_SAVE);
    if (dlg.ShowModal() == wxID_OK) {
      p_advanced[i].file->SetValue(dlg.GetPath());
      p_advanced[i].box->SetValue(true);
      saveSettings();
    }
  }
}


void GlobalPrefs::createDataPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page,
                                               _("Calculations on this computer"));
  wxWindow* sb = box->GetStaticBox();
  wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new ewxStaticText(sb, wxID_ANY, _("Folder:")), 0,
           wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_localFolder = new ewxTextCtrl(sb, wxID_ANY, wxEmptyString,
                                  wxDefaultPosition, wxSize(320, -1),
                                  wxTE_READONLY);
  row->Add(p_localFolder, 1, wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_changeFolder = new ewxButton(sb, wxID_ANY, _("Change..."));
  row->Add(p_changeFolder, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, PAD);
  p_openFolder = new ewxButton(sb, wxID_ANY, _("Open"));
  row->Add(p_openFolder, 0, wxALIGN_CENTER_VERTICAL);
  box->Add(row, 0, wxGROW|wxALL, PAD);
  outer->Add(box, 0, wxGROW|wxALL, PAD);

  wxStaticBoxSizer* sbox = new wxStaticBoxSizer(wxVERTICAL, page, _("Servers"));
  wxWindow* ss = sbox->GetStaticBox();
  p_serverList = new wxDataViewListCtrl(ss, wxID_ANY, wxDefaultPosition,
      wxSize(760, 140), wxDV_ROW_LINES|wxDV_VERT_RULES);
  p_serverList->AppendTextColumn(_("Name"), wxDATAVIEW_CELL_INERT, 130,
                                 wxALIGN_LEFT);
  p_serverList->AppendTextColumn(_("Type"), wxDATAVIEW_CELL_INERT, 100,
                                 wxALIGN_LEFT);
  p_serverList->AppendTextColumn(_("Address"), wxDATAVIEW_CELL_INERT, 360,
                                 wxALIGN_LEFT);
  p_serverList->AppendToggleColumn(_("Remote submission"),
      wxDATAVIEW_CELL_ACTIVATABLE, 160, wxALIGN_CENTER);
  p_serverList->SetToolTip(_("Remote submission applies to ECCE data servers. "
      "The data server must also be configured to allow it."));
  sbox->Add(p_serverList, 1, wxGROW|wxALL, PAD);
  wxBoxSizer* srow = new wxBoxSizer(wxHORIZONTAL);
  p_addServer = new ewxButton(ss, wxID_ANY, _("Add Server..."));
  p_editServer = new ewxButton(ss, wxID_ANY, _("Edit..."));
  p_removeServer = new ewxButton(ss, wxID_ANY, _("Remove"));
  p_changeServerPassword = new ewxButton(ss, wxID_ANY, _("Change Password"));
  p_changeServerPassword->SetToolTip(_("Change the password for the selected HTTPS data server."));
  p_removeServer->SetToolTip(_("Takes the server out of the list; nothing on "
                               "the server is deleted."));
  srow->Add(p_addServer, 0, wxRIGHT, PAD);
  srow->Add(p_editServer, 0, wxRIGHT, PAD);
  srow->Add(p_removeServer, 0, wxRIGHT, PAD);
  srow->Add(p_changeServerPassword, 0);
  sbox->Add(srow, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  outer->Add(sbox, 1, wxGROW|wxALL, PAD);

  p_localNote = new ewxStaticText(page, wxID_ANY, wxEmptyString);
  outer->Add(p_localNote, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD*2);

  wxStaticBoxSizer* fbox = new wxStaticBoxSizer(wxVERTICAL, page, _("Stored results"));
  wxWindow* fs = fbox->GetStaticBox();
  p_discardBinaries = new ewxCheckBox(fs, wxID_ANY,
      _("Discard the programs' own binary files once results.h5 is written"),
      wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_discardBinaries->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGlobalChange, this);
  fbox->Add(p_discardBinaries, 0, wxLEFT|wxRIGHT|wxTOP, PAD);
  fbox->Add(new ewxStaticText(fs, wxID_ANY,
      _("Applies to jobs that finish afterwards, Gaussian 16 checkpoints only.\n"
        "Continue from Final Orbitals then reads the orbitals from results.h5\n"
        "(the same basis set and atoms are needed).")),
      0, wxALL, PAD);
  outer->Add(fbox, 0, wxGROW|wxALL, PAD);
  page->SetSizer(outer);

  p_changeFolder->Bind(wxEVT_BUTTON, &GlobalPrefs::OnChangeDataFolder, this);
  p_openFolder->Bind(wxEVT_BUTTON, &GlobalPrefs::OnOpenDataFolder, this);
  p_addServer->Bind(wxEVT_BUTTON, &GlobalPrefs::OnAddServer, this);
  p_editServer->Bind(wxEVT_BUTTON, &GlobalPrefs::OnEditServer, this);
  p_removeServer->Bind(wxEVT_BUTTON, &GlobalPrefs::OnRemoveServer, this);
  p_changeServerPassword->Bind(wxEVT_BUTTON, &GlobalPrefs::OnChangeServerPassword, this);
  p_serverList->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                     &GlobalPrefs::OnServerSelect, this);
  p_serverList->Bind(wxEVT_DATAVIEW_ITEM_VALUE_CHANGED,
                     &GlobalPrefs::OnRemoteSubmitToggle, this);
  updateDataPage();
}


//  Where this computer keeps the calculations the next start uses: the
//  folder, or the own data server's files; "" when they are on a server
//  elsewhere and there is nothing here to open.
static string dataFolderToOpen(bool folderMode)
{
  if (folderMode) return LocalData::prefFolder();
  if (wxFileExists(remoteServerDir() + "/DataServers")) return "";
  string top = string(Ecce::realUserPrefPath()) + "dataserver/htdocs/Ecce";
  string mine = top + "/users/" + Ecce::serverUser();
  if (wxDirExists(mine)) return mine;
  return wxDirExists(top) ? top : "";
}


//  Set by the installation or by an earlier start: shown, not stored in
//  the user's ServerList.
static bool installationServer(string& address)
{
  if (getenv("ECCE_TEST_PREFS_ADMIN_SERVER") ||
      wxFileExists(string(Ecce::ecceHome()) + "/siteconfig/RemoteServer/DataServers") ||
      wxFileExists(string(Ecce::ecceHome()) + "/siteconfig/SharedBroker") ||
      wxFileExists(string(Ecce::realUserPrefPath()) + "mosquitto.server")) {
    address = _("Set by your administrator").ToStdString();
    return true;
  }
  return false;
}


static bool chosenEarlier(string& host)
{
  string f = string(Ecce::realUserPrefPath()) + "RemoteServer/DataServers";
  if (!wxFileExists(f)) return false;
  host = "";
  wxFile in(f);
  wxString text;
  if (in.IsOpened() && in.ReadAll(&text)) {
    int a = text.Find("<Url>"), b = text.Find("</Url>");
    if (a != wxNOT_FOUND && b > a) {
      host = text.Mid(a + 5, b - a - 5).ToStdString();
      while (host.size() > 1 && host[host.size() - 1] == '/')
        host.erase(host.size() - 1);
    }
  }
  return true;
}


void GlobalPrefs::updateDataPage()
{
  bool on = LocalData::prefEnabled();
  string folder = LocalData::prefFolder();
  string moveTo = LocalData::prefMoveTo();
  p_localFolder->SetValue(folder);
  string shown = dataFolderToOpen(on);
  p_openFolder->Enable(!shown.empty() && wxDirExists(shown));
  p_openFolder->SetToolTip(shown.empty() ?
      _("Your calculations are on a server on another computer.") :
      wxString::FromUTF8(shown.c_str()));

  p_serverRows.clear();
  p_serverList->DeleteAllItems();
  string addr;
  ServerRow r;
  if (installationServer(addr)) {
    EDSIServerCentral servers;
    vector<Bookmark>* providers = servers.getEDSIProviders();
    for (size_t i = 0; providers != NULL && i < providers->size(); ++i) {
      // Local data is a folder, not a server: it has no remote submission.
      if ((*providers)[i].getUrl().compare(0, 7, "file://") == 0) continue;
      r.kind = ServerRow::ADMIN;
      r.name = (*providers)[i].getName();
      r.type = "ecce";
      r.address = (*providers)[i].getUrl();
      r.username.clear();
      r.remoteSubmit = ServerList::remoteSubmitSelected(r.address);
      p_serverRows.push_back(r);
    }
    delete providers;
    if (p_serverRows.empty()) {
      r.kind = ServerRow::ADMIN;
      r.name = _("This installation").ToStdString();
      r.type = "ecce";
      r.address = addr;
      r.username.clear();
      r.remoteSubmit = false;
      p_serverRows.push_back(r);
    }
  } else if (chosenEarlier(addr)) {
    r.kind = ServerRow::EARLIER;
    r.name = _("Chosen at an earlier start").ToStdString();
    r.type = "ecce";
    r.address = addr;
    r.username.clear();
    r.remoteSubmit = ServerList::remoteSubmitSelected(r.address);
    p_serverRows.push_back(r);
  }
  vector<ServerEntry> mine = ServerList::load();
  for (size_t i = 0; i < mine.size(); i++) {
    r.kind = ServerRow::LISTED;
    r.name = mine[i].name;
    r.type = mine[i].type;
    r.address = mine[i].address;
    r.username = mine[i].username;
    r.remoteSubmit = r.type == "ecce" &&
                     ServerList::remoteSubmitSelected(r.address);
    p_serverRows.push_back(r);
  }
  for (size_t i = 0; i < p_serverRows.size(); i++) {
    wxVector<wxVariant> values;
    values.push_back(wxString::FromUTF8(p_serverRows[i].name.c_str()));
    values.push_back(wxString::FromUTF8(
        ServerList::typeLabel(p_serverRows[i].type).c_str()));
    values.push_back(wxString::FromUTF8(p_serverRows[i].address.c_str()));
    values.push_back(wxVariant(p_serverRows[i].remoteSubmit));
    p_serverList->AppendItem(values);
  }
  updateServerButtons();

  string note =
      "The folder holds your projects and calculations. A change takes\n"
      "effect the next time ECCE starts.";
  if (!moveTo.empty())
    note += "\n\nAt the next start ECCE will offer to move your calculations\n"
            "from " + folder + " to " + moveTo + ".";
  string now = LocalData::dir();
  note += "\n\nThis session keeps its calculations " +
          (now.empty() ? string("on a data server.") : "in " + now + ".");
  note += "\n\nRemote submission is Off for new servers. The data server must "
          "also be configured to allow it.";
  const char* env = getenv("ECCE_LOCAL_DATA");
  if (env && *env && !getenv("ECCE_LOCAL_DATA_FROM_PREF"))
    note += "\n" + envOverrideNote("ECCE_LOCAL_DATA", "the data folder");
  p_localNote->SetLabel(note);
  Layout();
}


long GlobalPrefs::selectedServer() const
{
  return p_serverList->GetSelectedRow();
}


void GlobalPrefs::updateServerButtons()
{
  long at = selectedServer();
  bool have = at >= 0 && at < (long)p_serverRows.size();
  int kind = have ? p_serverRows[at].kind : -1;
  bool httpsServer = false;
  if (have && p_serverRows[at].type == "ecce") {
    EcceURL url(p_serverRows[at].address);
    httpsServer = url.getProtocol() == "https";
  }
  p_editServer->Enable(kind == ServerRow::LISTED);
  p_removeServer->Enable(kind == ServerRow::LISTED || kind == ServerRow::EARLIER);
  p_changeServerPassword->Enable(have && httpsServer);
  p_changeServerPassword->SetToolTip(httpsServer
      ? _("Change the password for the selected HTTPS data server.")
      : _("Select an HTTPS ECCE data server to change its password."));
  p_removeServer->SetToolTip(kind == ServerRow::EARLIER ?
      _("Goes back to this computer's folder from the next start.") :
      _("Takes the server out of the list; nothing on the server is deleted."));
}


void GlobalPrefs::OnServerSelect(wxDataViewEvent& event)
{
  updateServerButtons();
}


void GlobalPrefs::OnRemoteSubmitToggle(wxDataViewEvent& event)
{
  if (event.GetColumn() != 3) return;
  const int row = p_serverList->ItemToRow(event.GetItem());
  if (row < 0 || row >= (int)p_serverRows.size()) return;

  ServerRow& server = p_serverRows[row];
  // ITEM_VALUE_CHANGED does not reliably carry the new toggle value on all
  // wxDataView backends. Read the updated value from the list model instead.
  wxVariant value;
  p_serverList->GetValue(value, row, 3);
  const bool selected = value.GetBool();
  if (server.type != "ecce" ||
      (server.address.compare(0, 7, "http://") != 0 &&
       server.address.compare(0, 8, "https://") != 0)) {
    p_serverList->SetValue(wxVariant(false), row, 3);
    server.remoteSubmit = false;
    return;
  }

  if (!ServerList::setRemoteSubmitSelected(server.address, selected)) {
    p_serverList->SetValue(wxVariant(server.remoteSubmit), row, 3);
    ewxMessageDialog error(this,
        _("The remote-submission preference could not be saved."),
        _("Data Server"), wxOK|wxICON_ERROR);
    error.ShowModal();
    return;
  }
  server.remoteSubmit = selected;
}


bool GlobalPrefs::loadServerCertificate(const string& address,
                                        const string& path,
                                        string& error)
{
  EcceURL url(address);
  if (url.getProtocol() != "https") {
    error = "A TLS certificate can only be assigned to an HTTPS data server.";
    return false;
  }

  std::ifstream file(path.c_str(), std::ios::binary);
  std::ostringstream contents;
  if (file) contents << file.rdbuf();
  if (!file || contents.str().empty()) {
    error = "The certificate file could not be read or is empty.";
    return false;
  }

  const ipc::CTLSClientSocket::port_type port = url.getPort() > 0
      ? (ipc::CTLSClientSocket::port_type)url.getPort()
      : (ipc::CTLSClientSocket::port_type)443;
  if (!ipc::CTLSClientSocket::storePinnedCertificate(
          url.getHost(), port, contents.str(), error)) return false;
  return true;
}


void GlobalPrefs::OnAddServer(wxCommandEvent& event)
{
  AddServerDialog dlg(this);
  dlg.ShowModal();
  updateDataPage();
}


void GlobalPrefs::OnEditServer(wxCommandEvent& event)
{
  long at = selectedServer();
  if (at < 0 || at >= (long)p_serverRows.size() ||
      p_serverRows[at].kind != ServerRow::LISTED) return;
  ServerEntry old;
  old.type = p_serverRows[at].type;
  old.name = p_serverRows[at].name;
  old.address = p_serverRows[at].address;
  old.username = p_serverRows[at].username;
  AddServerDialog dlg(this, &old);
  dlg.ShowModal();
  updateDataPage();
}


void GlobalPrefs::OnRemoveServer(wxCommandEvent& event)
{
  long at = selectedServer();
  if (at < 0 || at >= (long)p_serverRows.size()) return;
  const ServerRow& r = p_serverRows[at];
  if (r.kind == ServerRow::LISTED) {
    ServerList::remove(r.name);
  } else if (r.kind == ServerRow::EARLIER) {
    //  The server an earlier start recorded: what the start window did
    //  for "this computer" (the folder, the server set aside).
    wxString home = wxString::FromUTF8(Ecce::ecceHome());
#ifdef __WXMSW__
    wxString cmd = "\"" + home + "/python/python3w.exe\" \"" + home +
                   "/bin/ecce-first-start\" --apply local";
#else
    wxString cmd = home + "/bin/ecce-first-start --apply local";
#endif
    wxExecute(cmd, wxEXEC_SYNC|wxEXEC_HIDE_CONSOLE);
    ewxMessageDialog dlg(this,
        "From the next start, ECCE keeps your calculations in\n    " +
        LocalData::prefFolder() + "\n\nNothing on the server is deleted.",
        "ECCE data folder", wxOK|wxICON_INFORMATION, wxDefaultPosition);
    dlg.ShowModal();
  }
  updateDataPage();
}


void GlobalPrefs::OnChangeServerPassword(wxCommandEvent& event)
{
  long at = selectedServer();
  if (at < 0 || at >= (long)p_serverRows.size()) return;
  const ServerRow row = p_serverRows[at];
  EcceURL url(row.address);
  if (row.type != "ecce" || url.getProtocol() != "https") return;

  string username, oldPassword, newPassword;
  if (!askPasswordChange(this, row.username, username, oldPassword, newPassword))
    return;

  wxDialog progress(this, wxID_ANY, _("Change Data Server Password"),
      wxDefaultPosition, wxDefaultSize, wxCAPTION|wxSTAY_ON_TOP);
  wxBoxSizer* box = new wxBoxSizer(wxVERTICAL);
  box->Add(new wxStaticText(&progress, wxID_ANY,
      _("Changing the password on the data server...")), 0,
      wxALL|wxALIGN_CENTER, PAD*3);
  progress.SetSizerAndFit(box);
  progress.CentreOnParent();
  std::atomic<bool> done(false);
  bool changed = false;
  string error;
  wxTimer timer(&progress);
  progress.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
    if (done.load()) progress.EndModal(wxID_OK);
  }, timer.GetId());
  std::thread worker;
  try {
    worker = std::thread([&]() {
      try {
        changed = sendPasswordChange(row.address, username, oldPassword,
                                     newPassword, error);
      } catch (...) {
        error = "The password-change request failed.";
      }
      done.store(true);
    });
  } catch (...) {
    ewxMessageDialog fail(this, _("Could not start the password-change request."),
        _("Change Data Server Password"), wxOK|wxICON_EXCLAMATION);
    fail.ShowModal();
    return;
  }
  timer.Start(100);
  progress.ShowModal();
  timer.Stop();
  worker.join();
  oldPassword.clear();
  if (changed) {
    AuthCache::getCache().changePass(row.address, username, newPassword);
    newPassword.clear();
    ewxMessageDialog ok(this, _("The data-server password was changed."),
        _("Change Data Server Password"), wxOK|wxICON_INFORMATION);
    ok.ShowModal();
  } else {
    newPassword.clear();
    ewxMessageDialog fail(this, wxString::FromUTF8(error.c_str()),
        _("Change Data Server Password"), wxOK|wxICON_EXCLAMATION);
    fail.ShowModal();
  }
}


// The machines of a configuration file that were left out, for a message.
static wxString leftOutNote(const vector<string>& leftOut)
{
  if (leftOut.empty()) return wxEmptyString;
  const string list = JsonConfigurationProfile::leftOutList(leftOut);
  wxString text = wxString::FromUTF8(list.c_str());
  if (text.empty()) text = wxString::From8BitData(list.c_str());
  return "\n\n" + wxString(_("Left out:")) + "\n" + text;
}


void GlobalPrefs::OnSaveConfiguration(wxCommandEvent& event)
{
  wxFileDialog dlg(this, _("Save ECCE configuration"), wxEmptyString,
                   "ecce-configuration.json", "JSON files (*.json)|*.json",
                   wxFD_SAVE|wxFD_OVERWRITE_PROMPT);
  if (dlg.ShowModal() != wxID_OK) return;

  JsonConfigurationProfile::Profile profile;
  for (size_t i = 0; i < p_serverRows.size(); ++i) {
    const ServerRow& row = p_serverRows[i];
    if (row.kind == ServerRow::ADMIN || row.type != "ecce" || row.address.empty() ||
        row.address.find("@") != string::npos)
      continue;
    JsonConfigurationProfile::DataServer server;
    server.name = row.name;
    server.url = row.address;
    server.username = row.username;
    server.tlsCertificatePem = readPinnedCertificate(server.url);
    profile.dataServers.push_back(server);
  }

  profile.jobCreationCodes = CodeFactory::getMachineCodeNames();
  vector<string>* names = RefMachine::referenceNames(RefMachine::allMachines);
  for (size_t i = 0; names != NULL && i < names->size(); ++i) {
    if ((*names)[i] == "localhost") continue;
    RefMachine* machine = RefMachine::refLookup((*names)[i]);
    if (machine == NULL) continue;
    JsonConfigurationProfile::ComputeResource resource;
    resource.name = machine->refname();
    resource.host = machine->fullname();
    resource.vendor = machine->vendor();
    resource.model = machine->model();
    resource.processor = machine->proctype();
    resource.processors = machine->proccount();
    resource.nodes = machine->nodes();
    resource.allocationAccounts =
        machine->launchOptions().find("AA") != string::npos;
    MachinePreferences* prefs = MachinePreferences::lookup(machine->refname());
    const string localUser = Ecce::realUser();
    const string remoteUser = prefs == NULL ? string() : prefs->getUsername();
    resource.queueManager = "None";
    const QueueManager* queueManager = QueueManager::lookup(resource.name);
    if (queueManager != NULL) {
      resource.queueManager = queueManager->queueMgrName();
      const ESQHDict* queueDict = queueManager->queues();
      if (queueDict != NULL) {
        for (ESQHDict::const_iterator q = queueDict->begin();
             q != queueDict->end(); ++q) {
          const Queue* source = q->second;
          if (source == NULL) continue;
          JsonConfigurationProfile::Queue queue;
          queue.name = source->name();
          queue.minProcessors = source->minProcessors();
          queue.maxProcessors = source->maxProcessors();
          queue.maxCPU = source->runLimit();
          queue.maxMemory = source->memLimit();
          queue.minScratch = source->scratchLimit();
          queue.defProcessors = source->defProcessors();
          queue.defRun = source->defRun();
          queue.defMemory = source->defMemory();
          queue.defScratch = source->defScratch();
          queue.memUnits = source->memUnits();
          queue.requestLines = profileRequestLines(source->requestLines(),
                                                    localUser, remoteUser);
          resource.queues.push_back(queue);
        }
      }
    }
    map<string,string> config = RefMachine::config(machine->refname());
    const char* profileSettings[] = {
      "shell", "sourceFile", "allocationCommand", "frontendMachine",
      "frontendBypass", "perlPath", "pythonPath", "qmgrPath", "libPath", "xappsPath",
      "noRemoteAccess", "userSubmit", "singleConnect", "checkScratch",
      "isSameDomain"
    };
    for (size_t j = 0; j < sizeof(profileSettings)/sizeof(profileSettings[0]); ++j) {
      const string key = lowerAscii(profileSettings[j]);
      map<string,string>::const_iterator setting = config.find(key);
      if (setting == config.end() || setting->second.empty()) continue;
      const string& value = setting->second;
      if (!safeProfileValue(value, localUser, remoteUser) ||
          (!localUser.empty() && value.find("/" + localUser + "/") != string::npos) ||
          (!remoteUser.empty() && value.find("/" + remoteUser + "/") != string::npos))
        continue;
      JsonConfigurationProfile::Setting exported;
      exported.name = profileSettings[j];
      exported.value = value;
      resource.settings.push_back(exported);
    }
    for (size_t j = 0; j < profile.jobCreationCodes.size(); ++j) {
      const string& codeName = profile.jobCreationCodes[j];
      if (!machine->offersCode(codeName)) continue;
      JsonConfigurationProfile::Code code;
      code.name = codeName;
      code.program = RefMachine::exePath(codeName, machine->refname(),
                                         machine->vendor(), machine->model());
      const string modulesKey = lowerAscii(codeName) + "modules";
      map<string,string>::const_iterator modules = config.find(modulesKey);
      if (modules != config.end()) code.modules = splitWords(modules->second);
      map<string,string>::const_iterator setup =
          config.find(lowerAscii(codeName) + "_setup");
      if (setup != config.end() &&
          safeProfileValue(setup->second, localUser, remoteUser))
        code.setup = setup->second;
      map<string,string>::const_iterator command =
          config.find(lowerAscii(codeName) + "command");
      if (command != config.end() &&
          safeProfileValue(command->second, localUser, remoteUser))
        code.command = command->second;
      map<string,string>::const_iterator environment =
          config.find(lowerAscii(codeName) + "environment");
      if (environment != config.end() &&
          safeProfileValue(environment->second, localUser, remoteUser))
        code.environment = environment->second;
      // Do not export a literal local or remote login embedded in a custom
      // executable path. Module names are identifiers, not credentials.
      if ((!localUser.empty() &&
           code.program.find("/" + localUser + "/") != string::npos) ||
          (!remoteUser.empty() &&
           code.program.find("/" + remoteUser + "/") != string::npos) ||
          !safeProfileValue(code.program, localUser, remoteUser))
        code.program.clear();
      resource.codes.push_back(code);
    }
    profile.computeResources.push_back(resource);
    delete machine;
  }
  delete names;

  string error;
  const string path = dlg.GetPath().ToStdString();
  vector<string> machinesLeftOut;
  if (!JsonConfigurationProfile::save(path, profile, error, &machinesLeftOut)) {
    ewxMessageDialog message(this, wxString::FromUTF8(error.c_str()),
                             _("Save Configuration"), wxOK|wxICON_ERROR);
    message.ShowModal();
    return;
  }
  ewxMessageDialog message(this, _("Configuration saved.") +
                               leftOutNote(machinesLeftOut),
                           _("Save Configuration"), wxOK|wxICON_INFORMATION);
  message.ShowModal();
}


void GlobalPrefs::OnLoadConfiguration(wxCommandEvent& event)
{
  wxFileDialog dlg(this, _("Load ECCE configuration"), wxEmptyString,
                   wxEmptyString, "JSON files (*.json)|*.json",
                   wxFD_OPEN|wxFD_FILE_MUST_EXIST);
  if (dlg.ShowModal() != wxID_OK) return;

  JsonConfigurationProfile::Profile profile;
  string error;
  vector<string> machinesLeftOut;
  if (!JsonConfigurationProfile::load(dlg.GetPath().ToStdString(), profile,
                                      error, &machinesLeftOut)) {
    ewxMessageDialog message(this, wxString::FromUTF8(error.c_str()),
                             _("Load Configuration"), wxOK|wxICON_ERROR);
    message.ShowModal();
    return;
  }

  vector<ServerEntry> servers = ServerList::load();
  vector<ServerEntry> importedServers;
  for (size_t i = 0; i < profile.dataServers.size(); ++i) {
    ServerEntry server;
    server.type = "ecce";
    server.name = profile.dataServers[i].name;
    server.address = profile.dataServers[i].url;
    server.username = profile.dataServers[i].username;
    server.connectAtStart = false;
    string invalid = ServerList::check(server);
    if (!invalid.empty()) {
      ewxMessageDialog message(this, wxString::FromUTF8(invalid.c_str()),
                               _("Load Configuration"), wxOK|wxICON_ERROR);
      message.ShowModal();
      return;
    }
    for (size_t j = 0; j < importedServers.size(); ++j) {
      if (importedServers[j].name == server.name) {
        ewxMessageDialog message(this, _("The profile contains duplicate data server names."),
                                 _("Load Configuration"), wxOK|wxICON_ERROR);
        message.ShowModal();
        return;
      }
    }
    importedServers.push_back(server);
  }

  // Version 1 profiles contain code settings only and can be used with an
  // existing registration. Version 2 adds machine definitions; version 3
  // also carries data-server usernames.
  for (size_t i = 0; i < profile.computeResources.size(); ++i) {
    if (profile.version == 1) {
      RefMachine* machine = RefMachine::refLookup(profile.computeResources[i].name);
      if (machine == NULL) {
        string missing = profile.computeResources[i].name;
        ewxMessageDialog message(this,
            wxString::Format(_("This older profile does not contain enough details to create '%s'. Ask an administrator to export a new profile."),
                             wxString::FromUTF8(missing.c_str())),
            _("Load Configuration"), wxOK|wxICON_ERROR);
        message.ShowModal();
        return;
      }
      delete machine;
    }
    for (size_t j = 0; j < profile.computeResources[i].codes.size(); ++j) {
      const JsonConfigurationProfile::Code& code = profile.computeResources[i].codes[j];
      if (code.program.find_first_of("\r\n") != string::npos) {
        ewxMessageDialog message(this, _("A program path contains a line break."),
                                 _("Load Configuration"), wxOK|wxICON_ERROR);
        message.ShowModal();
        return;
      }
      for (size_t k = 0; k < code.modules.size(); ++k) {
        if (code.modules[k].find_first_of(" \t\r\n") != string::npos) {
          ewxMessageDialog message(this, _("A module name contains whitespace."),
                                   _("Load Configuration"), wxOK|wxICON_ERROR);
          message.ShowModal();
          return;
        }
      }
    }
  }

  std::ostringstream summary;
  summary << "This profile contains " << profile.dataServers.size()
          << " data servers, " << profile.computeResources.size()
          << " compute resources, and " << profile.jobCreationCodes.size()
          << " job creation codes.\n\n"
          << "Merge adds or updates the listed resources and keeps other user resources.\n"
          << "Replace removes ECCE servers absent from the profile and clears empty code paths and omitted shared settings on listed resources.\n"
          << "SSH folders, unlisted user resources, and site machine definitions are kept.\n"
          << "Data-server usernames are included; passwords and compute-resource login credentials are not.";
  ewxMessageDialog message(this, wxString::FromUTF8(summary.str().c_str()) +
                               leftOutNote(machinesLeftOut),
                           _("Apply Configuration"),
                           wxYES_NO|wxCANCEL|wxICON_QUESTION);
  message.SetButtonLabel(wxID_YES, _("Merge"));
  message.SetButtonLabel(wxID_NO, _("Replace"));
  const int choice = message.ShowModal();
  if (choice != wxID_YES && choice != wxID_NO) return;
  const bool replace = choice == wxID_NO;

  // Build and validate the new server list before writing it. Merge by name;
  // replace only the ECCE entries, preserving SSH folder configuration.
  vector<ServerEntry> updatedServers;
  for (size_t i = 0; i < servers.size(); ++i) {
    if (servers[i].type == "ssh" || !replace)
      updatedServers.push_back(servers[i]);
  }
  for (size_t i = 0; i < importedServers.size(); ++i) {
    bool replaced = false;
    for (size_t j = 0; j < updatedServers.size(); ++j) {
      if (updatedServers[j].name == importedServers[i].name) {
        if (updatedServers[j].type != "ecce") {
          ewxMessageDialog errorDlg(this,
              _("A server with the same name is already used by an SSH folder."),
              _("Load Configuration"), wxOK|wxICON_ERROR);
          errorDlg.ShowModal();
          return;
        }
        if (importedServers[i].username.empty())
          importedServers[i].username = updatedServers[j].username;
        updatedServers[j] = importedServers[i];
        replaced = true;
        break;
      }
    }
    if (!replaced) updatedServers.push_back(importedServers[i]);
  }

  if (profile.version >= 2) {
    for (size_t i = 0; i < profile.computeResources.size(); ++i) {
      const JsonConfigurationProfile::ComputeResource& resource = profile.computeResources[i];
      string form = "type=accept";
      form += ProcessMachine::field("siteconfig", "false");
      form += ProcessMachine::field("config", "external");
      form += ProcessMachine::field("machine", resource.host);
      form += ProcessMachine::field("name", resource.name);
      form += ProcessMachine::field(
          "vendor", resource.vendor.empty() ? "Unspecified" : resource.vendor);
      form += ProcessMachine::field(
          "model", resource.model.empty() ? "Unspecified" : resource.model);
      form += ProcessMachine::field(
          "processor", resource.processor.empty() ? "Unspecified" : resource.processor);
      form += ProcessMachine::field("procs", std::to_string(resource.processors));
      form += ProcessMachine::field("nodes", std::to_string(resource.nodes));
      form += ProcessMachine::field("ssh", "true");
      string registeredCodes;
      for (size_t j = 0; j < resource.codes.size(); ++j) {
        if (j) registeredCodes += ",";
        registeredCodes += resource.codes[j].name;
      }
      form += ProcessMachine::field("registeredcodes", registeredCodes);
      for (size_t j = 0; j < resource.codes.size(); ++j) {
        const JsonConfigurationProfile::Code& code = resource.codes[j];
        form += ProcessMachine::field(code.name,
                                      code.program.empty() ? "EMSL" : code.program);
      }
      form += ProcessMachine::field("AA",
                                    resource.allocationAccounts ? "true" : "false");
      form += ProcessMachine::field("qmgr", resource.queueManager);
      form += ProcessMachine::field("numQueues",
                                    std::to_string(resource.queues.size()));
      for (size_t j = 0; j < resource.queues.size(); ++j) {
        const JsonConfigurationProfile::Queue& queue = resource.queues[j];
        std::ostringstream details;
        details << "name|" << queue.name
                << ",minNodes|" << queue.minProcessors
                << ",maxNodes|" << queue.maxProcessors
                << ",maxCPU|" << queue.maxCPU
                << ",maxMemory|" << queue.maxMemory
                << ",minScratch|" << queue.minScratch
                << ",defProcessors|" << queue.defProcessors
                << ",defRun|" << queue.defRun
                << ",defMemory|" << queue.defMemory
                << ",defScratch|" << queue.defScratch
                << ",memUnits|" << queue.memUnits;
        string requestLines;
        static const char hex[] = "0123456789ABCDEF";
        for (size_t k = 0; k < queue.requestLines.size(); ++k) {
          const unsigned char c = static_cast<unsigned char>(queue.requestLines[k]);
          if (c == '%' || c == ',' || c == '|' || c == '\n' || c == '\r') {
            requestLines += '%';
            requestLines += hex[c >> 4];
            requestLines += hex[c & 15];
          } else requestLines += static_cast<char>(c);
        }
        details << ",requestLines|" << requestLines << ",";
        form += ProcessMachine::field("q" + std::to_string(j), details.str());
      }
      if (ProcessMachine::run(form) != 0) {
        const string failed = resource.name;
        ewxMessageDialog errorDlg(this,
            wxString::Format(_("Could not register compute resource '%s' in your user configuration."),
                             wxString::FromUTF8(failed.c_str())),
            _("Load Configuration"), wxOK|wxICON_ERROR);
        errorDlg.ShowModal();
        return;
      }
    }
  }

  // Write machine settings first. ConfigFile updates only the imported code
  // keys in the user's layer, leaving site definitions and unrelated settings
  // intact. Replace clears absent values for the codes in this profile.
  string prefDir = Ecce::realUserPrefPath();
  vector<ConfigFile> stagedConfigs;
  for (size_t i = 0; i < profile.computeResources.size(); ++i) {
    const JsonConfigurationProfile::ComputeResource& resource = profile.computeResources[i];
    ConfigFile config;
    const string configPath = prefDir + "CONFIG." + resource.name;
    if (!config.load(configPath)) {
      ewxMessageDialog errorDlg(this, _("Could not read a user machine configuration file."),
                                _("Load Configuration"), wxOK|wxICON_ERROR);
      errorDlg.ShowModal();
      return;
    }
    bool configValid = true;
    string configError;
    for (size_t j = 0; j < resource.settings.size(); ++j) {
      if (!config.set(resource.settings[j].name, resource.settings[j].value,
                      &configError)) {
        configValid = false;
        break;
      }
    }
    for (size_t j = 0; j < resource.codes.size(); ++j) {
      if (!configValid) break;
      const JsonConfigurationProfile::Code& code = resource.codes[j];
      string modules;
      for (size_t k = 0; k < code.modules.size(); ++k) {
        if (k) modules += " ";
        modules += code.modules[k];
      }
      const string modulesKey = lowerAscii(code.name) + "modules";
      if (!code.program.empty() && code.program != "EMSL") {
        if (!config.set(code.name, code.program, &configError)) {
          configValid = false;
          break;
        }
      } else if (replace) config.clear(code.name);
      if (!modules.empty()) {
        if (!config.set(modulesKey, modules, &configError)) {
          configValid = false;
          break;
        }
      } else if (replace) config.clear(modulesKey);
      const string codeKeys[] = {
        lowerAscii(code.name) + "_setup",
        lowerAscii(code.name) + "command",
        lowerAscii(code.name) + "environment"
      };
      const string codeValues[] = {code.setup, code.command, code.environment};
      for (size_t k = 0; k < 3; ++k) {
        if (!codeValues[k].empty()) {
          if (!config.set(codeKeys[k], codeValues[k], &configError)) {
            configValid = false;
            break;
          }
        } else if (replace) config.clear(codeKeys[k]);
      }
    }
    if (replace && profile.version >= 2) {
      const char* replaceable[] = {
        "shell", "sourceFile", "allocationCommand", "frontendMachine",
        "frontendBypass", "perlPath", "pythonPath", "qmgrPath", "libPath", "xappsPath",
        "noRemoteAccess", "userSubmit", "singleConnect", "checkScratch",
        "isSameDomain"
      };
      for (size_t j = 0; j < sizeof(replaceable)/sizeof(replaceable[0]); ++j) {
        bool included = false;
        for (size_t k = 0; k < resource.settings.size(); ++k)
          if (lowerAscii(resource.settings[k].name) == lowerAscii(replaceable[j]))
            included = true;
        if (!included) config.clear(replaceable[j]);
      }
    }
    if (!configValid) {
      ewxMessageDialog errorDlg(this, wxString::FromUTF8(configError.c_str()),
                                _("Load Configuration"), wxOK|wxICON_ERROR);
      errorDlg.ShowModal();
      return;
    }
    stagedConfigs.push_back(config);
  }
  for (size_t i = 0; i < stagedConfigs.size(); ++i) {
    string configError;
    if (stagedConfigs[i].modified() && !stagedConfigs[i].save(&configError)) {
      ewxMessageDialog errorDlg(this, wxString::FromUTF8(configError.c_str()),
                                _("Load Configuration"), wxOK|wxICON_ERROR);
      errorDlg.ShowModal();
      return;
    }
  }

  // Save each pin against its URL origin; host-only/global certificate state
  // is never changed by importing a profile.
  for (size_t i = 0; i < profile.dataServers.size(); ++i) {
    EcceURL url(profile.dataServers[i].url);
    int port = url.getPort();
    if (port < 0) port = 443;
    string certError;
    if (!ipc::CTLSClientSocket::storePinnedCertificate(
            url.getHost(), port, profile.dataServers[i].tlsCertificatePem,
            certError)) {
      ewxMessageDialog errorDlg(this, wxString::FromUTF8(certError.c_str()),
                                _("Load Configuration"), wxOK|wxICON_ERROR);
      errorDlg.ShowModal();
      return;
    }
  }
  if (!ServerList::save(updatedServers)) {
    ewxMessageDialog errorDlg(this, _("The data server list could not be saved."),
                              _("Load Configuration"), wxOK|wxICON_ERROR);
    errorDlg.ShowModal();
    return;
  }
  if (profile.version >= 2) {
    RefMachine::markUpdateUserPrefs();
    QueueManager::finalize();
  }
  updateDataPage();
  ewxMessageDialog done(this,
                        _("Configuration settings were applied. Compute resource login credentials were not imported; each user must configure their own login."),
                        _("Load Configuration"), wxOK|wxICON_INFORMATION);
  done.ShowModal();
}


void GlobalPrefs::OnChangeDataFolder(wxCommandEvent& event)
{
  string folder = LocalData::prefFolder();
  wxDirDialog dlg(this, _("Folder for ECCE calculations"), folder,
                  wxDD_DEFAULT_STYLE);
  if (dlg.ShowModal() != wxID_OK) return;
  string chosen = dlg.GetPath().ToStdString();
  if (chosen.empty()) return;
  // A folder already holding calculations is moved at the next start,
  // after asking; one that holds nothing yet is simply replaced.
  if (chosen == folder)
    LocalData::setPref(LocalData::prefEnabled(), folder, "");
  else if (LocalData::isEmptyOrMissing(folder))
    LocalData::setPref(LocalData::prefEnabled(), chosen, "");
  else
    LocalData::setPref(LocalData::prefEnabled(), folder, chosen);
  updateDataPage();
}


void GlobalPrefs::OnOpenDataFolder(wxCommandEvent& event)
{
  string folder = dataFolderToOpen(LocalData::prefEnabled());
  if (folder.empty()) return;
#ifdef __WXMSW__
  // There is no xdg-open; Explorer opens it (no console window either).
  wxString path = wxString::FromUTF8(folder.c_str());
  path.Replace("/", "\\");
  wxLaunchDefaultApplication(path);
  return;
#endif
#ifdef __APPLE__
  const char* argv[] = { "open", folder.c_str(), NULL };
#else
  const char* argv[] = { "xdg-open", folder.c_str(), NULL };
#endif
  wxExecute(const_cast<char**>(argv), wxEXEC_ASYNC);
}


void GlobalPrefs::createGatewayPage(wxWindow* page)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  p_showBusy = new ewxCheckBox(page, wxID_ANY, _("Show system busy icon"),
                               wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_alwaysOnTop = new ewxCheckBox(page, wxID_ANY, _("Always on top"),
                               wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_alwaysOnTop->SetToolTip(_("Your window manager may override this setting"));
  p_leftClickNewApp = new ewxCheckBox(page, wxID_ANY,
                               _("Left click invokes new tool"),
                               wxDefaultPosition, wxDefaultSize, wxCHK_2STATE);
  p_orientation = new ewxChoice(page, wxID_ANY);
  p_orientation->Append(_("Horizontal Orientation"));
  p_orientation->Append(_("Vertical Orientation"));

  ewxCheckBox* checks[] = {p_showBusy, p_alwaysOnTop, p_leftClickNewApp};
  for (int i = 0; i < 3; i++) {
    outer->Add(checks[i], 0, wxALL, 3);
    checks[i]->Bind(wxEVT_CHECKBOX, &GlobalPrefs::OnGatewayChange, this);
  }
  outer->Add(p_orientation, 0, wxALL, 3);
  p_orientation->Bind(wxEVT_CHOICE, &GlobalPrefs::OnGatewayChange, this);
  page->SetSizer(outer);
}


// The stored command for a row: "" for the default entry, the preset's own
// name, or the typed text for Other.
string GlobalPrefs::programValue(const ProgramRow& row)
{
  int sel = row.choice->GetSelection();
  if (sel < 0) return "";
  if (sel < (int)row.presets.size()) return row.presets[sel];
  return trim(row.text->GetValue().ToStdString());
}


void GlobalPrefs::setProgramRow(ProgramRow& row, const string& value)
{
  size_t found = row.presets.size();   // Other
  for (size_t i = 0; i < row.presets.size(); i++) {
    if (row.presets[i] == value) { found = i; break; }
  }
  row.choice->SetSelection((int)found);
  row.text->ChangeValue(found == row.presets.size() ? value : string(row.presets[found]));
  row.text->Enable(found == row.presets.size());
  row.text->setCustomDisabledStyle(found == row.presets.size());
}


void GlobalPrefs::OnProgramChoice(wxCommandEvent& event)
{
  ProgramRow* rows[] = {&p_editor, &p_terminal, &p_browser};
  for (int i = 0; i < 3; i++) {
    ProgramRow& row = *rows[i];
    if (event.GetEventObject() != row.choice) continue;
    int sel = row.choice->GetSelection();
    bool other = sel >= (int)row.presets.size();
    row.text->Enable(other);
    row.text->setCustomDisabledStyle(other);
    if (!other) row.text->ChangeValue(row.presets[sel]);
    else row.text->SetFocus();
  }
  saveSettings();
}


void GlobalPrefs::OnProgramText(wxCommandEvent& event)
{
  if (!p_restoring) saveSettings();
}


void GlobalPrefs::OnCloseWindow(wxCloseEvent& event)
{
  Show(false);
}


void GlobalPrefs::OnCloseButton(wxCommandEvent& event)
{
  Show(false);
}


void GlobalPrefs::OnResetAll(wxCommandEvent& event)
{
  p_restoring = true;
  if (!isDefaultGlobalPref()) {
    p_fontSize->SetSelection(p_fontSizeDefault);
    p_systemFont->SetValue(p_systemFontDefault);
    p_dateFormat->SetSelection(p_dateFormatDefault);
    p_timeFormat->SetSelection(p_timeFormatDefault);
    p_unit->SetSelection(p_unitDefault);
    p_elementColours->SetSelection(p_elementColoursDefault);
    p_stateIconStyle->SetSelection(p_stateIconStyleDefault);
    p_beepError->SetValue(p_beepErrorDefault);
    p_beepWarn->SetValue(p_beepWarnDefault);
    p_focus->SetValue(p_focusDefault);
    p_quickTransp->SetValue(p_quickTranspDefault);
    p_ecceQmMoDiagram->SetValue(p_ecceQmMoDiagramDefault);
    p_updateCheck->SetValue(p_updateCheckDefault);
    p_updatePreviews->SetValue(p_updatePreviewsDefault);
    for (size_t i = 0; i < p_advanced.size(); i++)
      p_advanced[i].box->SetValue(false);
    p_glPath->SetSelection(0);
    updateUpdateControls();
    OnGlobalChange(event);
  }

  if (!isDefaultGatewayPref()) {
    p_confirmExit->SetValue(p_confirmExitDefault);
    p_closeShells->SetValue(p_closeShellsDefault);
    p_savePasswords->SetValue(p_savePasswordsDefault);
    if (p_showBusy != NULL) {
      p_showBusy->SetValue(p_showBusyDefault);
      p_alwaysOnTop->SetValue(p_alwaysOnTopDefault);
      p_leftClickNewApp->SetValue(p_leftClickNewAppDefault);
      p_orientation->SetSelection(p_orientationDefault);
    }
    OnGatewayChange(event);
  }

  if (WindowLayout::preset() != WindowLayout::defaultPreset()) {
    WindowLayout::setPreset(WindowLayout::defaultPreset());
    updateWindowsPage();
  }

  if (!isDefaultPrograms()) {
    setProgramRow(p_editor, "");
    setProgramRow(p_terminal, "");
    setProgramRow(p_browser, "");
  }

  p_restoring = false;
  OnColourScheme(event);
  OnStateIconStyle(event);
  Refresh();
}


// Tell the other apps of this session that a global setting changed.
// The previews box follows the check; a switch set by the environment or
// the site greys both.
void GlobalPrefs::updateUpdateControls()
{
  p_updateCheck->Enable(!p_updateLocked);
  p_updatePreviews->Enable(!p_updateLocked && p_updateCheck->GetValue());
}


void GlobalPrefs::OnGlobalChange(wxCommandEvent& event)
{
  saveSettings();
  JMSMessage * blankMsg = p_publisher->newMessage();
  p_publisher->publish("ecce_preferences_misc", *blankMsg);
  delete blankMsg;
}


// Session settings are read by the Gateway process, which is told here.
void GlobalPrefs::OnGatewayChange(wxCommandEvent& event)
{
  if (p_orientation != NULL && event.GetEventObject() == p_orientation) {
    ewxMessageDialog dlg(this,
                         "This change will take effect when you restart ECCE.",
                         "Restart Needed", wxOK|wxICON_INFORMATION,
                         wxDefaultPosition);
    dlg.ShowModal();
  } else if (p_alwaysOnTop != NULL &&
             event.GetEventObject() == p_alwaysOnTop) {
    ewxMessageDialog dlg(this,
                         "This change will take effect when you restart ECCE.",
                         "Restart Needed", wxOK|wxICON_INFORMATION,
                         wxDefaultPosition);
    dlg.ShowModal();
  }

#ifdef EMSL
  if (EMSLAuth::checkHost() && !p_savePasswords->GetValue()) {
    string prefPath = Ecce::realUserPrefPath();
    string configFile = prefPath + "/EMSLAuth";
    unlink(configFile.c_str());
    string keyFile = prefPath + "/.EMSLAuthKey";
    unlink(keyFile.c_str());
  }
#endif

  saveSettings();
  Target gateway(GATEWAY, "");
  JMSMessage * blankMsg = p_publisher->newMessage(gateway);
  p_publisher->publish("ecce_preferences_gateway", *blankMsg);
  delete blankMsg;
}


void GlobalPrefs::saveSettings()
{
  if (p_restoring) return;

  vector<string> unitNames = UnitFactory::getInstance().getFamilyNames();
  int unitSel = p_unit->GetSelection();
  string family = unitNames[unitSel < 0 ? p_unitDefault : unitSel];

  Preferences eccePref = Preferences(PrefLabels::GLOBALPREFFILE);
  eccePref.setInt(PrefLabels::FONTSIZE, p_fontSize->GetSelection());
  eccePref.setBool(PrefLabels::USESYSTEMFONT, p_systemFont->GetValue());
  eccePref.setInt(PrefLabels::DATEFORMAT, p_dateFormat->GetSelection());
  eccePref.setInt(PrefLabels::TIMEFORMAT, p_timeFormat->GetSelection());
  eccePref.setString(PrefLabels::UNITFAMILY, family);
  eccePref.setString(PrefLabels::ELEMENTCOLOURS,
                     p_elementColours->GetSelection() == 1 ? "ecce" : "jmol");
  eccePref.setString(PrefLabels::STATEICONSTYLE,
                     p_stateIconStyle->GetSelection() == 0 ? "flat" : "shaded");
  eccePref.setBool(PrefLabels::ERRORBEEP, p_beepError->GetValue());
  eccePref.setBool(PrefLabels::WARNINGBEEP, p_beepWarn->GetValue());
  eccePref.setBool(PrefLabels::FOCUSFOLLOWMOUSE, p_focus->GetValue());
  eccePref.setBool(PrefLabels::QUICKTRANSPARENCY, p_quickTransp->GetValue());
  eccePref.setBool(PrefLabels::ECCEQMMODIAGRAM, p_ecceQmMoDiagram->GetValue());
  eccePref.setBool(PrefLabels::DISCARDBINARIES, p_discardBinaries->GetValue());
  eccePref.setBool(PrefLabels::UPDATECHECK, p_updateCheck->GetValue());
  eccePref.setBool(PrefLabels::UPDATEPREVIEWS, p_updatePreviews->GetValue());
  eccePref.setString(PrefLabels::EDITOR, programValue(p_editor));
  eccePref.setString(PrefLabels::TERMINAL, programValue(p_terminal));
  eccePref.setString(PrefLabels::BROWSER, programValue(p_browser));
  {
    const int g = p_glPath->GetSelection();
    eccePref.setString("Advanced.GLPath",
                       g == 1 ? "software" : g == 2 ? "hardware" : "auto");
  }
  const vector<EnvSwitches::Entry>& sw = EnvSwitches::all();
  for (size_t i = 0; i < sw.size() && i < p_advanced.size(); i++) {
    eccePref.setBool(sw[i].key, p_advanced[i].box->GetValue());
    if (p_advanced[i].file)
      eccePref.setString(string(sw[i].key) + ".File",
                         p_advanced[i].file->GetValue().ToStdString());
  }
  eccePref.saveFile();
  EnvSwitches::apply();   // programs this one starts see the change

  Preferences gwPref = Preferences(PrefLabels::GATEWAYPREFFILE);
  saveWindowSettings("GatewayPrefs", gwPref, false);
  gwPref.setBool(PrefLabels::CONFIRMEXIT, p_confirmExit->GetValue());
  gwPref.setBool(PrefLabels::CLOSESHELLS, p_closeShells->GetValue());
  gwPref.setBool(PrefLabels::SAVEPASSWORDS, p_savePasswords->GetValue());
  if (p_showBusy != NULL) {
    gwPref.setBool(PrefLabels::SHOWBUSY, p_showBusy->GetValue());
    gwPref.setBool(PrefLabels::ALWAYSONTOP, p_alwaysOnTop->GetValue());
    gwPref.setBool(PrefLabels::LEFTCLICKNEWAPP, p_leftClickNewApp->GetValue());
    gwPref.setInt(PrefLabels::ORIENTATION, p_orientation->GetSelection());
  }
  gwPref.saveFile();

  updateResetButton();
}


void GlobalPrefs::restoreSettings()
{
  int intBuf;
  string strBuf;
  bool boolBuf;

  Preferences eccePref = Preferences(PrefLabels::GLOBALPREFFILE);
  if (!eccePref.getInt(PrefLabels::FONTSIZE, intBuf))
    intBuf = p_fontSizeDefault;
  p_fontSize->SetSelection(intBuf);

  if (!eccePref.getBool(PrefLabels::USESYSTEMFONT, boolBuf))
    boolBuf = p_systemFontDefault;
  p_systemFont->SetValue(boolBuf);

  if (!eccePref.getInt(PrefLabels::DATEFORMAT, intBuf))
    intBuf = p_dateFormatDefault;
  p_dateFormat->SetSelection(intBuf);

  if (!eccePref.getInt(PrefLabels::TIMEFORMAT, intBuf))
    intBuf = p_timeFormatDefault;
  p_timeFormat->SetSelection(intBuf);

  if (eccePref.getString(PrefLabels::UNITFAMILY, strBuf)) {
    try {
      UnitFamily& family = UnitFactory::getInstance().getUnitFamily(strBuf);
      p_unit->SetStringSelection(family.getFullName());
    } catch (...) {
      p_unit->SetSelection(p_unitDefault);
    }
  }
  else
    p_unit->SetSelection(p_unitDefault);

  p_elementColours->SetSelection(
      eccePref.getString(PrefLabels::ELEMENTCOLOURS, strBuf) && strBuf == "ecce"
          ? 1 : p_elementColoursDefault);

  p_stateIconStyle->SetSelection(
      eccePref.getString(PrefLabels::STATEICONSTYLE, strBuf) && strBuf == "flat"
          ? 0 : p_stateIconStyleDefault);

  if (!eccePref.getBool(PrefLabels::ERRORBEEP, boolBuf))
    boolBuf = p_beepErrorDefault;
  p_beepError->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::WARNINGBEEP, boolBuf))
    boolBuf = p_beepWarnDefault;
  p_beepWarn->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::FOCUSFOLLOWMOUSE, boolBuf))
    boolBuf = p_focusDefault;
  p_focus->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::QUICKTRANSPARENCY, boolBuf))
    boolBuf = p_quickTranspDefault;
  p_quickTransp->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::ECCEQMMODIAGRAM, boolBuf))
    boolBuf = p_ecceQmMoDiagramDefault;
  p_ecceQmMoDiagram->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::DISCARDBINARIES, boolBuf))
    boolBuf = p_discardBinariesDefault;
  p_discardBinaries->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::UPDATECHECK, boolBuf))
    boolBuf = p_updateCheckDefault;
  p_updateCheck->SetValue(boolBuf);

  if (!eccePref.getBool(PrefLabels::UPDATEPREVIEWS, boolBuf))
    boolBuf = p_updatePreviewsDefault;
  p_updatePreviews->SetValue(boolBuf);
  updateUpdateControls();

  strBuf = "";
  eccePref.getString(PrefLabels::EDITOR, strBuf);
  setProgramRow(p_editor, strBuf);
  strBuf = "";
  eccePref.getString(PrefLabels::TERMINAL, strBuf);
  setProgramRow(p_terminal, strBuf);
  strBuf = "";
  eccePref.getString(PrefLabels::BROWSER, strBuf);
  setProgramRow(p_browser, strBuf);

  strBuf = "";
  eccePref.getString("Advanced.GLPath", strBuf);
  p_glPath->SetSelection(strBuf == "software" ? 1 : strBuf == "hardware" ? 2 : 0);

  const vector<EnvSwitches::Entry>& sw = EnvSwitches::all();
  for (size_t i = 0; i < sw.size() && i < p_advanced.size(); i++) {
    boolBuf = false;
    eccePref.getBool(sw[i].key, boolBuf);
    p_advanced[i].box->SetValue(boolBuf);
    if (p_advanced[i].file) {
      strBuf = "";
      eccePref.getString(string(sw[i].key) + ".File", strBuf);
      if (strBuf.empty()) strBuf = EnvSwitches::fileFor(sw[i], "");
      p_advanced[i].file->ChangeValue(wxString::FromUTF8(strBuf));
    }
  }

  Preferences gwPref = Preferences(PrefLabels::GATEWAYPREFFILE);
  restoreWindowSettings("GatewayPrefs", gwPref, false);

  if (!gwPref.getBool(PrefLabels::CONFIRMEXIT, boolBuf))
    boolBuf = p_confirmExitDefault;
  p_confirmExit->SetValue(boolBuf);

  if (!gwPref.getBool(PrefLabels::CLOSESHELLS, boolBuf))
    boolBuf = p_closeShellsDefault;
  p_closeShells->SetValue(boolBuf);

  if (!gwPref.getBool(PrefLabels::SAVEPASSWORDS, boolBuf))
    boolBuf = p_savePasswordsDefault;
  p_savePasswords->SetValue(boolBuf);

  if (p_showBusy != NULL) {
    if (!gwPref.getBool(PrefLabels::SHOWBUSY, boolBuf))
      boolBuf = p_showBusyDefault;
    p_showBusy->SetValue(boolBuf);

    if (!gwPref.getBool(PrefLabels::ALWAYSONTOP, boolBuf))
      boolBuf = p_alwaysOnTopDefault;
    p_alwaysOnTop->SetValue(boolBuf);

    if (!gwPref.getBool(PrefLabels::LEFTCLICKNEWAPP, boolBuf))
      boolBuf = p_leftClickNewAppDefault;
    p_leftClickNewApp->SetValue(boolBuf);

    if (!gwPref.getInt(PrefLabels::ORIENTATION, intBuf))
      intBuf = p_orientationDefault;
    p_orientation->SetSelection(intBuf);
  }
}


void GlobalPrefs::restorePasswordPref()
{
  bool boolBuf;
  Preferences gwPref = Preferences(PrefLabels::GATEWAYPREFFILE);
  if (!gwPref.getBool(PrefLabels::SAVEPASSWORDS, boolBuf))
    boolBuf = p_savePasswordsDefault;
  p_savePasswords->SetValue(boolBuf);
}


void GlobalPrefs::updateResetButton()
{
  p_resetAll->Enable(!isDefaultGlobalPref() || !isDefaultGatewayPref() ||
                     !isDefaultPrograms() ||
                     WindowLayout::preset() != WindowLayout::defaultPreset());
}


bool GlobalPrefs::isDefaultGlobalPref()
{
  return p_fontSize->GetSelection() == p_fontSizeDefault &&
         p_systemFont->GetValue() == p_systemFontDefault &&
         p_dateFormat->GetSelection() == p_dateFormatDefault &&
         p_timeFormat->GetSelection() == p_timeFormatDefault &&
         p_unit->GetSelection() == p_unitDefault &&
         p_elementColours->GetSelection() == p_elementColoursDefault &&
         p_stateIconStyle->GetSelection() == p_stateIconStyleDefault &&
         p_beepError->GetValue() == p_beepErrorDefault &&
         p_beepWarn->GetValue() == p_beepWarnDefault &&
         p_focus->GetValue() == p_focusDefault &&
         p_quickTransp->GetValue() == p_quickTranspDefault &&
         p_ecceQmMoDiagram->GetValue() == p_ecceQmMoDiagramDefault &&
         p_updateCheck->GetValue() == p_updateCheckDefault &&
         p_updatePreviews->GetValue() == p_updatePreviewsDefault &&
         isDefaultAdvanced();
}


bool GlobalPrefs::isDefaultAdvanced()
{
  if (p_glPath->GetSelection() != 0) return false;
  for (size_t i = 0; i < p_advanced.size(); i++)
    if (p_advanced[i].box->GetValue()) return false;
  return true;
}


bool GlobalPrefs::isDefaultGatewayPref()
{
  if (p_confirmExit->GetValue() != p_confirmExitDefault ||
      p_closeShells->GetValue() != p_closeShellsDefault ||
      p_savePasswords->GetValue() != p_savePasswordsDefault)
    return false;
  if (p_showBusy != NULL &&
      (p_showBusy->GetValue() != p_showBusyDefault ||
       p_alwaysOnTop->GetValue() != p_alwaysOnTopDefault ||
       p_leftClickNewApp->GetValue() != p_leftClickNewAppDefault ||
       p_orientation->GetSelection() != p_orientationDefault))
    return false;
  return true;
}


bool GlobalPrefs::isDefaultPrograms()
{
  return programValue(p_editor).empty() && programValue(p_terminal).empty() &&
         programValue(p_browser).empty();
}


//  Test hook, the Organizer's "prefs data ..." command: drives the Data page
//  and the Add Server dialog as clicks do, and reports what they stored.
void GlobalPrefs::showDataPage()
{
  for (size_t i = 0; i < p_book->GetPageCount(); i++)
    if (p_book->GetPageText(i) == _("Data")) p_book->SetSelection(i);
  updateDataPage();
}

string GlobalPrefs::dataTest(const string& line)
{
  std::istringstream in(line);
  string op;
  in >> op;
  for (size_t i = 0; i < p_book->GetPageCount(); i++)
    if (p_book->GetPageText(i) == _("Data")) p_book->SetSelection(i);
  updateDataPage();
  for (int i = 0; i < 5; i++) wxYield();
  auto words = [&in]() {
    vector<string> w;
    string t;
    while (in >> t) {
      w.push_back(t);
    }
    return w;
  };
  // Only display names encode spaces as underscores; paths and URLs are literal.
  auto name = [](string s) {
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
  };
  if (op == "show") {
    string out = "rows=" + std::to_string(p_serverRows.size());
    for (size_t i = 0; i < p_serverRows.size(); i++)
      out += ";" + p_serverRows[i].name + "|" + p_serverRows[i].type +
             "|" + p_serverRows[i].address + "|" +
             (p_serverRows[i].remoteSubmit ? "on" : "off");
    out += string(";folder=") + p_localFolder->GetValue().ToStdString();
    return out;
  }
  if (op == "password-button")
    return p_changeServerPassword->IsEnabled() ? "enabled" : "disabled";
  if (op == "select") {
    vector<string> w = words();
    if (w.empty()) return "bad arguments";
    const string wanted = name(w[0]);
    p_serverList->UnselectAll();
    for (size_t i = 0; i < p_serverRows.size(); ++i) {
      if (p_serverRows[i].name == wanted)
        p_serverList->SelectRow(i);
    }
    updateServerButtons();
    return p_changeServerPassword->IsEnabled() ? "enabled" : "disabled";
  }
  if (op == "snap") {
    vector<string> w = words();
    return !w.empty() && ecceClientShot(this, wxString::FromUTF8(w[0].c_str())) ? "saved" : "not saved";
  }
  if (op == "cert") {
    vector<string> w = words();
    if (w.empty()) return "bad arguments";
    for (size_t i = 0; i < p_serverRows.size(); ++i) {
      if (p_serverRows[i].kind != ServerRow::LISTED) continue;
      EcceURL url(p_serverRows[i].address);
      if (url.getProtocol() != "https") continue;
      p_serverList->SelectRow(i);
      updateServerButtons();
      string error;
      if (!loadServerCertificate(p_serverRows[i].address, w[0], error))
        return "error=" + error;
      if (w.size() > 1)
        ecceClientShot(this, wxString::FromUTF8(w[1].c_str()));
      const ipc::CTLSClientSocket::port_type port = url.getPort() > 0
          ? (ipc::CTLSClientSocket::port_type)url.getPort()
          : (ipc::CTLSClientSocket::port_type)443;
      return "loaded:" + ipc::CTLSClientSocket::pinnedCertPath(url.getHost(), port);
    }
    return "no HTTPS data server";
  }
  if (op == "discard") {
    // discard [on|off]: tick or clear as a click does, then the box and the file
    vector<string> w = words();
    if (!w.empty()) {
      p_discardBinaries->SetValue(w[0] == "on");
      wxCommandEvent ev(wxEVT_CHECKBOX, p_discardBinaries->GetId());
      ev.SetEventObject(p_discardBinaries);
      OnGlobalChange(ev);
    }
    bool stored = false, set = Preferences(PrefLabels::GLOBALPREFFILE)
                                  .getBool(PrefLabels::DISCARDBINARIES, stored);
    return string("box=") + (p_discardBinaries->GetValue() ? "on" : "off") +
           ";file=" + (set ? (stored ? "on" : "off") : "unset");
  }
  if (op == "file") {
    string out;
    vector<ServerEntry> l = ServerList::load();
    for (size_t i = 0; i < l.size(); i++)
      out += l[i].type + "|" + l[i].name + "|" + l[i].address +
             (l[i].username.empty() ? string() : "|" + l[i].username) + ";";
    return out.empty() ? "empty" : out;
  }
  if (op == "remove") {
    vector<string> w = words();
    for (size_t i = 0; i < p_serverRows.size(); i++)
      if (!w.empty() && p_serverRows[i].name == name(w[0])) {
        p_serverList->SelectRow(i);
        wxCommandEvent ev(wxEVT_BUTTON, p_removeServer->GetId());
        OnRemoveServer(ev);
        return "ok";
      }
    return "no such row";
  }
  if (op == "add" || op == "form") {
    // add TYPE NAME FIELD... SNAPPATH   |   form TYPE SNAPPATH (then Cancel)
    vector<string> w = words();
    if (w.size() < 2) return "bad arguments";
    AddServerDialog dlg(this);
    string snap = w.back();
    bool ssh = w[0] == "ssh";
    wxTimer timer;
    string result = "dialog did not close";
    timer.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
      if (op == "add") dlg.fillForTest(ssh, name(w[1]), w.size() > 3 ? w[2] : "",
                                       w.size() > 4 ? w[3] : "", w.size() > 5 ? w[4] : "",
                                       !ssh && w.size() > 4 ? w[3] : "");
      else dlg.fillForTest(ssh, "", "", "", "");
      for (int i = 0; i < 5; i++) wxYield();
      result = ecceClientShot(&dlg, wxString::FromUTF8(snap.c_str())) ? "saved" : "not saved";
      if (op == "add") dlg.acceptForTest();
      // Refused (a duplicate name): the dialog stays; picture the message.
      if (dlg.IsModal()) {
        for (int i = 0; i < 5; i++) wxYield();
        ecceClientShot(&dlg, wxString::FromUTF8(snap.c_str()));
        dlg.EndModal(wxID_CANCEL);
      }
    });
    timer.StartOnce(700);
    dlg.ShowModal();
    updateDataPage();
    return result;
  }
  return "unknown data command";
}
