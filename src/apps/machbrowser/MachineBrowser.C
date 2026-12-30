/**
 *  @file
 *  @author Ken Swanson
 *
 *  Utility for viewing the status of machines that are registered to run
 *  calculations.  Specific information includes general machine status,
 *  queue or processes, and disk usage.
 *
 */


#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <stdlib.h>
#include <unistd.h>
#include <vector>
    using std::vector;


#include "util/BackgroundWork.H"
#include "util/STLUtil.H"
#include "util/Ecce.H"
#include "util/Preferences.H"
#include "util/KeyValueReader.H"
#include "util/SFile.H"
#include "util/EcceSortedVector.H"
#include "util/EcceMap.H"
#include "util/StringTokenizer.H"
#include "util/JMSMessage.H"
#include "util/BrowserHelp.H"
#include "util/LoginRecord.H"
#include "wxgui/WxHelpViewer.H"

#include <regex>

#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"

#include "dsm/MachinePreferences.H"
#include "dsm/CodeFactory.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceTool.H"

#include "comm/RCommand.H"

#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxPanel.H"
#include "wxgui/ewxTextCtrl.H"

#include <wx/timer.h>
#include "MachineBrowser.H"


BEGIN_EVENT_TABLE(MachineBrowser, MachineBrowserGUI)
    EVT_BUTTON(ID_BUTTON_MACHINEBROWSER_MACHSETTINGS,
               MachineBrowser::machSettingsButtonClickCB)
    EVT_COMMAND(ID_MACHINES_TABLEVIEW, ewxEVT_TABLE_SELECTION_CHANGED,
                    MachineBrowser::machinesTableViewSelectionChangedCB)
END_EVENT_TABLE()


MachineBrowser::MachineBrowser(      wxWindow* parent,
                                     wxWindowID id,
                               const wxString& caption,
                               const wxPoint& pos,
                               const wxSize& size,
                                     long style)
        : MachineBrowserGUI(parent, id, caption, pos, size, style),
          JMSPublisher(MACHBROWSER)
{
    p_inCtrlUpdate = false;
    p_listGeneration = -1;
    p_loginTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&)
         {
             if (!IsShownOnScreen()) return;
             if (p_listGeneration != MachinePreferences::generation() &&
                 !(p_configDialog && p_configDialog->IsShown()))
                 this->refreshList();
             this->refreshLogins();
         }, p_loginTimer.GetId());
    p_loginTimer.Start(5000);
    p_queryTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { this->queryAnswered(); },
         p_queryTimer.GetId());
    TableColumn *clmn = NULL;

    p_machModel = new DefaultTableModel(8);

    p_machModel->setColumnLabel(0, "");
    clmn = p_machModel->getColumn(0);
    clmn->setMinMaxWidth(30, 30);
    clmn->setTextAlignment(wxLIST_FORMAT_CENTRE);
    clmn->setUserResizeAllowed(false);

    p_machModel->setColumnLabel(1, "Machine");
    clmn = p_machModel->getColumn(1);
    clmn->setMinMaxWidth(80, 150);

    p_machModel->setColumnLabel(2, "Defined");
    clmn = p_machModel->getColumn(2);
    clmn->setMinMaxWidth(60, 80);

    p_machModel->setColumnLabel(3, "Procs");
    clmn = p_machModel->getColumn(3);
    clmn->setMinMaxWidth(50, 70);

    p_machModel->setColumnLabel(4, "Queue");
    clmn = p_machModel->getColumn(4);
    clmn->setMinMaxWidth(70, 70);

    p_machModel->setColumnLabel(5, "Shells");
    clmn = p_machModel->getColumn(5);
    clmn->setMinMaxWidth(80, 200);

    p_machModel->setColumnLabel(6, "Available Codes");
    clmn = p_machModel->getColumn(6);
    clmn->setMinMaxWidth(120, 250);

    p_machModel->setColumnLabel(7, "Description");
    clmn = p_machModel->getColumn(7);
    clmn->setMinMaxWidth(250, 400);
    clmn->setSizeAdjustWeight(1);

    this->updateListModel();
    p_machModel->setSortColumn(0);
    p_machModel->setSortDescending(true);

    p_slctElmt = NULL;

    p_statusQueries.reserve(4);
    p_statusQueries.push_back("");
    p_statusQueries.push_back("");
    p_statusQueries.push_back("");
    p_statusQueries.push_back("");

    p_modeDscpns.reserve(3);
    p_modeDscpns.push_back("Machine Status");
    p_modeDscpns.push_back("Disk Usage");
    p_modeDscpns.push_back("Processes");
    p_modeDscpns.push_back("Allocation");

    this->createControls();

    Preferences *prefs = new Preferences("MachineBrowser");
    this->loadSettings(prefs);
    delete prefs;

    p_statFrame = new WxMachineStatus(this);
    p_statFrame->SetSize(700, 350);
    p_configDialog = new WxConfigureAccess(this);

    p_inCtrlUpdate = true;
    
    p_machView->update();
    p_slctElmt = (MachineTableElement *)(p_machView->getSelectedElement());
    this->refreshControls();

    // Get Registry
    ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();

    // Set desktop icon
    ewxWindowUtils::setToolIcon(this, "MachineBrowser");

    p_inCtrlUpdate= false;
}


