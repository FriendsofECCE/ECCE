/**
 * @file
 *
 *  Register Machines, Codes tab: "Test job" (#857).  Runs the code's stored
 *  example (<ProgramTest> in its .edml) on the machine through ECCE's own
 *  commands, as a calculation in the project Machine_tests, and says in one
 *  sentence how it went.  The Organizer of the running session does the
 *  launch; this window only follows the calculation's state on a timer, and
 *  closing it leaves the job running.
 */

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <regex>
#include <sstream>
#include <thread>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "comm/CodePrograms.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/Job.H"
#include "dsm/Resource.H"
#include "util/Filesystem.H"
#include "util/Spawn.H"
#include "util/EcceURL.H"
#include "util/Ecce.H"
#include "util/LocalData.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxTextCtrl.H"

#include "WxMachineRegister.H"

using std::string;
using std::vector;

static const char* kProject = "Machine_tests";

//  Seconds from the launch to "still waiting".
static int queueWait()
{
    const char* s = getenv("ECCE_TEST_QUEUE_WAIT");
    return s != NULL && atoi(s) > 0 ? atoi(s) : 600;
}

struct WxMachineRegister::TestRun
{
    string code, machine, calc;     // calc: the copy's path or URL, once made
    string folder, example, name;
    bool cluster = false;
    std::atomic<bool> launched{false};
    std::atomic<bool> done{false};  // the commands have ended
    string failure;                 // set when they did not launch the copy
    string copy;                    // the new calculation
    std::thread worker;
    time_t started = 0;
    ~TestRun() { if (worker.joinable()) worker.detach(); }
};


