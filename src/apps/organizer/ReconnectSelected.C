#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wx/listctrl.h"
#include "wx/progdlg.h"
#include "wx/weakref.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>

#include "ReconnectSelected.H"
#include "comm/RCommand.H"
#include "dsm/TaskJob.H"
#include "util/BackgroundWork.H"
#include "util/Ecce.H"
#include "wxgui/WindowShot.H"
#include "wxgui/WxJMSSubscriber.H"
#include "wxgui/ewxDialog.H"

using std::string;
using std::vector;

namespace {
wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

// `parent` as it was before events were handled; 0 is never gone.
bool gone(wxWindow *parent, const wxWeakRef<wxWindow>& now)
{
  return parent && (!now || now->IsBeingDeleted());
}
}

vector<ReconnectSelected::Row> ReconnectSelected::plan(const vector<TaskJob*>& tasks)
{
  vector<Row> rows;
  for (TaskJob *t : tasks) {
    Row r;
    r.task = t;
    r.plan = JobCatchUp::plan(t);
    rows.push_back(r);
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    if (a.eligible() != b.eligible()) return a.eligible();
    return a.eligible() && a.plan.machine < b.plan.machine;
  });
  return rows;
}

bool ReconnectSelected::confirm(wxWindow *parent, vector<Row>& rows, const string& shot)
{
  size_t ready = 0;
  for (const Row& r : rows) if (r.eligible()) ready++;

  ewxDialog dlg(parent, wxID_ANY, "Reconnect Selected", wxDefaultPosition,
                wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxString head;
  head.Printf(ready == 1 ? "Reconnect %zu calculation to its job?"
                         : "Reconnect %zu calculations to their jobs?", ready);
  top->Add(new wxStaticText(&dlg, wxID_ANY, head), 0, wxALL, 12);

  wxListCtrl *list = new wxListCtrl(&dlg, wxID_ANY, wxDefaultPosition,
                                    wxSize(700, 300), wxLC_REPORT | wxLC_SINGLE_SEL);
  const char *cols[] = {"Calculation", "Machine", "State", "Check"};
  const int widths[] = {200, 110, 130, 240};
  for (int i = 0; i < 4; i++) list->AppendColumn(cols[i], wxLIST_FORMAT_LEFT, widths[i]);
  for (size_t k = 0; k < rows.size(); k++) {
    const JobCatchUp::Plan& p = rows[k].plan;
    long item = list->InsertItem(k, U(p.name));
    list->SetItem(item, 1, U(p.machine.empty() ? "-" : p.machine));
    list->SetItem(item, 2, U(p.state));
    list->SetItem(item, 3, rows[k].eligible() ? U("OK") : U("Skipped: " + p.problem));
    if (!rows[k].eligible())
      list->SetItemTextColour(item, wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
  }
  top->Add(list, 1, wxLEFT | wxRIGHT | wxEXPAND, 12);

  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  wxButton *go = new wxButton(&dlg, wxID_OK, "Reconnect");
  go->Enable(ready > 0);
  go->SetDefault();
  buttons->AddButton(new wxButton(&dlg, wxID_CANCEL, "Cancel"));
  buttons->AddButton(go);
  buttons->Realize();
  top->Add(buttons, 0, wxALL | wxALIGN_RIGHT, 12);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();

  if (!shot.empty()) {
    dlg.Show();
    for (int i = 0; i < 5; i++) { dlg.Update(); wxTheApp->Yield(true); wxMilliSleep(50); }
    ecceClientShot(&dlg, U(shot));
    dlg.Hide();
    return false;
  }
  return dlg.ShowModal() == wxID_OK;
}

void ReconnectSelected::run(wxWindow *parent, vector<Row>& rows, bool progress,
                            const std::function<bool(Row&, wxProgressDialog*)>& one)
{
  size_t total = 0, n = 0;
  for (const Row& r : rows) if (r.eligible()) total++;

  DeferMessages defer;
  //  Both can be gone after any handling of events.
  wxWeakRef<wxWindow> window(parent);
  wxWeakRef<wxProgressDialog> pd;
  if (progress)
    pd = new wxProgressDialog("Reconnect Selected", "Starting...", (int)total,
                              parent, wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_SMOOTH);
  for (Row& r : rows) {
    if (!r.eligible()) continue;
    n++;
    if (pd) {
      string msg = "Reconnecting " + std::to_string(n) + " of " +
                   std::to_string(total) + " \xE2\x80\x93 " + r.plan.name;
      const bool on = pd->Update((int)n - 1, U(msg));
      if (gone(parent, window)) return;
      if (!on) break;
    }
    r.attempted = true;
    r.ok = one(r, pd.get());
    if (gone(parent, window)) return;
    if (pd && pd->WasCancelled()) break;
  }
  if (pd) pd->Update((int)total);
  if (pd) delete pd.get();
}

ReconnectSelected::DeferMessages::DeferMessages()
{
  if (WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp)) s->deferMessages(true);
}

ReconnectSelected::DeferMessages::~DeferMessages()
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
    if (gone(parent, window)) return false;
    if (!pd && !own.made &&
        std::chrono::steady_clock::now() - t0 > std::chrono::seconds(1))
      own.make(msg, parent);
    wxProgressDialog *d = pd ? pd : own.dialog.get();
    if (d && !d->Pulse(msg)) return false;
    wxTheApp->Yield(true);
    wxMilliSleep(50);
  }
  return !gone(parent, window);
}
}