MachineBrowser::~MachineBrowser()
{
    Preferences *prefs = new Preferences("MachineBrowser");
    this->saveSettings(prefs);
    prefs->saveFile();

    delete prefs;

    p_machView->Destroy();
    delete p_machModel;
}


void MachineBrowser::createControls()
{
    int w, h;

    p_viewDetachButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_VIEWDETACH));
    p_machineQueryButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_QUERYMACHINE));
    p_diskQueryButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_QUERYDISK));
    p_processQueryButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_QUERYPROCESS));
    p_allocQueryButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_QUERYALLOC));

    p_machineConfigButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_CONFIGURE));
    p_machSettingsButton
        = (ewxButton *)(FindWindowById(ID_BUTTON_MACHINEBROWSER_MACHSETTINGS));

    ewxPanel *panMachines
        = (ewxPanel *)(FindWindowById(ID_PANEL_MACHINEBROWSER_MACHINES));
    p_machView = new WxTableView(panMachines, ID_MACHINES_TABLEVIEW);
    panMachines->GetSizer()->Add(p_machView, 1, wxGROW|wxALL, 5);

    p_machRgstnLabel
        = (ewxStaticText*)(FindWindowById(ID_STATICTEXT_MACHINEBROWSER_MACHINENAME));
    p_machRgstnLabel->SetLabelText("");

    p_modeDscpnLabel
        = (ewxStaticText *)(FindWindowById(ID_STATIC_MACHINEBROWSER_MODE));
    p_modeDscpnLabel->SetLabel("");

    p_statusTextCtrl
        = (ewxTextCtrl*)(FindWindowById(ID_TEXTCTRL_MACHINEBROWSER_STATUS));
    p_statusTextCtrl->SetEditable(false);

    w = p_statusTextCtrl->GetCharWidth() * 80;
    h = p_statusTextCtrl->GetCharHeight() * 24;
    p_statusTextCtrl->SetClientSize(w, h);

    p_machView->addRowColor(getInputColor());
    p_machView->addRowColor(getHightLightRowColor());
    p_machView->setBackground(getInputColor());
    p_machView->setModel(p_machModel);

    this->Fit();
    this->SetAutoLayout(true);

    //  tests/apps/clip_test.py: show the labels a selected, not set up
    //  machine gives them, before the window is audited.
    if (getenv("ECCE_CLIP_AUDIT") != 0) {
        wxTimer *timer = new wxTimer();   // lives until the process exits
        timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
            p_machRgstnLabel->SetLabel("mine.example.net");
            p_modeDscpnLabel->SetLabel("(Not Setup for Access)");
            Layout();
        });
        timer->StartOnce(2000);
    }
}


void MachineBrowser::saveSettings(Preferences *prefs)
{
    const string topic = "BrowserFrame";

    wxRect r = this->GetRect();

    prefs->setInt(topic + ".Left", r.GetLeft());
    prefs->setInt(topic + ".Top", r.GetTop());
    prefs->setInt(topic + ".Width", r.GetWidth());
    prefs->setInt(topic + ".Height", r.GetHeight());

    p_machModel->saveSettings(prefs, "MachinesViewModel");
}