static string clean(const string& in)
{
    string o;
    for (char c : in)
        o += (isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_';
    return o;
}


static string lastLine(const string& s)
{
    std::istringstream in(s);
    string l, last;
    while (std::getline(in, l))
        if (!l.empty())
            last = l;
    return last;
}


//  Runs one ECCE command; its output (both streams) and exit status.
static int runTool(const vector<string>& args, string& out)
{
    Spawn::Options o;
    o.err = Spawn::WITH_OUTPUT;
    Spawn::Result r = Spawn::run(args, o);
    out += r.out;
    return r.status;
}


static string toolPath(const string& tool)
{
    return string(Ecce::ecceHome()) + "/bin/" + tool;
}


//  Where ECCE's commands find a project: a path in local data, a URL with a
//  data server.
static string projectArg(const string& tail)
{
    if (!LocalData::dir().empty())
        return LocalData::userHome() + "/" + tail;
    EDSIServerCentral central;
    return central.getDefaultUserHome().toString() + "/" + tail;
}


void WxMachineRegister::updateTestButton()
{
    if (p_testBtn == NULL)
        return;
    string code;
    if (p_codeSel >= 0 && p_codeSel < (int)p_codeNames.size())
        code = p_codeNames[p_codeSel];
    CodePrograms::Description d;
    const bool has = !code.empty() && CodePrograms::described(code, d) &&
                     !d.test.empty();
    p_testBtn->Enable(has && !(p_test && !p_test->done));
    p_testBtn->SetToolTip(has
        ? "Run a small stored example of this code on this machine and "
          "say whether it worked (needs ECCE running)"
        : "This code has no stored example to test with");
}


void WxMachineRegister::testJob()
{
    if (p_codeSel < 0 || p_codeSel >= (int)p_codeNames.size())
        return;
    const string code = p_codeNames[p_codeSel];
    CodePrograms::Description d;
    if (!CodePrograms::described(code, d) || d.test.empty())
        return;
    if (p_loadedName.empty() || isDirty())
    {
        displayMessage("Save the machine first: the test uses the saved "
                       "settings, not the form.");
        return;
    }
    bool cluster = false;
    if (p_qmgrChoice != NULL)
        cluster = (string)p_qmgrChoice->GetStringSelection() != "None";
    if (cluster &&
        ask("Test job", "This sends a small job (1 core, 10 minutes) to "
            "the queue of " + p_loadedName + " with its default queue and "
            "account. Submit it?", "", wxYES_NO | wxICON_QUESTION, "Submit",
            "Cancel", "") != wxID_YES)
        return;

    std::shared_ptr<TestRun> run = std::make_shared<TestRun>();
    run->code = code;
    run->machine = p_loadedName;
    run->cluster = cluster;
    run->example = d.test;
    run->name = d.test.substr(d.test.rfind('/') + 1);
    run->folder = string(kProject) + "/" + clean(code) + "_on_" +
                  clean(p_loadedName);
    run->started = time(NULL);
    p_test = run;
    updateTestButton();
    showProgramCheck("Starting the test job through ECCE...");

    const string folder = projectArg(run->folder);
    const string source = projectArg(d.test);
    TestRun* r = run.get();
    std::shared_ptr<TestRun> keep = run;
    r->worker = std::thread([keep, folder, source]() {
        TestRun* t = keep.get();
        string out;
        vector<string> mk = {toolPath("ecce-mkdir"), "-p", folder};
        int rc = runTool(mk, out);
        if (rc == 2)
            t->failure = "ECCE is not running. Start ECCE (the ecce "
                         "command); the test job runs in its Organizer.";
        else if (rc != 0)
            t->failure = "Could not make the project " + string(kProject) +
                         ": " + lastLine(out);
        if (t->failure.empty())
        {
            //  A copy made by an earlier test is used again.
            out.clear();
            vector<string> cp = {toolPath("ecce-copy"), source, folder};
            rc = runTool(cp, out);
            if (rc != 0 && out.find("already something named") == string::npos)
                t->failure = "The example " + t->example + " could not be "
                    "copied (" + lastLine(out) + "). Open it once with File "
                    "> Open Example Calculations.";
        }
        if (t->failure.empty())
        {
            out.clear();
            vector<string> rr = {toolPath("ecce-rerun"), "on=" + t->machine,
                                 "cores=1"};
            if (t->cluster)
                rr.push_back("wall=0 0:10");
            rr.push_back("launch");
            rr.push_back(folder + "/" + t->name);
            runTool(rr, out);
            std::smatch m;
            const string line = lastLine(out);
            if (std::regex_search(line, m, std::regex("rerun as ([^ ,]+), job id")))
            {
                t->copy = folder + "/" + m[1].str();
                t->started = time(NULL);
                t->launched = true;
            }
            else
                t->failure = "ECCE did not launch the test: " + line;
        }
        t->done = true;
    });
    p_testTimer.Start(2000);
}


//  The calculation's state as the data store holds it.
static string stateOf(const string& calc)
{
    if (!LocalData::dir().empty())
    {
        // A line is "." TAB <namespace>:state TAB type TAB value, the value
        // as the Organizer writes it ("Complete", "Failed", ...).
        std::ifstream in(calc + "/.ecce-meta");
        string l, state;
        const std::regex re("^\\.\t[^\t]*:state\t[^\t]*\t(.*)$");
        while (std::getline(in, l))
        {
            std::smatch m;
            if (std::regex_search(l, m, re))
                state = m[1].str();
        }
        if (state == "Complete")
            return "completed";
        if (state == "System")
            return "system_failure";
        for (char& c : state)
            c = (char)tolower((unsigned char)c);
        return state;
    }
    Job* job = dynamic_cast<Job*>(EDSIFactory::getResource(EcceURL(calc)));
    if (job == NULL)
        return "";
    switch (job->getState())
    {
        case ResourceDescriptor::STATE_COMPLETED: return "completed";
        case ResourceDescriptor::STATE_FAILED: return "failed";
        case ResourceDescriptor::STATE_KILLED: return "killed";
        case ResourceDescriptor::STATE_UNSUCCESSFUL: return "unsuccessful";
        case ResourceDescriptor::STATE_SYSTEM_FAILURE: return "system_failure";
        case ResourceDescriptor::STATE_RUNNING: return "running";
        default: return "submitted";
    }
}


//  The last lines of the newest output file of a calculation (local data).
static string outputTail(const string& calc)
{
    if (LocalData::dir().empty())
        return "";
    string best;
    time_t when = 0;
    for (const char* sub : {"", "/Outputs"})
    {
        string dir = calc + sub;
        for (const char* ext : {".out", ".log", ".qmout", ".eprint"})
        {
            std::error_code ec;
            for (const auto& e : ecce::fs::directory_iterator(dir, ec))
            {
                const string f = e.path().string(), name = e.path().filename().string();
                const size_t n = strlen(ext);
                struct stat st;
                if (name.size() > n && name[0] != '.' &&
                    name.compare(name.size() - n, n, ext) == 0 &&
                    stat(f.c_str(), &st) == 0 && st.st_mtime >= when)
                {
                    when = st.st_mtime;
                    best = f;
                }
            }
        }
    }
    if (best.empty())
        return "";
    std::ifstream in(best);
    vector<string> lines;
    string l;
    while (std::getline(in, l))
        if (!l.empty())
            lines.push_back(l);
    string t;
    for (size_t i = lines.size() > 3 ? lines.size() - 3 : 0; i < lines.size(); i++)
        t += (t.empty() ? "" : " | ") + lines[i];
    return t;
}


void WxMachineRegister::testTick()
{
    std::shared_ptr<TestRun> t = p_test;
    if (!t)
    {
        p_testTimer.Stop();
        return;
    }
    string text;
    bool end = false;
    if (!t->done)
        return;
    if (!t->launched)
    {
        text = t->failure;
        end = true;
    }
    else
    {
        const string url = t->copy;
        const string state = stateOf(url);
        const string who = t->code + " on " + t->machine;
        if (state == "completed")
        {
            text = "The test job of " + who + " finished.";
            end = true;
        }
        else if (state == "failed" || state == "killed" ||
                 state == "unsuccessful" || state == "system_failure")
        {
            const string tail = outputTail(url);
            text = "The test job of " + who + " failed" +
                   (tail.empty() ? "." : ": " + tail);
            end = true;
        }
        //  A job that runs is followed to its end, however long it takes; so
        //  is one on a machine without a queue, which has nothing to wait for.
        else if (t->cluster && state != "running" &&
                 difftime(time(NULL), t->started) > queueWait())
        {
            text = "The test job of " + who + " is still waiting; it stays "
                   "in the queue. See " + t->copy + " in ECCE.";
            end = true;
        }
        else
            showProgramCheck("Test job of " + who + ": " +
                             (state.empty() ? "waiting" : state) + "...");
    }
    if (!end)
        return;
    p_testTimer.Stop();
    p_test.reset();
    updateTestButton();
    if (p_scripted)
    {
        fprintf(stderr, "[MACHREG] testjob: %s\n", text.c_str());
        p_lastMessage = text;
    }
    showProgramCheck(text);
}
