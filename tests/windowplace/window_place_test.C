// A frame centred at its pre-map size that grows when GTK maps it must end
// fully on the display (#1324), without the size-event watcher's help; a
// frame placed on purpose stays put.  Run on a 1024x768 Xvfb.
#include <cstdio>

#include "wx/wx.h"
#include "wx/display.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include "wxgui/ewxFrame.H"

static int failures = 0;

static void check(bool ok, const char* what, const wxRect& r)
{
  std::printf("%s %s: %dx%d at %d,%d\n", ok ? "ok  " : "FAIL", what,
              r.width, r.height, r.x, r.y);
  if (!ok) failures++;
}

static void pump(int ms = 500)
{
  wxStopWatch watch;
  while (watch.Time() < ms) {
    wxYield();
    wxMilliSleep(10);
  }
}

static bool onScreen(wxWindow* win)
{
#ifdef __WXGTK__
  return gtk_widget_get_visible(win->GetHandle());
#else
  return win->IsShown();
#endif
}

// There is no window manager to maximize a window, so the state is claimed.
class Frame : public ewxFrame
{
 public:
  Frame(const wxPoint& pos, const wxSize& client)
    : ewxFrame(NULL, wxID_ANY, "place", pos), maximized(false)
  {
    SetClientSize(client);
    fitToScreen();   // binds the watcher; the handler below then hides it
    Bind(wxEVT_SIZE, [this](wxSizeEvent&) { Layout(); });
  }

  bool IsMaximized() const override { return maximized; }

  // As a sizer's hints do: applied by GTK at the map, not before.
  void growAtMap(const wxSize& client) { SetMinClientSize(client); }

  bool maximized;
};

class App : public wxApp
{
 public:
  bool OnInit() override { return true; }

  int OnRun() override
  {
    SetExitOnFrameDelete(false);
    const wxRect area = wxDisplay(0u).GetClientArea();
    if (area.width != 1024 || area.height != 768) {
      std::printf("FAIL the display is %dx%d, not 1024x768\n",
                  area.width, area.height);
      return 1;
    }

    Frame* f = new Frame(wxDefaultPosition, wxSize(400, 300));
    f->Centre();
    f->growAtMap(wxSize(400, 650));
    const int before = f->GetClientSize().y;
    f->Show();
    pump();
    // Without the growth the next check would pass for nothing.
    check(onScreen(f), "shown", f->GetRect());
    check(before == 300 && f->GetClientSize().y >= 650, "grew at the map",
          f->GetRect());
    check(area.Contains(f->GetRect()), "grown frame is on the display",
          f->GetRect());
    f->Destroy();

    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->growAtMap(wxSize(400, 500));
    f->Show();
    pump();
    check(f->GetClientSize().y >= 500 && f->GetPosition() == wxPoint(37, 41),
          "restored position kept, grown but fits", f->GetRect());
    f->Destroy();

    // Moved partly off the display before the deferred call can come.
    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->Show();
    f->Move(800, 600);
    pump();
    check(f->GetPosition() == wxPoint(800, 600),
          "moved after Show() and not grown: kept", f->GetRect());
    f->Destroy();

    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->maximized = true;
    f->Move(300, 400);
    f->growAtMap(wxSize(400, 650));
    f->Show();
    pump();
    check(f->GetClientSize().y >= 650 && f->GetPosition() == wxPoint(300, 400),
          "maximized frame not touched", f->GetRect());
    f->Destroy();

    // The deferred call must not reach a window hidden or gone by then.
    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->growAtMap(wxSize(400, 650));
    f->Show();
    f->Destroy();
    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->growAtMap(wxSize(400, 650));
    f->Show();
    delete f;
    f = new Frame(wxPoint(37, 41), wxSize(400, 300));
    f->growAtMap(wxSize(400, 650));
    f->Show();
    f->Show(false);
    pump();
    // Not IsShown(): after this wxGTK's own late showing makes that true for a
    // plain wxFrame too, with the window still hidden.
    check(!onScreen(f), "shown and closed at once", f->GetRect());
    f->Destroy();
    pump(50);

    std::fflush(stdout);
    return failures ? 1 : 0;
  }
};

wxIMPLEMENT_APP(App);