void MachineBrowser::loadSettings(Preferences *prefs)
{
    int x = WXMACHINEBROWSER_DFLT_LEFT;
    int y = WXMACHINEBROWSER_DFLT_TOP;
    int w = WXMACHINEBROWSER_DFLT_WIDTH;
    int h = WXMACHINEBROWSER_DFLT_HEIGHT;

    const string topic = "BrowserFrame";
    string member;

    p_machModel->loadSettings(prefs, "MachinesViewModel");

    member = topic + ".Left";

    if (prefs->isDefined(member))
        prefs->getInt(member, x);

    member = topic + ".Top";

    if (prefs->isDefined(member))
        prefs->getInt(member, y);

    member = topic + ".Width";

    if (prefs->isDefined(member))
        prefs->getInt(member, w);

    member = topic + ".Height";

    if (prefs->isDefined(member))
        prefs->getInt(member, h);

    this->SetSize(x, y, w, h);
}


void MachineBrowser::refreshList()
{
    p_listGeneration = MachinePreferences::generation();
    this->updateListModel();
    p_machView->update();
    p_slctElmt = (MachineTableElement *)(p_machView->getSelectedElement());

    if (getenv("ECCE_TEST_ORGANIZER") != NULL)      // ecce_launch_test.py
    {
        string names;
        for (int i = 0; i < MachinePreferences::countItems(); i++)
            if (findTableElement(MachinePreferences::getItemAt(i)->getItemKey()))
                names += " " + MachinePreferences::getItemAt(i)->getItemKey();
        fprintf(stderr, "[MACHBROWSER] list:%s\n", names.c_str());
    }
}


void MachineBrowser::configureButtonClickCB( wxCommandEvent& event )
{
    bool cncld = false;
    MachinePreferences *prefs = p_slctElmt->getPreferences();

    p_configDialog->showConfigure(prefs, &cncld);

    if (!cncld)
    {
        p_slctElmt->setQueryAllowed(checkConnectAllowed(prefs));
        this->refreshLogins();
        p_machView->update();
        string login;
        loginState(prefs, login);
        p_statusTextCtrl->SetValue(wxString::FromUTF8(login.c_str()));

        if (p_slctElmt->isQueryAllowed())
            p_modeDscpnLabel->SetLabel("");
        else
            p_modeDscpnLabel->SetLabel("(Not Setup for Access)");

        this->updateQueryButtons();

        MachinePreferences::saveChanges();

       //  Publish a prefs_updated message
        JMSMessage* mesg = newMessage();
        mesg->addProperty("machName", prefs->getItemKey());
        publish("ecce_machconf_changed", *mesg);

    }
}


void MachineBrowser::machSettingsButtonClickCB(wxCommandEvent& event)
{
    this->showRegister(p_slctElmt);
}


void MachineBrowser::runTestHook(const string& png)
{
    this->refreshList();
    if (p_machModel->size() > 0)
    {
        p_slctElmt = (MachineTableElement *)(p_machModel->elementAt(0));
        //  ECCE_MACHBROWSER_MACHINE picks another machine by name.
        if (const char* want = getenv("ECCE_MACHBROWSER_MACHINE"))
            if (MachineTableElement* e = findTableElement(want))
                p_slctElmt = e;
        this->refreshControls();
    }
    if (p_slctElmt != NULL)
    {
        wxString text = p_statusTextCtrl->GetValue();
        text.Replace("\n", " ");
        fprintf(stderr, "[MACHBROWSER] login: mark=%d text=%s\n",
                p_slctElmt->getImageIndex(), (const char *)text.utf8_str());
        fprintf(stderr, "[MACHBROWSER] access: label=%s configure=%d "
                "query=%d\n",
                (const char *)p_modeDscpnLabel->GetLabel().utf8_str(),
                p_machineConfigButton->IsEnabled() ? 1 : 0,
                p_machineQueryButton->IsEnabled() ? 1 : 0);
    }
    fprintf(stderr, "[MACHBROWSER] allocation: enabled=%d command=%s\n",
            p_allocQueryButton->IsEnabled() ? 1 : 0,
            p_statusQueries[3].c_str());
    wxCommandEvent ev(wxEVT_BUTTON, ID_BUTTON_MACHINEBROWSER_MACHSETTINGS);
    ev.SetEventObject(p_machSettingsButton);
    if (p_machSettingsButton->IsEnabled())
        this->machSettingsButtonClickCB(ev);
    else
        fprintf(stderr, "[MACHBROWSER] FAIL machine settings button disabled\n");

    this->Raise();
    for (int i = 0; i < 3; i++)
    {
        this->Update();
        wxTheApp->Yield(true);
        wxMilliSleep(50);
    }
    wxSize sz = this->GetClientSize();
    wxClientDC screen(this);
    wxBitmap bmp(sz.x, sz.y);
    wxMemoryDC mem(bmp);
    mem.Blit(0, 0, sz.x, sz.y, &screen, 0, 0);
    mem.SelectObject(wxNullBitmap);
    bmp.ConvertToImage().SaveFile(png, wxBITMAP_TYPE_PNG);
    fprintf(stderr, "[MACHBROWSER] wrote %s\n", png.c_str());
    fflush(stderr);
    _exit(0);
}