// Inside a catch: what was thrown, in words.
static string thrownText()
{
  string text;
  try { throw; }
  catch (std::exception& e) { text = e.what(); }
  catch (...) {}
  return "Unexpected error" + (text.empty() ? string() : ": " + text);
}

bool ReconnectSelected::runRemote(wxWindow *parent, wxProgressDialog *pd,
                                  const string& what,
                                  const std::function<bool()>& work, bool& result,
                                  string *problem)
{
  struct State {
    std::mutex mu;
    bool done = false, ok = false;
    string problem;
  };
  auto st = std::make_shared<State>();
  //  Made here, as it copies AuthCache; nothing is looked up for this work,
  //  and anything it learns waits.
  auto none = std::make_shared<RCommand::PassCacheDeferral>();
  BackgroundWork::start([st, work, none]() {
    RCommand::deferPassCache(none.get());
    //  A throw must still end the wait.
    bool ok = false;
    string thrown;
    try { ok = work(); } catch (...) { thrown = thrownText(); }
    RCommand::deferPassCache(0);
    std::lock_guard<std::mutex> lock(st->mu);
    st->ok = ok;
    st->problem = thrown;
    st->done = true;
  });
  wxWeakRef<wxWindow> window(parent);
  pumpUntil(parent, pd, U(what), [st]() {
    std::lock_guard<std::mutex> lock(st->mu);
    return st->done;
  });
  std::lock_guard<std::mutex> lock(st->mu);
  if (st->done) RCommand::applyDeferredPassCache();
  if (!st->done || gone(parent, window)) return false;
  result = st->ok;
  if (problem) *problem = st->problem;
  return true;
}

