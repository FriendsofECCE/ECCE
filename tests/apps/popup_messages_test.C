// A message that arrives while a context menu is open runs only after the
// handler that opened the menu has returned; before, it could replace the
// window whose handler was still running (#1239).  Messages a launch held
// back are dropped with their subscriber when its tab closes (#1122).
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "wx/wx.h"
#include "wx/timer.h"
#include <gtk/gtk.h>
#include "util/MqttLink.H"
#define private public
#include "wxgui/WxJMSSubscriber.H"
#undef private
#include "wxgui/ewxWindowUtils.H"

static int failures = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  fflush(stdout);
  if (!ok) failures++;
}

struct Tool : WxJMSSubscriber, WxJMSListener {
  Tool() : WxJMSSubscriber("PopupTest") {
    subscribe("ecce_url_state", this, (wxJmsCBFunc)&Tool::stateMCB);
  }
  void stateMCB(JMSMessage&) { calls++; }
  void arrive() { JMSMessage m; deliver("ecce_url_state", m); }
  static int calls;
};
int Tool::calls = 0;

class TestApp : public wxApp, public WxJMSSubscriber, public WxJMSListener {
public:
  TestApp() : WxJMSSubscriber("PopupTestApp") {}
  bool OnInit() override {
    subscribe("ecce_url_state", this, (wxJmsCBFunc)&TestApp::stateMCB);
    p_frame = new wxFrame(0, wxID_ANY, "popup messages");
    p_panel = new wxPanel(p_frame);
    p_frame->Show();
    wxApp::CallAfter([this]() { popup(); });
    return true;
  }
  int OnRun() override { wxApp::OnRun(); return failures ? 1 : 0; }

  void stateMCB(JMSMessage&) {
    p_calls++;
    if (p_inHandler) p_early = true;
    delete p_panel;                        // as a new context panel does
    p_panel = 0;
  }

  void popup() {
    wxMenu menu;
    menu.Append(wxID_ANY, "one");
    menu.AppendCheckItem(wxID_ANY, "two");
    bool open = false;
    wxTimer arrive, shut;
    arrive.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
      open = ewxPopupMenuOpen();
      JMSMessage m;
      deliver("ecce_url_state", m);
    });
    shut.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
      gtk_menu_shell_deactivate(GTK_MENU_SHELL(menu.m_menu));
    });
    arrive.StartOnce(500);
    shut.StartOnce(1500);
    p_inHandler = true;
    ewxPopupMenu(p_panel, menu);
    check(open, "the menu was open when the message came");
    check(!p_early && p_panel, "the message waited for the menu's handler");
    p_inHandler = false;
    check(!ewxPopupMenuOpen(), "the menu is closed");
    wxApp::CallAfter([this]() {
      check(p_calls == 1 && !p_panel, "the message ran afterwards");
      closedTool();
    });
  }

  void closedTool() {
    Tool *kept = new Tool, *closed = new Tool;
    for (Tool *t : {kept, closed}) {
      t->deferMessages(true);
      t->arrive();
      t->deferMessages(false);
    }
    check(Tool::calls == 0, "the held messages wait for the event loop");
    delete closed;
    wxTimer *end = new wxTimer;
    end->Bind(wxEVT_TIMER, [this, kept](wxTimerEvent&) {
      check(Tool::calls == 1, "only the open tool gets its message");
      delete kept;
      p_frame->Destroy();
    });
    end->StartOnce(300);
  }

private:
  wxFrame *p_frame = 0;
  wxPanel *p_panel = 0;
  int p_calls = 0;
  bool p_inHandler = false, p_early = false;
};

wxIMPLEMENT_APP(TestApp);