//  The window is looked up in each turn: closing it during the wait is a case
//  to test too.
string MachineBrowser::testStatus(const string& machine)
{
    auto browser = []() -> MachineBrowser* {
        for (wxWindow *w : wxTopLevelWindows)
            if (MachineBrowser *b = dynamic_cast<MachineBrowser*>(w))
                if (!b->IsBeingDeleted())
                    return b;
        return NULL;
    };
    auto pump = []() { wxTheApp->Yield(true); wxMilliSleep(50); };
    for (int i = 0; i < 200 && !browser(); i++) pump();
    MachineBrowser *b = browser();
    if (!b) return "no Machine Browser";
    MachineTableElement *e = b->findTableElement(machine);
    if (!e) return "no machine " + machine;
    b->p_slctElmt = e;
    b->refreshControls();
    if (!b->p_machineQueryButton->IsEnabled()) return "not set up for access";
    wxCommandEvent ev(wxEVT_BUTTON, b->p_machineQueryButton->GetId());
    ev.SetEventObject(b->p_machineQueryButton);
    b->p_machineQueryButton->GetEventHandler()->ProcessEvent(ev);
    for (int i = 0; i < 2400 && (b = browser()) &&
                    !b->p_machineQueryButton->IsEnabled(); i++) pump();
    if (!b) return "closed";
    return string(b->p_statusTextCtrl->GetValue().utf8_str());
}


void MachineBrowser::machineQueryButtonClickCB(wxCommandEvent& event)
{
    this->startQuery(0);
}


string MachineBrowser::getSelectionName()
{
    string machName = "";

    if (p_slctElmt != NULL)
        machName = p_slctElmt->getPreferences()->getRegisteredMachine()->fullname();

    return machName;
}


//  Commands for this computer run directly (RCommand's DirectTransport), so
//  it needs neither a remote shell nor a login.
bool MachineBrowser::isThisComputer(MachinePreferences *prefs)
{
    const string host = prefs->getRegisteredMachine()->fullname();
    const string user = prefs->isOptionSupported("UN") ? prefs->getUsername() : "";
    return !RCommand::isRemote(host, "", user);
}


bool MachineBrowser::checkConnectAllowed(MachinePreferences *prefs)
{
    if (isThisComputer(prefs))
        return true;

    string shellName = prefs->getRemoteShell();
    bool result = (shellName.size() > 0);

    if (result && prefs->isOptionSupported("UN"))
    {
        result = (result && (prefs->getUsername()).size() > 0);
    }

    return result;
}

/**
 *  What is known about logging in to the machine, as one sentence for the
 *  panel; result: whether a login worked, or none is needed.
 */
bool MachineBrowser::loginState(MachinePreferences *prefs, string& text)
{
    if (isThisComputer(prefs))
    {
        text = "This computer: no login needed";
        return true;
    }
    if (!checkConnectAllowed(prefs))
    {
        text = "Not set up for remote access";
        return false;
    }
    const string host = prefs->getRegisteredMachine()->fullname();
    const string user = prefs->isOptionSupported("UN") ? prefs->getUsername() : "";
    LoginRecord login = LoginRecord::read(host, user);
    text = login.text();
    return login.state == LoginRecord::WORKED;
}