bool ReconnectSelected::openLogin(wxWindow *parent, wxProgressDialog *pd,
                                  const RCommandLogin& login, RCommand*& conn,
                                  string& why, bool *cancelled)
{
  struct State {
    std::mutex mu;
    bool done = false, abandoned = false;
    RCommand *conn = 0;
    string problem;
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
  BackgroundWork::start([st, login, known]() {
    RCommand::deferPassCache(known.get());
    RCommand *c = 0;
    string thrown;
    try { c = login.open(); } catch (...) { thrown = thrownText(); }
    RCommand::deferPassCache(0);
    std::lock_guard<std::mutex> lock(st->mu);
    st->problem = thrown;
    if (st->abandoned) delete c;
    else st->conn = c;
    st->done = true;
  });

  wxWeakRef<wxWindow> window(parent);
  pumpUntil(parent, pd, U("Connecting to " + login.machine + "..."), [st]() {
    std::lock_guard<std::mutex> lock(st->mu);
    return st->done;
  });
  std::lock_guard<std::mutex> lock(st->mu);
  if (st->done) RCommand::applyDeferredPassCache();
  if (!st->done || gone(parent, window)) {
    st->abandoned = true;
    //  Logging out can take seconds, too long for this thread.
    if (RCommand *late = st->conn) BackgroundWork::start([late]() { delete late; });
    why = "Cancelled while connecting to " + login.machine;
    if (cancelled) *cancelled = true;
    return false;
  }
  conn = st->conn;
  if (!conn) {
    why = "Unable to connect to " + login.machine +
          (st->problem.empty() ? string() : ": " + st->problem);
    return false;
  }
  if (!conn->isOpen()) {
    why = conn->commError();
    delete conn;
    conn = 0;
    return false;
  }
  return true;
}

void ReconnectSelected::Wait::check() const
{
  if (!p_window || p_window->IsBeingDeleted()) throw WindowGone();
}

bool ReconnectSelected::Wait::run(const std::function<void()>& action)
{
  try {
    check();
    action();
    check();
  } catch (const WindowGone&) {
    return false;
  }
  return true;
}

JobCatchUp::LoginFn ReconnectSelected::Wait::login(wxProgressDialog *pd,
                                                   bool *cancelled)
{
  return [this, pd, cancelled](const RCommandLogin& l, RCommand*& c, string& why) {
    check();
    const bool ok = openLogin(p_window.get(), pd, l, c, why, cancelled);
    check();
    return ok;
  };
}

JobCatchUp::RemoteFn ReconnectSelected::Wait::remote(wxProgressDialog *pd)
{
  return [this, pd](const string& what, const std::function<bool()>& work, bool& result) {
    check();
    const bool ended = runRemote(p_window.get(), pd, what, work, result, &problem);
    check();
    return ended;
  };
}

bool ReconnectSelected::cancelWait()
{
  for (wxWindow *w : wxTopLevelWindows) {
    if (!w->IsKindOf(wxCLASSINFO(wxGenericProgressDialog)) || !w->IsShown() ||
        w->IsBeingDeleted())
      continue;
    wxCommandEvent press(wxEVT_BUTTON, wxID_CANCEL);
    press.SetEventObject(w);
    return w->GetEventHandler()->ProcessEvent(press);
  }
  return false;
}

string ReconnectSelected::listing(const vector<Row>& rows)
{
  string s;
  for (const Row& r : rows)
    s += r.plan.name + "|" + r.plan.machine + "|" + r.plan.state + "|" +
         (r.eligible() ? string("ok") : r.plan.problem) + "\n";
  return s;
}

string ReconnectSelected::report(const vector<Row>& rows)
{
  string s;
  for (const Row& r : rows) {
    s += r.plan.name + ": ";
    if (!r.eligible()) s += "skipped: " + r.plan.problem;
    else if (!r.attempted) s += "not attempted";
    else if (r.ok) {
      // What ECCE could not tell stands after the first sentence.
      const size_t note = r.outcome.find(". ");
      s += "reconnected";
      if (note != string::npos) s += r.outcome.substr(note);
    }
    else s += "failed: " + r.outcome;
    s += "\n";
  }
  return s;
}

void ReconnectSelected::showResults(wxWindow *parent, const vector<Row>& rows)
{
  size_t ok = 0, bad = 0;
  for (const Row& r : rows) {
    if (r.attempted && r.ok) ok++;
    else if (r.attempted) bad++;
  }
  ewxDialog dlg(parent, wxID_ANY, "Reconnect Selected", wxDefaultPosition,
                wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
           wxString::Format("%zu reconnected, %zu failed.", ok, bad)), 0, wxALL, 12);
  wxListCtrl *list = new wxListCtrl(&dlg, wxID_ANY, wxDefaultPosition,
                                    wxSize(640, 280), wxLC_REPORT);
  list->AppendColumn("Calculation", wxLIST_FORMAT_LEFT, 220);
  list->AppendColumn("Result", wxLIST_FORMAT_LEFT, 100);
  list->AppendColumn("Details", wxLIST_FORMAT_LEFT, 300);
  long i = 0;
  for (const Row& r : rows) {
    long item = list->InsertItem(i++, U(r.plan.name));
    list->SetItem(item, 1, !r.eligible() ? "Skipped" : r.ok ? "Reconnected"
                  : r.attempted ? "Failed" : "Not run");
    list->SetItem(item, 2, U(r.eligible() ? r.outcome : r.plan.problem));
  }
  top->Add(list, 1, wxLEFT | wxRIGHT | wxEXPAND, 12);
  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  wxButton *close = new wxButton(&dlg, wxID_OK, "Close");
  close->SetDefault();
  buttons->AddButton(close);
  buttons->Realize();
  top->Add(buttons, 0, wxALL | wxALIGN_RIGHT, 12);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  dlg.ShowModal();
}
