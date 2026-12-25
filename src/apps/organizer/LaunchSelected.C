#include "wx/wxprec.h"
#include "wxgui/StableFrame.H"
#include "wx/wx.h"
#include "wx/listctrl.h"
#include "wx/gauge.h"

#include <atomic>
#include <future>
#include <memory>
#include <thread>

#include "LaunchSelected.H"
#include "WorkflowSteps.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Session.H"
#include "comm/Launch.H"
#include "comm/RCommand.H"
#include "tdat/AuthCache.H"
#include "util/Ecce.H"
#include "util/JMSMessage.H"
#include "dsm/MachinePreferences.H"
#include "dsm/TaskJob.H"
#include "tdat/RefMachine.H"
#include "dsm/AllocationProfiles.H"
#include "dsm/ResourceDescriptor.H"
#include "wxgui/WindowShot.H"
#include "wxgui/WxJMSMessageDispatch.H"
#include "wxgui/WxJMSSubscriber.H"
#include "wxgui/ewxDialog.H"

using std::string;
using std::vector;

namespace {

wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

//  "0 4:0:00" (days h:m) as "4 h" style text; unset as "-".
string wallText(const string& w)
{
  int d = 0, h = 0, m = 0;
  if (sscanf(w.c_str(), "%d %d:%d", &d, &h, &m) < 3) return w.empty() ? "-" : w;
  h += d*24;
  char buf[32];
  snprintf(buf, sizeof buf, "%d:%02d h", h, m);
  return buf;
}

}

vector<LaunchSelected::Row> LaunchSelected::plan(const vector<TaskJob*>& tasks,
    const LaunchBatch::Target& target)
{
  //  Machines registered since the Organizer started, also by editing the
  //  files, must be found (#588).
  RefMachine::markUpdateUserPrefs();
  MachinePreferences::refresh(true);
  vector<Row> rows;
  for (TaskJob *t : tasks) {
    Row r;
    r.task = t;
    r.plan = LaunchBatch::plan(t, target);
    //  Only in a workflow: elsewhere a script makes such calculations on purpose.
    if (dynamic_cast<Session*>(EDSIFactory::getResource(t->getURL().getParent())))
      r.untouched = WorkflowSteps::untouchedRunType(t);
    rows.push_back(r);
  }
  return rows;
}