//  Reads the logins again: a launch or another window may have made one.
void MachineBrowser::refreshLogins(bool redraw)
{
    bool changed = false;
    string text;
    for (int i = 0; i < p_machModel->size(); i++)
    {
        MachineTableElement *elmt =
                        (MachineTableElement *)(p_machModel->elementAt(i));
        const bool worked = loginState(elmt->getPreferences(), text);
        if (elmt->isLoginWorked() != worked)
        {
            elmt->setLoginWorked(worked);
            changed = true;
        }
    }
    if (changed && redraw)
        p_machView->update();
}


/**
 *  Enables/Disables query buttons depending on whether or not the
 *  preferences object is non-null and a connection attempt may be
 *  made to the reference machine.
 *
 */
void MachineBrowser::updateQueryButtons()
{
    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    bool queryAllwd = (p_slctElmt != NULL)
                            && p_slctElmt->isQueryAllowed() && !p_query;

    p_machineQueryButton->SetLabel(p_modeDscpns[0]);
    p_machineQueryButton->Enable(queryAllwd);

    p_diskQueryButton->SetLabel(p_modeDscpns[1]);
    p_diskQueryButton->Enable(queryAllwd);

    p_processQueryButton->SetLabel(p_modeDscpns[2]);
    p_processQueryButton->Enable(queryAllwd);

    //  Greyed out, with the way to enable it, when nothing is set.
    bool haveAlloc = !p_statusQueries[3].empty();
    p_allocQueryButton->SetLabel(p_modeDscpns[3]);
    p_allocQueryButton->Enable(queryAllwd && haveAlloc);
    p_allocQueryButton->SetToolTip(haveAlloc || p_slctElmt == NULL ?
        "Show the project allocation and its use on this machine" :
        "No allocation command for this machine. Set one in Machine "
        "settings, on the Connection tab, under Allocation command "
        "(for example projinfo).");

    p_inCtrlUpdate = prevState;
}


/**
 *  Asks the selected machine; the answer goes into the text area when it
 *  comes, and the window answers meanwhile.
 */
void MachineBrowser::startQuery(int mode)
{
    if (p_slctElmt == NULL || p_query) return;

    MachinePreferences *prefs = p_slctElmt->getPreferences();
    RefMachine *rgstn = prefs->getRegisteredMachine();

    RCommandLogin login;
    login.machine = rgstn->fullname();
    login.remShell = prefs->getRemoteShell();
    login.locShell = rgstn->shell();
    login.user = prefs->getUsername();
    login.password = p_configDialog->getPassword();
    login.frontend = rgstn->frontendMachine();
    login.frontendBypass = rgstn->frontendBypass();
    login.shellPath = rgstn->shellPath();
    login.libPath = rgstn->libPath();
    login.sourceFile = rgstn->sourceFile();

    //  The stored passwords belong to this thread (see ReconnectSelected).
    RCommand::applyDeferredPassCache();
    auto known = std::make_shared<RCommand::PassCacheDeferral>();
    const string who = login.user.empty() ? string(Ecce::realUser()) : login.user;
    RCommand::prefetchPassCache(*known, "ssh", login.machine, who);
    if (!login.frontend.empty())
        RCommand::prefetchPassCache(*known, "ssh", login.frontend, who);

    auto query = std::make_shared<Query>();
    query->machine = prefs->getItemKey();
    p_query = query;
    p_modeDscpnLabel->SetLabel(p_modeDscpns[mode]);
    p_statusTextCtrl->SetValue(wxString::FromUTF8(
        ("Asking " + login.machine + "...").c_str()));
    p_viewDetachButton->Enable(false);
    this->updateQueryButtons();

    const string cmnd = p_statusQueries[mode];
    BackgroundWork::start([query, login, known, cmnd]() {
        RCommand::deferPassCache(known.get());
        try
        {
            std::unique_ptr<RCommand> cnctn(login.open());
            string output;
            if (!cnctn->isOpen())
                query->text = cnctn->commError();
            else if (cnctn->execout(cmnd, output, "Can't execute query:  " + cmnd))
                query->text = output;
            else
            {
                query->text = cnctn->commError();
                if (query->text.find("Command output buffer length exceeded") != string::npos)
                    query->text += "\n\n" + output;
            }
        }
        catch (...)
        {
            query->text = "The machine could not be asked.";
        }
        RCommand::deferPassCache(0);
        query->done = true;
    });
    p_queryTimer.Start(100);
}


