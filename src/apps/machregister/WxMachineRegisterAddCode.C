/**
 * @file
 *
 *  Register Machines, Codes tab: "Add code..." (#857).  Looks for a code's
 *  program on the machine and checks it, on a thread, and puts the result in
 *  the form.  Save writes it, as for everything else in the form.
 */

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "dsm/CodeFactory.H"

#include "wxgui/WxJMSSubscriber.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxTextCtrl.H"

#include "comm/RCommand.H"
#include "SchedulerQuery.H"
#include "WxMachineRegister.H"

using std::string;
using std::vector;

static const int kTimeLimit = 60;     // seconds, for one look or check

static string stripped(const string& in)
{
    size_t a = in.find_first_not_of(" \t\r\n");
    if (a == string::npos)
        return "";
    return in.substr(a, in.find_last_not_of(" \t\r\n") - a + 1);
}

static wxString w(const string& s)
{
    return wxString::FromUTF8(s.c_str());
}


class AddCodeDialog : public wxDialog
{
    public:
        AddCodeDialog(WxMachineRegister* owner, const string& machine,
                      const vector<string>& codes);
        ~AddCodeDialog();

    private:
        //  Everything the thread reads and writes; the window touches it
        //  only before the start and after `p_done`.
        struct Ask
        {
            bool look;                  // else: check `path` only
            string code, path, modules, places;
            bool windows;
            SchedulerQuery::ProgramHelp help;
            SchedulerQuery::Connection conn;
            vector<SchedulerQuery::ProgramCheck> checks;
            vector<string> modulesFound;
            string moduleError, version, error;
            string unfinished, why;     // searches that gave no answer
            Ask() : look(false), windows(false) {}
        };

        void start(bool look);
        static void work(Ask& a);
        void onTimer(wxTimerEvent& event);
        void onFound(wxCommandEvent& event);
        void onAdd(wxCommandEvent& event);
        void onClose(wxCloseEvent& event);
        void showAnswer();
        void codeChanged();
        void say(const string& text) { p_report->ChangeValue(w(text)); }
        void enable(bool on);

        WxMachineRegister *p_owner;
        string p_machine;
        vector<string> p_codes;
        ewxChoice *p_code;
        ewxTextCtrl *p_path, *p_modules;
        wxListBox *p_found;
        wxTextCtrl *p_report;
        ewxButton *p_look, *p_check, *p_add;
        vector<std::pair<bool, string> > p_rows;   // is a module, name
        wxTimer p_timer;
        std::thread p_thread;
        std::atomic<bool> p_done;
        bool p_closeWanted;
        Ask p_ask;
};