bool LaunchSelected::confirm(wxWindow *parent, vector<Row>& rows,
    LaunchBatch::Target& target,
    const std::function<void(const string&)>& openInLauncher, const string& shot)
{
  ewxDialog dlg(parent, wxID_ANY, "Launch Selected", wxDefaultPosition,
                wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

  //  "As set up" keeps each calculation's stored machine; a machine carries
  //  the settings over to it.
  wxBoxSizer *onRow = new wxBoxSizer(wxHORIZONTAL);
  onRow->Add(new wxStaticText(&dlg, wxID_ANY, "Launch on:"), 0,
             wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  wxChoice *machineChoice = new wxChoice(&dlg, wxID_ANY);
  machineChoice->SetToolTip("As set up submits each calculation with the machine "
                            "and settings it stores. A machine submits them all "
                            "there, with settings cut to its limits.");
  machineChoice->Append("As set up");
  vector<string> machines;
  for (int i = 0; i < MachinePreferences::countItems(); i++) {
    MachinePreferences *mp = MachinePreferences::getItemAt(i);
    if (mp && mp->getRegisteredMachine()) {
      machines.push_back(mp->getItemKey());
      machineChoice->Append(U(mp->getItemKey()));
    }
  }
  onRow->Add(machineChoice, 0, wxALIGN_CENTER_VERTICAL);
  wxStaticText *profileLabel = new wxStaticText(&dlg, wxID_ANY, "Profile:");
  wxChoice *profileChoice = new wxChoice(&dlg, wxID_ANY);
  onRow->Add(profileLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 8);
  onRow->Add(profileChoice, 0, wxALIGN_CENTER_VERTICAL);
  top->Add(onRow, 0, wxLEFT | wxRIGHT | wxTOP, 12);

  wxStaticText *headText = new wxStaticText(&dlg, wxID_ANY, "");
  top->Add(headText, 0, wxALL, 12);

  //  A step added to a workflow starts with a run type nobody chose.
  size_t made = 0;
  string madeNames;
  for (const Row& r : rows)
    if (!r.untouched.empty()) {
      made++;
      madeNames += (made > 1 ? ", " : "") + r.plan.name + " (" + r.untouched + ")";
    }
  wxCheckBox *leaveOut = 0;
  if (made > 0) {
    wxStaticText *warn = new wxStaticText(&dlg, wxID_ANY, U(string(
        "Never saved in the Calculation Editor, so the run type is still the one "
        "the step was made with: ") + madeNames + "."));
    warn->Wrap(940);
    top->Add(warn, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    if (made < rows.size()) {
      leaveOut = new wxCheckBox(&dlg, wxID_ANY, made == 1 ? "Leave this step out"
                                                          : "Leave these steps out");
      top->Add(leaveOut, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    }
  }
  auto leftOut = [&](const Row& r) {
    return leaveOut && leaveOut->GetValue() && !r.untouched.empty();
  };

  wxListCtrl *list = new wxListCtrl(&dlg, wxID_ANY, wxDefaultPosition,
                                    wxSize(960, 300), wxLC_REPORT | wxLC_SINGLE_SEL);
  const char *cols[] = {"Calculation", "Machine", "Queue", "Cores", "Wall time",
                        "Changed", "Check"};
  const int widths[] = {150, 80, 70, 55, 75, 420, 80};
  for (int i = 0; i < 7; i++) list->AppendColumn(cols[i], wxLIST_FORMAT_LEFT, widths[i]);
  vector<size_t> order;
  wxButton *go = new wxButton(&dlg, wxID_OK, "Launch");

  auto refill = [&]() {
    size_t ready = 0;
    for (const Row& r : rows) if (r.plan.ready && !leftOut(r)) ready++;
    wxString head;
    if (target.any())
      head.Printf("Submit %zu on %s with the settings below?", ready, U(target.machine));
    else
      head.Printf(ready == 1 ? "Submit %zu calculation with the launch settings it "
                               "already stores?"
                             : "Submit %zu calculations with the launch settings "
                               "they already store?", ready);
    headText->SetLabel(head);
    list->DeleteAllItems();
    //  Ready rows first, skipped ones after, so the batch reads as the list.
    order.clear();
    for (size_t i = 0; i < rows.size(); i++) 
      if (rows[i].plan.ready && !leftOut(rows[i])) order.push_back(i);
    for (size_t i = 0; i < rows.size(); i++) 
      if (!rows[i].plan.ready || leftOut(rows[i])) order.push_back(i);
    for (size_t k = 0; k < order.size(); k++) {
      const LaunchBatch::Plan& p = rows[order[k]].plan;
      long item = list->InsertItem(k, U(p.name));
      list->SetItem(item, 1, U(p.machine.empty() ? "-" : p.machine));
      list->SetItem(item, 2, U(p.queue.empty() ? "-" : p.queue));
      list->SetItem(item, 3, p.procs ? wxString::Format("%lu", p.procs) : wxString("-"));
      list->SetItem(item, 4, U(wallText(p.wall)));
      string changed = p.changes.empty() ? (p.ready && p.retarget && p.notes.empty() ? "none" : "") : p.changes;
      if (!p.notes.empty()) changed += (changed.empty() ? "" : "; ") + p.notes;
      list->SetItem(item, 5, U(changed));
      const bool out = leftOut(rows[order[k]]);
      list->SetItem(item, 6, out ? U("Left out") : p.ready ? U("OK") : U("Skipped: " + p.problem));
      if (!p.ready || out)
        list->SetItemTextColour(item, wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
    }
    go->Enable(ready > 0);
  };

  auto replan = [&]() {
    for (Row& r : rows) r.plan = LaunchBatch::plan(r.task, target);
    refill();
  };

  //  The profile row only shows for a machine with more than one profile.
  auto showProfiles = [&]() {
    vector<string> names = target.any() ? LaunchBatch::profileNames(target.machine)
                                        : vector<string>();
    bool several = names.size() > 1;
    profileChoice->Clear();
    for (const string& n : names) profileChoice->Append(U(n));
    if (several && !profileChoice->SetStringSelection(U(target.profile)))
      profileChoice->SetStringSelection(U(AllocationProfiles::defaultName()));
    profileLabel->Show(several);
    profileChoice->Show(several);
    dlg.Layout();
  };

  {
    int sel = 0;
    for (size_t i = 0; i < machines.size(); i++)
      if (machines[i] == target.machine) sel = (int)i + 1;
    if (target.any() && sel == 0) target = LaunchBatch::Target();
    machineChoice->SetSelection(sel);
  }
  if (target.any()) replan(); else refill();
  showProfiles();

  machineChoice->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) {
    int k = machineChoice->GetSelection();
    target = LaunchBatch::Target();
    if (k > 0) target.machine = machines[k - 1];
    showProfiles();
    replan();
  });
  profileChoice->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) {
    int k = profileChoice->GetSelection();
    target.profile = k >= 0 ? string(profileChoice->GetString(k).ToUTF8()) : string();
    replan();
  });
  if (leaveOut) leaveOut->Bind(wxEVT_CHECKBOX, [&](wxCommandEvent&) { refill(); });
  top->Add(list, 1, wxLEFT | wxRIGHT | wxEXPAND, 12);

  wxButton *openBtn = new wxButton(&dlg, wxID_ANY, "Open in Launcher");
  openBtn->Enable(false);
  top->Add(openBtn, 0, wxALL, 12);
  list->Bind(wxEVT_LIST_ITEM_SELECTED, [&](wxListEvent& e) {
    openBtn->Enable(!rows[order[e.GetIndex()]].plan.ready);
  });
  list->Bind(wxEVT_LIST_ITEM_DESELECTED, [&](wxListEvent&) { openBtn->Enable(false); });
  openBtn->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    long sel = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (sel >= 0 && !rows[order[sel]].plan.ready)
      openInLauncher(rows[order[sel]].plan.url);
  });

  wxStdDialogButtonSizer *buttons = new wxStdDialogButtonSizer();
  go->SetDefault();
  buttons->AddButton(new wxButton(&dlg, wxID_CANCEL, "Cancel"));
  buttons->AddButton(go);
  buttons->Realize();
  top->Add(buttons, 0, wxALL | wxALIGN_RIGHT, 12);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();

  if (!shot.empty()) {
    fprintf(stderr, "ECCE_TEST_ORGANIZER: launch question untouched: %s\n",
            madeNames.c_str());
    if (leaveOut) {
      leaveOut->SetValue(true);
      refill();
      fprintf(stderr, "ECCE_TEST_ORGANIZER: launch question without them: %s\n",
              (const char*)headText->GetLabel().ToUTF8());
      leaveOut->SetValue(false);
      refill();
    }
    dlg.Show();
    for (int i = 0; i < 5; i++) { dlg.Update(); wxTheApp->Yield(true); wxMilliSleep(50); }
    ecceClientShot(&dlg, U(shot));
    dlg.Hide();
    return false;
  }
  if (dlg.ShowModal() != wxID_OK) return false;
  vector<Row> kept;
  for (const Row& r : rows) if (!leftOut(r)) kept.push_back(r);
  rows.swap(kept);
  return true;
}

