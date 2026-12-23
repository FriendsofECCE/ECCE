#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wx/progdlg.h"
#include "wx/weakref.h"

#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

#include "comm/RCommand.H"
#include "util/Ecce.H"
#include "wxgui/RemoteWait.H"
#include "wxgui/WxJMSSubscriber.H"

using std::string;

namespace {
wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }
}

RemoteWait::DeferMessages::DeferMessages()
{
  if (WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp)) s->deferMessages(true);
}

RemoteWait::DeferMessages::~DeferMessages()
{
  if (WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp)) s->deferMessages(false);
}

namespace {
// The wait's own dialog. A quit handled during the wait deletes the window
// and its child dialogs, so the dialog is only ours while it still exists.
struct WaitDialog {
  wxWeakRef<wxProgressDialog> dialog;
  bool made = false;
  ~WaitDialog() { if (dialog) delete dialog.get(); }
  void make(const wxString& msg, wxWindow *parent) {
    dialog = new wxProgressDialog("ECCE", msg, 100, parent,
                                  wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_SMOOTH);
    made = true;
  }
};

// Keeps the GUI answering until done() holds; false on Cancel or when the
// window went away.
bool pumpUntil(wxWindow *parent, wxProgressDialog *pd, const wxString& msg,
               const std::function<bool()>& done)
{
  wxWindowDisabler off(pd);
  WaitDialog own;
  wxWeakRef<wxWindow> window(parent);
  const auto t0 = std::chrono::steady_clock::now();
  while (!done()) {
    const bool gone = parent && !window;
    if (!gone && !pd && !own.made &&
        std::chrono::steady_clock::now() - t0 > std::chrono::seconds(1))
      own.make(msg, parent);
    wxProgressDialog *d = gone ? 0 : pd ? pd : own.dialog.get();
    if (gone || (d && !d->Pulse(msg))) return false;
    wxTheApp->Yield(true);
    wxMilliSleep(50);
  }
  return true;
}
}

bool RemoteWait::runRemote(wxWindow *parent, wxProgressDialog *pd,
                                  const string& what,
                                  const std::function<bool()>& work, bool& result)
{
  struct State {
    std::mutex mu;
    bool done = false, ok = false;
  };
  auto st = std::make_shared<State>();
  //  Nothing for AuthCache to look up here; anything it would learn waits.
  std::thread([st, work]() {
    RCommand::PassCacheDeferral none;
    RCommand::deferPassCache(&none);
    bool ok = work();
    RCommand::deferPassCache(0);
    std::lock_guard<std::mutex> lock(st->mu);
    st->ok = ok;
    st->done = true;
  }).detach();
  const bool finished = pumpUntil(parent, pd, U(what), [st]() {
    std::lock_guard<std::mutex> lock(st->mu);
    return st->done;
  });
  std::lock_guard<std::mutex> lock(st->mu);
  if (st->done) RCommand::applyDeferredPassCache();
  if (!finished && !st->done) return false;
  result = st->ok;
  return true;
}

bool RemoteWait::openLogin(wxWindow *parent, wxProgressDialog *pd,
                                  const RCommandLogin& login, RCommand*& conn,
                                  string& why, bool *cancelled)
{
  struct State {
    std::mutex mu;
    bool done = false, abandoned = false;
    RCommand *conn = 0;
  };
  auto st = std::make_shared<State>();
  conn = 0;
  if (cancelled) *cancelled = false;
  //  AuthCache is this thread's: the worker gets the stored passwords now,
  //  and what it learns is applied here once it is done (or at the next login).
  RCommand::applyDeferredPassCache();
  auto known = std::make_shared<RCommand::PassCacheDeferral>();
  const string who = login.user.empty() ? string(Ecce::realUser()) : login.user;
  RCommand::prefetchPassCache(*known, "ssh", login.machine, who);
  if (!login.frontend.empty())
    RCommand::prefetchPassCache(*known, "ssh", login.frontend, who);
  //  Detached: a Cancel must not wait for a connect that may never return.
  std::thread([st, login, known]() {
    RCommand::deferPassCache(known.get());
    RCommand *c = login.open();
    RCommand::deferPassCache(0);
    std::lock_guard<std::mutex> lock(st->mu);
    if (st->abandoned) delete c;
    else st->conn = c;
    st->done = true;
  }).detach();

  const wxString msg = U("Connecting to " + login.machine + "...");
  wxWindowDisabler off(pd);
  WaitDialog own;
  wxWeakRef<wxWindow> window(parent);
  const auto t0 = std::chrono::steady_clock::now();
  for (;;) {
    {
      std::lock_guard<std::mutex> lock(st->mu);
      if (st->done) break;
    }
    const bool gone = parent && !window;
    if (!gone && !pd && !own.made &&
        std::chrono::steady_clock::now() - t0 > std::chrono::seconds(1))
      own.make(msg, parent);
    wxProgressDialog *d = gone ? 0 : pd ? pd : own.dialog.get();
    if (gone || (d && !d->Pulse(msg))) {
      std::lock_guard<std::mutex> lock(st->mu);
      if (!st->done) {
        st->abandoned = true;
        why = "Cancelled while connecting to " + login.machine;
        if (cancelled) *cancelled = true;
        return false;
      }
      break;
    }
    wxTheApp->Yield(true);
    wxMilliSleep(50);
  }
  RCommand::applyDeferredPassCache();
  conn = st->conn;
  if (!conn) { why = "Unable to connect to " + login.machine; return false; }
  if (!conn->isOpen()) {
    why = conn->commError();
    delete conn;
    conn = 0;
    return false;
  }
  return true;
}

RunMgmt::LoginFn RemoteWait::loginFn(wxWindow *parent)
{
  const wxWeakRef<wxWindow> window(parent);
  return [window](const RCommandLogin& l, RCommand*& c, string& why) {
    if (!window) { why = "Cancelled"; return false; }
    return openLogin(window.get(), 0, l, c, why);
  };
}

RunMgmt::RemoteFn RemoteWait::remoteFn(wxWindow *parent)
{
  const wxWeakRef<wxWindow> window(parent);
  return [window](const string& what, const std::function<bool()>& work, bool& result) {
    return window && runRemote(window.get(), 0, what, work, result);
  };
}
