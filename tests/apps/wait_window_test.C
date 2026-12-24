// The Organizer's waits for a machine (#780): one whose work throws must end,
// and one whose window was destroyed must say so, also when the work ended in
// the same turn of the event loop.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include <unistd.h>

#include "wx/wx.h"
#include "wx/timer.h"

#include "ReconnectSelected.H"

static int failures = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
  fflush(stdout);
}

static void sleepMs(int ms)
{
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

class TestApp : public wxApp
{
public:
  bool OnInit() override
  {
    p_keep = new wxFrame(0, wxID_ANY, "keeps the program running");
    p_keep->Show();
    CallAfter([this]() { tests(); });
    return true;
  }

  // The work ends and the window goes while the wait handles one event.
  wxFrame *windowThatGoes(const std::shared_ptr<std::atomic<bool> >& go)
  {
    wxFrame *window = new wxFrame(0, wxID_ANY, "goes");
    window->Show();
    wxTimer *t = new wxTimer;
    t->Bind(wxEVT_TIMER, [window, go](wxTimerEvent&) {
      *go = true;
      sleepMs(400);
      delete window;
    });
    t->StartOnce(300);
    return window;
  }

  void tests()
  {
    auto go = std::make_shared<std::atomic<bool> >(false);
    bool result = true;
    bool done = ReconnectSelected::runRemote(windowThatGoes(go), 0, "work",
        [go]() { while (!*go) sleepMs(10); return true; }, result);
    check(!done, "work that ends as the window goes: the wait says it is gone");

    // Before the repair this wait had no end.
    std::atomic<bool> ended(false);
    std::thread watch([&ended]() {
      for (int i = 0; i < 100 && !ended; i++) sleepMs(100);
      if (ended) return;
      check(false, "work that throws: the wait ends");
      _exit(1);
    });
    result = true;
    done = ReconnectSelected::runRemote(p_keep, 0, "work",
        []() -> bool { throw std::runtime_error("broken answer"); }, result);
    ended = true;
    watch.join();
    check(done && !result, "work that throws: the wait ends, and it failed");
    p_keep->Destroy();
  }

private:
  wxFrame *p_keep = 0;
};

wxIMPLEMENT_APP_NO_MAIN(TestApp);

int main(int argc, char **argv)
{
  wxEntry(argc, argv);
  printf("%s\n", failures ? "FAILED" : "PASSED");
  fflush(stdout);
  _exit(failures ? 1 : 0);     // not wx's teardown: it is not under test
}