LaunchSelected::Batch::Batch(wxWindow *parent, const vector<Row>& rows,
    const std::function<void(const vector<Row>&)>& onDone)
  : p_rows(rows), p_onDone(onDone), p_parent(parent), p_frame(0), p_label(0),
    p_gauge(0), p_timer(this), p_next(0), p_n(0), p_total(0), p_cur(0),
    p_stepDone(false), p_stepOk(false), p_stopped(false), p_finished(false),
    p_deferred(false)
{
  for (const Row& r : p_rows) if (r.plan.ready) p_total++;
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { tick(); });
}

LaunchSelected::Batch::~Batch()
{
  p_timer.Stop();
  if (p_worker.joinable()) stepJoined();
  if (p_deferred) {
    WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
    if (s) s->deferMessages(false);
  }
  if (p_frame) p_frame->Destroy();
}

void LaunchSelected::Batch::start()
{
  //  Broker messages wait until the steps are done, as in the Launcher.
  WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
  if (s) { s->deferMessages(true); p_deferred = true; }
  //  A step hands AuthCache to eccejobmaster; the cache is the GUI thread's.
  Launch::authPipeData = []() {
    if (wxThread::IsMain()) {
      RCommand::applyDeferredPassCache();
      return AuthCache::getCache().pipeData();
    }
    std::promise<string> data;
    wxTheApp->CallAfter([&data]() {
      RCommand::applyDeferredPassCache();
      data.set_value(AuthCache::getCache().pipeData());
    });
    return data.get_future().get();
  };
  Launch::authDataForUrl = [](const string& url) {
    if (wxThread::IsMain()) {
      RCommand::applyDeferredPassCache();
      return AuthCache::getCache().pipeDataFor(vector<string>(1, url));
    }
    std::promise<string> data;
    wxTheApp->CallAfter([url, &data]() {
      RCommand::applyDeferredPassCache();
      data.set_value(AuthCache::getCache().pipeDataFor(vector<string>(1, url)));
    });
    return data.get_future().get();
  };
  if (p_parent) {
    //  Not modal: the Organizer stays usable. No close box; Stop is the way out.
    p_frame = new StableFrame(p_parent, wxID_ANY, "Launch Selected", wxDefaultPosition,
                          wxDefaultSize, wxCAPTION | wxFRAME_FLOAT_ON_PARENT |
                          wxFRAME_NO_TASKBAR);
    wxPanel *panel = new wxPanel(p_frame);
    wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
    p_label = new wxStaticText(panel, wxID_ANY, "Starting...", wxDefaultPosition,
                               wxSize(380, -1), wxST_ELLIPSIZE_END);
    top->Add(p_label, 0, wxALL | wxEXPAND, 12);
    p_gauge = new wxGauge(panel, wxID_ANY, (int)p_total, wxDefaultPosition,
                          wxSize(380, -1));
    top->Add(p_gauge, 0, wxLEFT | wxRIGHT | wxEXPAND, 12);
    wxButton *stopBtn = new wxButton(panel, wxID_ANY, "Stop");
    stopBtn->SetToolTip("Finish the calculation being submitted, then submit no more");
    top->Add(stopBtn, 0, wxALL | wxALIGN_RIGHT, 12);
    stopBtn->Bind(wxEVT_BUTTON, [this, stopBtn](wxCommandEvent&) {
      stopBtn->Enable(false);
      stop();
    });
    panel->SetSizerAndFit(top);
    wxBoxSizer *fs = new wxBoxSizer(wxVERTICAL);
    fs->Add(panel, 1, wxEXPAND);
    p_frame->SetSizerAndFit(fs);
    p_frame->CentreOnParent();
    p_frame->Show();
    p_timer.Start(30);
  }
}