AddCodeDialog::AddCodeDialog(WxMachineRegister* owner, const string& machine,
                             const vector<string>& codes)
    : wxDialog(owner, wxID_ANY, w("Add a code to " + machine),
               wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER),
      p_owner(owner), p_machine(machine), p_codes(codes), p_timer(this),
      p_done(false), p_closeWanted(false)
{
    wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
    SetSizer(top);
    wxFlexGridSizer* grid = new wxFlexGridSizer(2, 0, 0);
    grid->AddGrowableCol(1);
    top->Add(grid, wxSizerFlags().Expand().Border());
    wxSizerFlags label = wxSizerFlags().Right().Border().CentreVertical();

    grid->Add(new wxStaticText(this, wxID_ANY, "Code"), label);
    p_code = new ewxChoice(this, wxID_ANY);
    for (size_t i = 0; i < codes.size(); i++)
        p_code->Append(w(CodeFactory::displayName(codes[i])));
    p_code->SetSelection(0);
    grid->Add(p_code, wxSizerFlags().Border());

    grid->Add(new wxStaticText(this, wxID_ANY, "Modules"), label);
    p_modules = new ewxTextCtrl(this, wxID_ANY);
    p_modules->SetHint("only if the program needs 'module load'");
    p_modules->SetToolTip("Environment modules to load before the program is "
                          "looked for and before it runs, separated by spaces");
    p_modules->Enable(!owner->windowsPrograms());
    grid->Add(p_modules, wxSizerFlags().Expand().Border());

    grid->Add(new wxStaticText(this, wxID_ANY, "Program"), label);
    wxBoxSizer* row = new wxBoxSizer(wxHORIZONTAL);
    p_path = new ewxTextCtrl(this, wxID_ANY);
    p_path->SetToolTip("The program file on that machine, with its full path");
    row->Add(p_path, wxSizerFlags(1).CentreVertical());
    p_look = new ewxButton(this, wxID_ANY, "Look for it");
    p_look->SetToolTip("Look on the machine: the PATH, the usual folders and "
                       "the list of modules");
    row->Add(p_look, wxSizerFlags().Border(wxLEFT, 4));
    p_check = new ewxButton(this, wxID_ANY, "Check");
    p_check->SetToolTip("Look whether the file is there and is this code");
    row->Add(p_check, wxSizerFlags().Border(wxLEFT, 4));
    grid->Add(row, wxSizerFlags().Expand().Border());

    top->Add(new wxStaticText(this, wxID_ANY, "On the machine (click to use)"),
             wxSizerFlags().Border(wxLEFT|wxRIGHT));
    p_found = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxSize(560, 110));
    top->Add(p_found, wxSizerFlags(1).Expand().Border());
    p_report = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                              wxSize(560, 90), wxTE_MULTILINE|wxTE_READONLY);
    top->Add(p_report, wxSizerFlags(1).Expand().Border());

    wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer(1);
    p_add = new ewxButton(this, wxID_ANY, "Add");
    p_add->SetToolTip("Put the code in the form; Save then stores it");
    buttons->Add(p_add, wxSizerFlags().Border());
    ewxButton* close = new ewxButton(this, wxID_CANCEL, "Close");
    buttons->Add(close, wxSizerFlags().Border());
    top->Add(buttons, wxSizerFlags().Expand());

    p_code->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { codeChanged(); });
    p_path->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { enable(true); });
    p_look->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { start(true); });
    p_check->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { start(false); });
    p_found->Bind(wxEVT_LISTBOX, &AddCodeDialog::onFound, this);
    p_add->Bind(wxEVT_BUTTON, &AddCodeDialog::onAdd, this);
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });
    Bind(wxEVT_TIMER, &AddCodeDialog::onTimer, this);
    Bind(wxEVT_CLOSE_WINDOW, &AddCodeDialog::onClose, this);

    owner->reg("add:code", p_code);
    owner->reg("add:modules", p_modules);
    owner->reg("add:path", p_path);
    owner->reg("add:look", p_look);
    owner->reg("add:check", p_check);
    owner->reg("add:found", p_found);
    owner->reg("add:report", p_report);
    owner->reg("add:ok", p_add);
    owner->reg("add:close", close);

    codeChanged();
    Fit();
    SetMinSize(GetSize());
}


AddCodeDialog::~AddCodeDialog()
{
    p_timer.Stop();
    if (p_thread.joinable())
    {
        p_thread.join();
        RCommand::applyDeferredPassCache();
        p_owner->p_addBusy = false;
        WxJMSSubscriber* app = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
        if (app) app->deferMessages(false);
    }
}


//  What is known of one code says nothing about the next.
void AddCodeDialog::codeChanged()
{
    const string code = p_codes[p_code->GetSelection()];
    p_path->ChangeValue("");
    p_path->SetHint(w("e.g. " + SchedulerQuery::programHelp(
        code, p_owner->windowsPrograms()).examples[0]));
    p_modules->ChangeValue("");
    p_found->Clear();
    p_rows.clear();
    say("Look for it searches " + p_machine + "; or type the path and press "
        "Check.");
    enable(true);
}


void AddCodeDialog::enable(bool on)
{
    const bool path = !stripped((string)p_path->GetValue()).empty();
    p_code->Enable(on);
    p_look->Enable(on);
    p_found->Enable(on);
    p_path->SetEditable(on);
    p_modules->SetEditable(on);
    p_check->Enable(on && path);
    p_add->Enable(on && path);
}


void AddCodeDialog::start(bool look)
{
    if (p_thread.joinable())
        return;
    Ask a;
    a.look = look;
    a.code = p_codes[p_code->GetSelection()];
    a.path = stripped((string)p_path->GetValue());
    a.windows = p_owner->windowsPrograms();
    a.modules = a.windows ? string() : stripped((string)p_modules->GetValue());
    a.help = SchedulerQuery::programHelp(a.code, a.windows);
    a.places = SchedulerQuery::usualPlacesScript(a.help, a.code, p_machine,
                                                 a.windows);
    a.conn = p_owner->connection();
    p_ask = a;
    p_done = false;
    enable(false);
    say((look ? "Looking for " + a.code : "Checking " + a.path) + " on " +
        p_machine + " (at most about " + std::to_string(kTimeLimit) + " s)...");
    //  A quit message handled now would delete this window under the thread.
    WxJMSSubscriber* app = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
    if (app) app->deferMessages(true);
    p_owner->p_addBusy = true;
    const std::function<void()> job =
        SchedulerQuery::offThread(p_ask.conn, [this]() { work(p_ask); });
    p_thread = std::thread([this, job]() {
        try { job(); }
        catch (...) { p_ask.error = "the search failed"; }
        p_done = true;
    });
    p_timer.Start(100);
}