void MachineBrowser::queryAnswered()
{
    if (!p_query || !p_query->done) return;

    p_queryTimer.Stop();
    std::shared_ptr<Query> query;
    query.swap(p_query);
    RCommand::applyDeferredPassCache();

    //  Another machine may have been chosen while this one was asked.
    if (p_slctElmt != NULL &&
        p_slctElmt->getPreferences()->getItemKey() == query->machine)
    {
        p_statusTextCtrl->SetValue(query->text);
        p_viewDetachButton->Enable(true);
    }
    this->refreshLogins();
    this->updateQueryButtons();
}


void MachineBrowser::diskQueryButtonClickCB(wxCommandEvent& event)
{
    this->startQuery(1);
}


void MachineBrowser::processQueryButtonClickCB(wxCommandEvent& event)
{
    this->startQuery(2);
}


void MachineBrowser::allocQueryButtonClickCB(wxCommandEvent& event)
{
    this->startQuery(3);
}


void MachineBrowser::machinesTableViewSelectionChangedCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_slctElmt = (MachineTableElement *)(p_machView->getSelectedElement());
        p_statusTextCtrl->Clear();

        this->refreshControls();
    }
}


void MachineBrowser::refreshControls()
{
    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    p_modeDscpnLabel->SetLabel("");

    if (p_slctElmt != NULL)
    {
        if (p_slctElmt->isQueryAllowed())
            p_modeDscpnLabel->SetLabel("");
        else
            p_modeDscpnLabel->SetLabel("(Not Setup for Access)");

        MachinePreferences *prefs = p_slctElmt->getPreferences();

        if (prefs != NULL)
        {
            RefMachine *rgstn = prefs->getRegisteredMachine();

            p_machRgstnLabel->SetLabel( rgstn->fullname());

            string login;
            loginState(prefs, login);
            p_statusTextCtrl->SetValue(wxString::FromUTF8(login.c_str()));

            string machName = prefs->getItemKey();
            const QueueManager *queueMngr = QueueManager::lookup(machName);
            bool isWkstn = (queueMngr == NULL);

            string mngrName = isWkstn ? "Shell" : queueMngr->queueMgrName();
            const RefQueueManager *refQMngr = RefQueueManager::lookup(mngrName);

            //  Any of the three may name the queue (Slurm: sinfo -p ##queue##);
            //  without one the option goes too, so the command shows them all.
            string queue = isWkstn ? "" : prefs->getQueueName();
            auto withQueue = [&queue](const string& cmnd) {
              if (!queue.empty())
                return std::regex_replace(cmnd, std::regex("##queue##"), queue);
              return std::regex_replace(cmnd,
                                        std::regex("( +-[A-Za-z-]+)? *##queue##"), "");
            };
            p_statusQueries[0] = withQueue(refQMngr->queryMachineCommand());
            p_statusQueries[1] = withQueue(refQMngr->queryDiskUsageCommand());
            p_statusQueries[2] = withQueue(refQMngr->queryQueueCommand());
            p_statusQueries[3] = withQueue(RefQueueManager::allocationCommand(
                isWkstn ? NULL : refQMngr, rgstn->allocationCommand()));

            p_modeDscpns[0] = "Machine Status";
            p_modeDscpns[1] = "Disk Usage";
            p_modeDscpns[2] = (isWkstn ? "Processes" : "Queue");
            p_modeDscpns[3] = "Allocation";
        }
        else
        {
            p_statusQueries[3] = "";
        }

        p_viewDetachButton->Enable(false);
    }

    updateQueryButtons();
    p_machineConfigButton->Enable(p_slctElmt != NULL &&
                    (p_slctElmt->getPreferences() == NULL ||
                     !isThisComputer(p_slctElmt->getPreferences())));
    p_machSettingsButton->Enable(p_slctElmt != NULL);

    p_inCtrlUpdate = prevState;
}


void MachineBrowser::mainWindowCloseCB(wxCloseEvent& event)
{
    p_loginTimer.Stop();
    p_queryTimer.Stop();
    p_statFrame->Destroy();
    this->Destroy();
}