void LaunchSelected::Batch::stop() { p_stopped = true; }

void LaunchSelected::Batch::showProgress()
{
  if (!p_frame || !p_cur) return;
  string msg = "Submitting " + std::to_string(p_n) + " of " +
               std::to_string(p_total) + " \xE2\x80\x93 " + p_cur->plan.name;
  p_label->SetLabel(U(msg));
  p_gauge->SetValue((int)p_n - 1);
}

//  Take the next ready row up to the point where its first step can run.
bool LaunchSelected::Batch::nextRow()
{
  while (!p_stopped && p_next < p_rows.size()) {
    Row& r = p_rows[p_next++];
    if (!r.plan.ready) continue;
    p_n++;
    r.attempted = true;
    p_cur = &r;
    showProgress();
    if (!LaunchBatch::storeTarget(r.task, r.plan)) {
      r.outcome = "Unable to save launch settings for " + r.plan.name;
      LaunchBatch::recordFailure(r.task, r.outcome);
      rowEnded();
      continue;
    }
    p_job.reset(new LaunchBatch::Job(r.task, &p_hostChecks));
    string error;
    //  The logins this launch can make, as RCommand keys them.
    p_passKeys.clear();
    std::unique_ptr<RefMachine> rm(RefMachine::refLookup(r.plan.data.machine));  // refLookup allocates
    const string who = r.plan.data.user.empty() ? string(Ecce::realUser())
                                                : r.plan.data.user;
    for (const string& shell : {string("ssh"), r.plan.data.remoteShell})
      for (const string& host : {r.plan.data.machine, rm ? rm->fullname() : string(),
                                 rm ? rm->frontendMachine() : string()})
        if (!shell.empty() && !host.empty()) p_passKeys.push_back({shell, host, who});
    if (!p_job->begin(error)) {
      r.outcome = error;
      LaunchBatch::recordFailure(r.task, error);
      p_job.reset();
      rowEnded();
      continue;
    }
    return true;
  }
  return false;
}