//  On the thread.
void AddCodeDialog::work(Ask& a)
{
    typedef std::chrono::steady_clock Clock;
    const Clock::time_point t0 = Clock::now();
    SchedulerQuery::Remote r(a.conn);
    if (!r.open(a.error))
        return;
    const string late = "no answer within " + std::to_string(kTimeLimit) + " s";
    auto run = [&](const string& script, string& out) {
        int left = kTimeLimit - (int)std::chrono::duration_cast<
            std::chrono::seconds>(Clock::now() - t0).count();
        if (left < 1)
        {
            out = late;
            return false;
        }
        vector<string> argv;
        argv.push_back("sh");
        argv.push_back("-c");
        argv.push_back(script + "exit 0\n");
        const Clock::time_point t1 = Clock::now();
        if (r.run(argv, out, left))
            return true;
        //  `out` is then only what came before the end: say why instead.
        out = Clock::now() - t1 >= std::chrono::seconds(left) ? late
                                                              : stripped(r.error());
        if (out.empty())
            out = "no answer";
        return false;
    };

    string out;
    vector<string> paths(1, a.path);
    if (a.look)
    {
        if (!run(SchedulerQuery::findProgramScript(a.help, a.modules), out))
        {
            a.error = out;
            return;
        }
        a.moduleError = SchedulerQuery::moduleError(out);
        paths = SchedulerQuery::parseFound(out);
        //  A search cut short has not shown that the code is missing.
        auto cutShort = [&](const string& what) {
            a.unfinished += (a.unfinished.empty() ? "" : " and ") + what;
            if (a.why.empty()) a.why = out;
        };
        if (paths.empty() && !a.places.empty())
        {
            if (run(a.places, out))
                paths = SchedulerQuery::parseFound(out);
            else
                cutShort("the usual folders");
        }
        if (paths.empty() && !a.windows)
        {
            const string s = SchedulerQuery::findModulesScript(a.help, a.code);
            if (!s.empty())
            {
                if (run(s, out))
                    a.modulesFound = SchedulerQuery::parseModules(out);
                else
                    cutShort("the modules");
            }
        }
        if (paths.empty())
            return;
    }
    if (!run(SchedulerQuery::checkProgramsScript(a.help, paths), out))
    {
        a.error = out;
        return;
    }
    vector<SchedulerQuery::ProgramCheck> all = SchedulerQuery::parseChecks(out);
    //  Programs with the code's signature first.
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < all.size(); i++)
            if ((all[i].state == "yes") == (pass == 0))
                a.checks.push_back(all[i]);
    //  Only a program known to be the code is run: another one of the same
    //  name could open a window or worse.
    if (!a.checks.empty() && a.checks[0].state == "yes")
    {
        const string s = SchedulerQuery::versionScript(a.help, a.checks[0].path,
                                                       a.modules);
        if (!s.empty() && run(s, out))
            a.version = SchedulerQuery::parseVersion(out);
    }
}


void AddCodeDialog::onTimer(wxTimerEvent&)
{
    if (!p_done || !p_thread.joinable())
        return;
    p_timer.Stop();
    p_thread.join();
    RCommand::applyDeferredPassCache();
    p_owner->p_addBusy = false;
    const bool closing = p_closeWanted;
    if (!closing)
    {
        showAnswer();
        enable(true);
    }
    WxJMSSubscriber* app = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
    if (app) app->deferMessages(false);
    if (closing)
        Close();
}