void MachineBrowser::viewDetachButtonClickCB(wxCommandEvent& event)
{
    string machName, dscpn, status;

    machName = p_machRgstnLabel->GetLabel();
    dscpn = p_modeDscpnLabel->GetLabel();
    status = p_statusTextCtrl->GetValue();

    if (p_statFrame->IsShown())
    {
        p_statFrame->showStatus(dscpn, status);
        p_statFrame->Raise();
    }
    else
    {
        p_statFrame->SetTitle(machName);
        p_statFrame->showStatus(dscpn, status);
        p_statFrame->Show(true);
    }
}



void MachineBrowser::machineRegisterMenuItemClickCB( wxCommandEvent& event )
{
    this->showRegister(p_slctElmt);
}


void MachineBrowser::exitMenuitemClickCB(wxCommandEvent& event)
{
    this->Close(true);
}


void MachineBrowser::helpAppMenuitemClickCB(wxCommandEvent& event)
{
    WxHelpViewer::showKey("MachineBrowser");
}


void MachineBrowser::helpSupportMenuitemClickCB(wxCommandEvent& event)
{
    BrowserHelp help;
    help.showFeedbackPage();
}


void MachineBrowser::updateListModel()
{
    //  2005.0728
    //  One thing this is not doing yet is checking that existing
    //  table elements are removed from the model if a corresponding
    //  machine reference no longer exists.

    MachinePreferences *prefs = NULL;
    MachineTableElement *elmt = NULL;

    p_machModel->removeAllElements();
    int numPrefs = MachinePreferences::countItems();
    int i;

    for (i = 0; i < numPrefs; i++)
    {
        prefs = MachinePreferences::getItemAt(i);

        if (prefs->getRegisteredMachine() != NULL)
        {
            elmt = findTableElement(prefs->getItemKey());

            if (elmt == NULL)
            {
                elmt = new MachineTableElement(prefs);
                elmt->setQueryAllowed(checkConnectAllowed(prefs));
                p_machModel->addElement(elmt);
            }
        }
    }

    this->refreshLogins(false);     // the table may not exist yet

    RefMachine::markUpdateUserPrefs();
    vector<string> *siteMachNames =
                        RefMachine::referenceNames(RefMachine::siteMachines);
    for (i = 0; i < siteMachNames->size(); i++)
    {
        elmt = this->findTableElement(siteMachNames->at(i));

        if (elmt != NULL)
            elmt->setSiteAccessible(true);
    }

    RefMachine::markUpdateUserPrefs();
    vector<string> *userMachNames =
                        RefMachine::referenceNames(RefMachine::userMachines);
    for (i = 0; i < userMachNames->size(); i++)
    {
        elmt = this->findTableElement(userMachNames->at(i));

        if (elmt != NULL)
            elmt->setSiteAccessible(false);
    }

    RefMachine::markUpdateUserPrefs();
}


void MachineBrowser::showRegister(MachineTableElement *elmt)
{
    //  Under the test hook there is no gateway: say what would be asked.
    if (getenv("ECCE_MACHBROWSER_SHOT") != NULL)
    {
        fprintf(stderr, "[MACHBROWSER] request: appname=%s initmachine=%s\n",
                MACHREGISTER.c_str(), elmt != NULL ?
                elmt->getPreferences()->getItemKey().c_str() : "");
        return;
    }
    // Send the start app request to gateway:
    Target trgt(GATEWAY, "");

    JMSMessage* mesg = newMessage();
    mesg->setTarget(trgt);
    mesg->addProperty("action", "start");
    publish("ecce_activity", *mesg);
    delete mesg;

    mesg = new JMSMessage();
    mesg->setTarget(trgt);
    mesg->addProperty("appname", MACHREGISTER);

    if (elmt != NULL)
        mesg->addProperty("initmachine", elmt->getPreferences()->getItemKey());

    mesg->addIntProperty("forcenew", 0);
    publish("ecce_get_app", *mesg);

    delete mesg;
}


MachineTableElement * MachineBrowser::findTableElement(string itemKey)
{
    int i = 0;
    bool found = false;
    MachineTableElement *elmt = NULL;
    int n = p_machModel->size();

    while ((i < n) && !found)
    {
        elmt = (MachineTableElement *)(p_machModel->elementAt(i));
        found = (elmt->getPreferences()->getItemKey().compare(itemKey) == 0);
        i++;
    }

    if (!found)
        elmt = NULL;

    return elmt;
}