//  An ecce-launch waiting for this batch, or behind it, gives up only when
//  nothing happens; no reply_id, so that every one of them hears it.
static void sayWorking()
{
  WxJMSMessageDispatch *app = dynamic_cast<WxJMSMessageDispatch*>(wxTheApp);
  if (!app) return;
  std::unique_ptr<JMSMessage> msg(app->newMessage());
  msg->addProperty("kind", "working");
  app->publish("ecce_launch_reply", *msg);
}

void LaunchSelected::Batch::endRow(bool ok)
{
  Row& r = *p_cur;
  if (ok) {
    r.submitted = r.task->getState() <= ResourceDescriptor::STATE_COMPLETED;
    const string note = p_job->settingsNote();
    if (r.submitted && !note.empty()) {
      r.outcome = note + (r.outcome.empty() ? "" : "\n" + r.outcome);
      r.plan.notes += (r.plan.notes.empty() ? "" : "; ") + note;    // ecce-launch prints these
    }
    if (!r.submitted && r.outcome.empty()) r.outcome = "the queue did not accept the job";
    if (r.submitted) LaunchBatch::clearFailure(r.task);
    else LaunchBatch::recordFailure(r.task, r.outcome);
  } else if (r.outcome.empty()) {
    r.outcome = "launch failed";
    LaunchBatch::recordFailure(r.task, r.outcome);
  }
  p_job.reset();
  rowEnded();
}

void LaunchSelected::Batch::rowEnded()
{
  const Row& r = *p_cur;
  p_cur = 0;
  if (p_onRow) p_onRow(&r - &p_rows[0], r);
}

void LaunchSelected::Batch::finish()
{
  p_finished = true;
  p_timer.Stop();
  if (p_frame) { p_frame->Destroy(); p_frame = 0; }
  if (p_deferred) {
    WxJMSSubscriber *s = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
    if (s) s->deferMessages(false);
    p_deferred = false;
  }
  if (p_onDone) p_onDone(p_rows);
}

bool LaunchSelected::Batch::tick()
{
  if (p_finished) return true;
  if (p_worker.joinable()) {
    if (!p_stepDone) return false;
    stepJoined();
    sayWorking();
    Row& r = *p_cur;
    if (!p_stepOk) {
      r.outcome = p_job->message();
      LaunchBatch::recordFailure(r.task, r.outcome);
      endRow(false);
      return false;
    }
    //  A launch check only warns: the batch goes on, the text is kept.
    string w = p_job->takeWarning();
    if (!w.empty()) r.outcome = w.substr(0, w.find("\nECCE-ORIGINAL-MESSAGE\n"));
    if (p_job->done()) endRow(true);
    return false;
  }
  if (!p_cur && !nextRow()) { finish(); return true; }
  if (p_cur && p_job && p_job->done()) { endRow(true); return false; }
  if (p_cur && p_job) startStep();
  return false;
}