void AddCodeDialog::showAnswer()
{
    const Ask& a = p_ask;
    if (a.look)
    {
        p_found->Clear();
        p_rows.clear();
        for (size_t i = 0; i < a.checks.size(); i++)
        {
            p_rows.push_back(std::make_pair(false, a.checks[i].path));
            p_found->Append(w(a.checks[i].path +
                (a.checks[i].state == "yes" ? "" : "  (not confirmed)")));
        }
        for (size_t i = 0; i < a.modulesFound.size(); i++)
        {
            p_rows.push_back(std::make_pair(true, a.modulesFound[i]));
            p_found->Append(w("module " + a.modulesFound[i]));
        }
    }
    const string modNote = a.moduleError.empty() ? string() :
        "\nmodule load " + a.modules + " failed: " + a.moduleError;
    if (!a.checks.empty())
    {
        const SchedulerQuery::ProgramCheck& c = a.checks[0];
        if (a.look)
        {
            p_path->ChangeValue(w(c.path));
            p_found->SetSelection(0);
        }
        string text;
        WxMachineRegister::programCheckText(a.code, p_machine, c.path, c, text);
        if (!a.version.empty())
            text = text.substr(0, text.size() - 1) + ": " + a.version + ".";
        say(text + (a.checks.size() > 1 ? "\n" +
            std::to_string(a.checks.size()) + " programs were found; click "
            "another one to use it." : "") + modNote);
        return;
    }
    if (!a.error.empty() || !a.look)
    {
        say("Could not look on " + p_machine + ": " +
            (a.error.empty() ? string("no answer") : a.error));
        return;
    }
    string names;
    for (size_t i = 0; i < a.help.names.size(); i++)
        names += (i ? " or " : "") + a.help.names[i];
    const string cut = a.unfinished.empty() ? string() : "The search of " +
        a.unfinished + " did not finish" +
        (a.why.empty() ? "" : " (" + a.why + ")") + ". ";
    if (!a.modulesFound.empty())
        say("No " + names + " is on the PATH" + (cut.empty() ?
            " or in the usual folders" : "") + " of " +
            p_machine + ", but it has modules of that name: click one to load "
            "it and look again. " + cut + modNote);
    else if (!cut.empty())
        say("No " + names + " is on the PATH of " + p_machine + ". " + cut +
            "It may still be there: type the path if you know it, or look "
            "again." + modNote);
    else
        say("No " + names + " was found on " + p_machine + ", neither on the "
            "PATH, in the usual folders nor among its modules. Type the path "
            "if you know it." + modNote);
}


void AddCodeDialog::onFound(wxCommandEvent& event)
{
    const int row = event.GetInt();
    if (row < 0 || row >= (int)p_rows.size() || p_thread.joinable())
        return;
    const std::pair<bool, string> r = p_rows[row];
    if (r.first)
        p_modules->ChangeValue(w(r.second));
    else
        p_path->ChangeValue(w(r.second));
    start(r.first);
}


void AddCodeDialog::onAdd(wxCommandEvent&)
{
    if (p_thread.joinable())
        return;
    p_owner->addCodeToForm(p_codes[p_code->GetSelection()],
                           stripped((string)p_path->GetValue()),
                           stripped((string)p_modules->GetValue()));
    Close();
}


void AddCodeDialog::onClose(wxCloseEvent& event)
{
    if (p_thread.joinable())
    {
        //  The connection cannot be cut in the middle of a command.
        p_closeWanted = true;
        say("Closing as soon as " + p_machine + " has answered...");
        if (event.CanVeto())
            event.Veto();
        return;
    }
    p_owner->toolClosed("add:");
    if (IsModal())
        EndModal(wxID_CANCEL);
    else
        Destroy();
}


void WxMachineRegister::addCode()
{
    const string machine = stripped((string)p_fullName->GetValue());
    if (machine.empty())
    {
        displayMessage("Enter the machine's host name on the Machine tab "
                       "first.");
        return;
    }
    vector<string> codes;
    const vector<string> have = codesWithPath();
    for (size_t i = 0; i < p_codeNames.size(); i++)
        if (codeOffered(p_codeNames[i]) &&
            std::find(have.begin(), have.end(), p_codeNames[i]) == have.end())
            codes.push_back(p_codeNames[i]);
    if (codes.empty())
    {
        displayMessage("Every code ECCE offers already has a program on this "
                       "machine. Click a code in the list to change it.");
        return;
    }
    AddCodeDialog* dlg = new AddCodeDialog(this, machine, codes);
    p_toolDlg = dlg;
    dlg->CentreOnParent();
    if (p_scripted)
        dlg->Show();
    else
    {
        dlg->ShowModal();
        dlg->Destroy();
    }
}


//  As if typed on the tab, so undo, the source tags and Save treat it alike.
void WxMachineRegister::addCodeToForm(const string& code, const string& path,
                                      const string& modules)
{
    this->syncDraft();
    for (size_t i = 0; i < p_codeNames.size(); i++)
        if (p_codeNames[i] == code)
            p_codePaths[i]->SetValue(w(path));
    //  A code hidden in Preferences is listed once it has a program.
    fillCodeList();
    selectCodeByName(code);
    CodeLine* ml = codeLine("modules");
    if (!modules.empty() && ml != NULL && ml->ctrl != NULL)
        ml->ctrl->SetValue(w(modules));
    updateDirty();
    codeLinesTags();
    showProgramCheck("Added to the form. Save stores it.");
}
