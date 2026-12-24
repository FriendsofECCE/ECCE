// The Organizer's start feedback (ToolStartup) in the orders a running
// program cannot be made to repeat: the tool's up notice arriving while the
// status line is drawn, and a request repeated during and after a slow start.
#include <cstdio>
#include <string>
#include <vector>

#include "wx/app.h"
#include "wx/evtloop.h"
#include "wx/frame.h"
#include "wx/init.h"
#include "wx/utils.h"

#include "ToolStartup.H"

bool ecceWindowShot(wxWindow*, const wxString&) { return false; }

static int failures = 0;
static void check(bool ok, const char *what, const std::string& got)
{
  printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, ok ? "" : ": ",
         ok ? "" : got.c_str());
  if (!ok) failures++;
}
static bool has(const std::string& s, const char *t)
{ return s.find(t) != std::string::npos; }

static void run(long ms)
{
  for (long t = 0; t < ms; t += 50) { wxMilliSleep(50); wxYield(); }
}

int main(int argc, char **argv)
{
  wxApp::SetInstance(new wxApp);
  if (!wxEntryStart(argc, argv)) { printf("SKIP: no display\n"); return 77; }
  {
    wxEventLoop loop;
    wxEventLoopActivator active(&loop);
    wxFrame *frame = new wxFrame(0, wxID_ANY, "t");
    frame->Show();
    const std::string url = "file:///p/study/dynamics";

    // The up notice arrives inside the status line's own drawing, at the
    // moment the small window is due.
    bool upNow = false;
    ToolStartup *ts = 0;
    ts = new ToolStartup(frame, [&](const std::string&) {
      if (upNow) { upNow = false; ts->up("Viewer", url); }
    });
    ts->begin("Viewer", "Viewer", url, false);
    wxMilliSleep(1600);
    upNow = true;
    run(400);
    check(!upNow && has(ts->report(), "window=none") &&
          has(ts->report(), "pending=0"),
          "no start window is left once the tool is up", ts->report());

    // The same request again while the tool starts.
    check(ts->begin("Viewer", "Viewer", url, false), "a new start is sent", "");
    check(!ts->begin("Viewer", "Viewer", url, false),
          "the second request is not sent", "");
    check(has(ts->report(), "The Viewer for dynamics is already opening"),
          "the status line says why", ts->report());
    ts->up("Viewer", url);
    check(has(ts->report(), "status=\"\""), "and is cleared", ts->report());

    // Again after the first attempt was given up (30 s): the up notice ends
    // the new request, not the old one.
    ts->begin("Viewer", "Viewer", url, false);
    run(30600);
    check(has(ts->report(), "has not started"), "a start is given up",
          ts->report());
    check(ts->begin("Viewer", "Viewer", url, false),
          "it can be asked for again", "");
    ts->up("Viewer", url);
    check(has(ts->report(), "pending=0") && has(ts->report(), "busy=0"),
          "nothing is left waiting after that", ts->report());

    // A slow tool: its signs of life keep it from being given up, and a tool
    // that has ended is reported at once (#564).
    ts->begin("Viewer", "Viewer", url, false);
    for (int k = 0; k < 3; k++) { run(10500); ts->sign("Viewer", url, true); }
    run(300);
    check(has(ts->report(), "state=starting") &&
          has(ts->report(), "is still starting") &&
          has(ts->report(), "window=shown"),
          "a slow tool with signs of life is still starting", ts->report());
    ts->sign("Viewer", url, false);
    check(has(ts->report(), "state=timed out") &&
          has(ts->report(), "has not started"),
          "a tool that has ended has not started", ts->report());
    ts->sign("Viewer", url, true);
    check(has(ts->report(), "state=starting"), "a late sign takes it back",
          ts->report());
    ts->up("Viewer", url);
    check(has(ts->report(), "pending=0") && has(ts->report(), "window=none"),
          "and its window ends it", ts->report());

    // The program itself was busy opening the tool: no tick came meanwhile.
    ts->begin("Viewer", "Viewer", url, false);
    run(200);
    wxSleep(31);
    run(300);
    check(!has(ts->report(), "has not started"),
          "a blocked event loop is not a tool that has not started",
          ts->report());
    ts->up("Viewer", url);
    delete ts;
    frame->Destroy();
    wxYield();
  }
  wxEntryCleanup();
  printf(failures ? "FAILED\n" : "PASSED\n");
  return failures ? 1 : 0;
}