//  AuthCache has no lock and publishes over JMS: the step's logins get the
//  stored passwords now and what they learn is applied here after the step.
void LaunchSelected::Batch::startStep()
{
  RCommand::applyDeferredPassCache();
  auto known = std::make_shared<RCommand::PassCacheDeferral>();
  for (const vector<string>& k : p_passKeys)
    RCommand::prefetchPassCache(*known, k[0], k[1], k[2]);
  p_stepDone = false;
  p_worker = std::thread([this, known]() {
    RCommand::deferPassCache(known.get());
    p_stepOk = p_job->step();
    RCommand::deferPassCache(0);
    p_stepDone = true;
  });
}

void LaunchSelected::Batch::stepJoined()
{
  p_worker.join();
  RCommand::applyDeferredPassCache();
}

void LaunchSelected::run(vector<Row>& rows,
                         const std::function<void(size_t, const Row&)>& rowDone,
                         const std::function<bool()>& cancelled)
{
  Batch batch(0, rows, std::function<void(const vector<Row>&)>());
  batch.onRow(rowDone);
  batch.start();
  while (true) {
    if (cancelled && cancelled()) batch.stop();
    if (batch.tick()) break;
    wxTheApp->Yield(true);
    wxMilliSleep(20);
  }
  rows = batch.rows();
}

string LaunchSelected::report(const vector<Row>& rows)
{
  string s;
  for (const Row& r : rows) {
    s += r.plan.name + ": ";
    if (!r.plan.ready) s += "skipped: " + r.plan.problem;
    else if (!r.attempted) s += "not attempted";
    else if (r.submitted) s += "submitted" + (r.outcome.empty() ? string() : ": " + r.outcome);
    else s += "failed: " + r.outcome;
    if (r.plan.ready && !r.plan.changes.empty()) s += " [" + r.plan.changes + "]";
    s += "\n";
  }
  return s;
}

string LaunchSelected::headline(const vector<Row>& rows)
{
  size_t ok = 0, bad = 0, notRun = 0, skipped = 0;
  for (const Row& r : rows) {
    if (!r.plan.ready) skipped++;
    else if (r.submitted) ok++;
    else if (r.attempted) bad++;
    else notRun++;
  }
  string s = std::to_string(ok) + " submitted, " + std::to_string(bad) + " failed";
  if (notRun) s += ", " + std::to_string(notRun) + " not run";
  if (skipped) s += ", " + std::to_string(skipped) + " skipped";
  return s + ".";
}

void LaunchSelected::showResults(wxWindow *parent, const vector<Row>& rows)
{
  ewxDialog dlg(parent, wxID_ANY, "Launch Selected", wxDefaultPosition,
                wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY, U(headline(rows))), 0, wxALL, 12);
  wxListCtrl *list = new wxListCtrl(&dlg, wxID_ANY, wxDefaultPosition,
                                    wxSize(640, 280), wxLC_REPORT);
  list->AppendColumn("Calculation", wxLIST_FORMAT_LEFT, 220);
  list->AppendColumn("Result", wxLIST_FORMAT_LEFT, 90);
  list->AppendColumn("Details", wxLIST_FORMAT_LEFT, 300);
  long i = 0;
  for (const Row& r : rows) {
    long item = list->InsertItem(i++, U(r.plan.name));
    list->SetItem(item, 1, !r.plan.ready ? "Skipped" : r.submitted ? "Submitted"
                  : r.attempted ? "Failed" : "Not run");
    list->SetItem(item, 2, U(r.plan.ready ? r.outcome : r.plan.problem));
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
