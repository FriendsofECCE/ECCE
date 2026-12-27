/**
 * @file
 *
 *  Test hook for the Launcher; see the header.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fstream>

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "wx/dcmemory.h"
#include "wx/statbox.h"
#include "wx/scrolwin.h"

#include "LaunchPanel.H"
#include "WxLauncherScript.H"
#include "wxgui/WindowShot.H"

using std::string;
using std::vector;

//  Words split on blanks; '...' and "..." keep their blanks.
static vector<string> words(const string& line)
{
    vector<string> out;
    size_t i = 0;
    while (i < line.size())
    {
        while (i < line.size() && isspace((unsigned char)line[i]))
            i++;
        if (i >= line.size() || line[i] == '#')
            break;
        string w;
        char q = 0;
        for (; i < line.size(); i++)
        {
            char c = line[i];
            if (q) { if (c == q) q = 0; else w += c; }
            else if (c == '\'' || c == '"') q = c;
            else if (isspace((unsigned char)c)) break;
            else w += c;
        }
        out.push_back(w);
    }
    return out;
}


LauncherScript::LauncherScript(LaunchPanel* frame, const string& file)
    : p_frameRef(frame), p_frame(frame), p_timer(this), p_failures(0),
      p_loaded(false)
{
    std::ifstream in(file.c_str());
    p_loaded = in.good();
    string line;
    while (std::getline(in, line))
        if (!words(line).empty())
            p_cmds.push_back(line);
    Bind(wxEVT_TIMER, &LauncherScript::onTimer, this);
}


void LauncherScript::start()
{
    if (!p_loaded)
        fail("cannot read the script");
    p_timer.StartOnce(500);
}


// Visible siblings that cover each other, or a child outside its parent's
// client area: the signs of a sizer laid out for other contents (#1438).
// A static box encloses its siblings by design and is left out.
static void layoutFaults(wxWindow *parent, vector<string>& out)
{
    auto name = [](wxWindow *w) {
        string l = w->GetLabel().ToStdString();
        const wxRect r = w->GetRect();
        const wxSize a = w->GetClientSize();
        return wxString(w->GetClassInfo()->GetClassName()).ToStdString() +
            (l.empty() ? "" : " '" + l + "'") +
            wxString::Format(" id=%d rect=(%d,%d %dx%d) client=%dx%d",
                w->GetId(), r.x, r.y, r.width, r.height, a.x, a.y).ToStdString();
    };
    vector<wxWindow*> kids;
    for (wxWindow *c : parent->GetChildren())
        if (c->IsShown() && !c->IsTopLevel() && !wxDynamicCast(c, wxStaticBox))
            kids.push_back(c);
    const wxSize area = parent->GetClientSize();
    const bool scrolled = wxDynamicCast(parent, wxScrolledWindow) != NULL;
    for (size_t i = 0; i < kids.size(); i++) {
        wxRect a = kids[i]->GetRect();
        if (a.width <= 0 || a.height <= 0) continue;
        if (!scrolled && (a.x < 0 || a.y < 0 ||
                          a.GetRight() >= area.x || a.GetBottom() >= area.y))
            out.push_back(name(kids[i]) + " outside " + name(parent));
        for (size_t j = 0; j < i; j++) {
            wxRect b = kids[j]->GetRect();
            if (b.width > 0 && b.height > 0 && a.Intersects(b))
                out.push_back(name(kids[i]) + " over " + name(kids[j]));
        }
        layoutFaults(kids[i], out);
    }
}


void LauncherScript::fail(const string& what)
{
    p_failures++;
    fprintf(stderr, "[LAUNCHER] FAIL %s\n", what.c_str());
}


bool LauncherScript::shot(const string& file)
{
    return ecceWindowShot(p_frame, file);
}


void LauncherScript::finish()
{
    fprintf(stderr, "[LAUNCHER] script done failures=%d\n", p_failures);
    fflush(stderr);
    _exit(p_failures ? 1 : 0);
}


void LauncherScript::onTimer(wxTimerEvent&)
{
    // Modal loops must keep reading answers, while other commands wait for
    // the launch or check to return.
    if (p_running)
    {
        p_timer.StartOnce(200);
        if (p_cmds.empty()) return;
        const auto w = words(p_cmds.front());
        if (w[0] != "answer" && w[0] != "shot" && w[0] != "wait") return;
        bool modal = false;
        for (auto node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext())
            if (auto dlg = wxDynamicCast(node->GetData(), wxDialog))
                modal = modal || dlg->IsModal();
        if (!modal) return;
        p_cmds.pop_front();
        p_timer.StartOnce(runCommand(w));
        return;
    }
    if (p_cmds.empty() || p_frameRef.get() == NULL)
    {
        finish();
        return;
    }
    string line = p_cmds.front();
    p_cmds.pop_front();
    fprintf(stderr, "[LAUNCHER] > %s\n", line.c_str());
    p_running = true;
    p_timer.StartOnce(200);
    int delay = runCommand(words(line));
    p_running = false;
    p_timer.StartOnce(delay);
}


int LauncherScript::runCommand(const vector<string>& w)
{
    const string& cmd = w[0];
    size_t n = w.size();

    if (cmd == "machine" && n == 2)
    {
        if (!p_frame->selectMachine(w[1]))
            fail("machine " + w[1] + ": not in the list");
    }
    else if (cmd == "answer" && n == 2)
    {
        int id = w[1] == "yes" ? wxID_YES : w[1] == "cancel" ? wxID_CANCEL :
                 w[1] == "ok" ? wxID_OK : w[1] == "no" ? wxID_NO : wxID_NONE;
        wxDialog *dialog = nullptr;
        for (auto node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext())
            if (auto dlg = wxDynamicCast(node->GetData(), wxDialog))
                if (dlg->IsModal()) dialog = dlg;
        if (id == wxID_NONE || !dialog || !dialog->FindWindow(id))
            fail("answer: no matching modal button");
        else
        {
            fprintf(stderr, "[LAUNCHER] answered %s: %s\n",
                    (const char *)dialog->GetTitle().utf8_str(), w[1].c_str());
            dialog->EndModal(id);
        }
    }
    else if (cmd == "pick" && n == 2)
    {
        if (!p_frame->pickMachine(w[1]))
            fail("pick " + w[1] + ": not in the list");
    }
    else if (cmd == "editable" && n == 2)
        p_frame->hookEditAllowed(w[1] == "1");
    else if (cmd == "queue" && n == 2)
    {
        if (!p_frame->selectQueue(w[1]))
            fail("queue " + w[1] + ": not in the list");
    }
    else if (cmd == "click" && n == 2 && w[1] == "machine-settings")
    {
        if (!p_frame->clickMachineSettings())
            fail("the Machine settings button is missing or disabled");
    }
    else if (cmd == "click" && n == 2 && w[1] == "advanced")
        p_frame->toggleAdvanced();
    else if (cmd == "username" && n == 2)
        p_frame->setUsername(w[1]);
    else if (cmd == "launch" && n == 1)
    {
        if (!p_frame->clickLaunch())
            fail("the Launch button is missing or disabled");
    }
    else if (cmd == "stage" && n == 1)
    {
        wxCommandEvent ev;
        p_frame->stageLaunchMenuItemClickCB(ev);
    }
    else if (cmd == "finish" && n == 1)
    {
        wxCommandEvent ev;
        p_frame->finishLaunchMenuItemClickCB(ev);
    }
    else if (cmd == "procs" && n == 2)
        p_frame->setProcessors(atoi(w[1].c_str()));
    else if (cmd == "walltime" && n == 2)
        p_frame->setWallTime(atol(w[1].c_str()));
    else if (cmd == "threads" && n == 2)
        p_frame->setThreads(atoi(w[1].c_str()));
    else if (cmd == "code" && n == 2)
        p_frame->setScriptCode(w[1]);
    else if (cmd == "gpus" && (n == 2 || n == 3))
        p_frame->setGpus(atoi(w[1].c_str()), n == 3 ? w[2] : string());
    else if (cmd == "mpicheck" && n == 2)
        fprintf(stderr, "[LAUNCHER] mpicheck %s: %s\n", w[1].c_str(),
                p_frame->confirmMpiLauncher(w[1]) ? "go" : "cancel");
    else if (cmd == "sizecheck" && n == 1)
        fprintf(stderr, "[LAUNCHER] sizecheck: %s\n",
                p_frame->confirmQmSize() ? "go" : "cancel");
    else if (cmd == "sizefitted" && n == 1)
        fprintf(stderr, "[LAUNCHER] sizefitted: %s\n",
                p_frame->qmDensityFitting() ? "yes" : "no");
    else if (cmd == "sizetext" && n == 4)
        fprintf(stderr, "[LAUNCHER] sizetext %s %s %s: %s\n", w[1].c_str(), w[2].c_str(),
                w[3].c_str(), LaunchPanel::qmSizeWarning("Geometry", true, atoi(w[1].c_str()),
                atoi(w[2].c_str()), false, w[3] == "fitted").c_str());
    else if (cmd == "launchwarn" && n == 2)
    {
        // a literal \n in the word stands for a newline
        string t = w[1];
        for (size_t at; (at = t.find("\\n")) != string::npos; )
            t.replace(at, 2, "\n");
        fprintf(stderr, "[LAUNCHER] launchwarn: %s\n",
                p_frame->confirmLaunchWarning(t) ? "go" : "cancel");
    }
    else if (cmd == "rundir" && n == 2)
        p_frame->setRunDirectory(w[1]);
    else if (cmd == "account" && n == 2)
        p_frame->setAccount(w[1]);
    else if (cmd == "profile" && n == 2)
    {
        if (!p_frame->hookProfile(w[1]))
            fail("profile " + w[1] + ": not in the list");
    }
    else if (cmd == "reload")
        p_frame->machRegChanged();
    else if (cmd == "exec" && n >= 2)
    {
        int rc = system(w[1].c_str());
        if (rc != 0)
            fail("exec '" + w[1] + "' returned " + std::to_string(rc));
    }
    else if (cmd == "expect" && n >= 3)
    {
        string got = p_frame->hookGet(w[1]);
        string want = w[2];
        if (got != want)
            fail("expect " + w[1] + ": got '" + got + "', wanted '" + want + "'");
        else
            fprintf(stderr, "[LAUNCHER] ok %s = '%s'\n", w[1].c_str(), got.c_str());
    }
    else if (cmd == "print" && n == 2)
        fprintf(stderr, "[LAUNCHER] %s = %s\n", w[1].c_str(),
                p_frame->hookGet(w[1]).c_str());
    else if (cmd == "wait" && n == 2)
        return atoi(w[1].c_str());
    else if (cmd == "shot" && n == 2)
    {
        if (!shot(w[1]))
            fail("shot " + w[1]);
    }
    else if (cmd == "layout" && n == 1)
    {
        // Laid out on idle, as a user sees it, before measuring.
        wxTheApp->ProcessIdle();
        vector<string> faults;
        layoutFaults(wxGetTopLevelParent(p_frame), faults);
        for (const string& f : faults)
            fail("layout: " + f);
        if (faults.empty())
            fprintf(stderr, "[LAUNCHER] ok layout\n");
    }
    else if (cmd == "quit")
        finish();
    else
        fail("bad command: " + cmd);
    return 200;
}
