#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wxgui/RemoteCheckRow.H"

#include <algorithm>
#include <exception>
#include "comm/JobCatchUp.H"
#include "comm/RCommand.H"
#include "comm/RemoteSteps.H"
#include "dsm/MachinePreferences.H"
#include "tdat/RefMachine.H"
#include "util/BackgroundWork.H"
#include "util/Ecce.H"

using std::string;
using std::vector;

namespace {

wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

class LoginMachine : public RemoteInputCheck::Machine
{
  public:
    explicit LoginMachine(const RCommandLogin& login) : p_login(login) {}

    bool open(string& why) override
    {
      p_conn.reset(p_login.open());
      if (p_conn->isOpen()) return true;
      why = p_conn->commError();
      return false;
    }
    bool put(const vector<string>& files, const string& folder, string& why) override
    {
      vector<const char*> names;
      for (const string& f : files) names.push_back(f.c_str());
      names.push_back(nullptr);
      if (p_conn->shellput(names.data(), folder)) return true;
      why = p_conn->commError();
      return false;
    }
    bool run(const string& script, string& out, int seconds, string& why) override
    {
      RemoteSteps steps;
      const int step = steps.add(script);
      const bool answered = p_conn->execSteps(steps, seconds);
      if (answered) out = steps.text(step);
      else why = p_conn->commError();
      return answered;
    }

  private:
    const RCommandLogin p_login;
    std::unique_ptr<RCommand> p_conn;
};

}

struct RemoteCheckRow::Shared {
  std::atomic<bool> cancelled{false}, done{false};
  string text;                          // written before done
};

RemoteCheckRow::RemoteCheckRow(wxWindow *parent, wxTextCtrl *text, const string& code,
                               const Launchdata& launch,
                               std::function<void(RemoteInputCheck::Job&)> prepare)
  : wxPanel(parent), p_text(text), p_code(code), p_launch(launch), p_prepare(prepare), p_timer(this)
{
  SetName("remote-check");
  for (MachinePreferences *m : MachinePreferences::itemsForCode(code)) {
    RefMachine *r = m->getRegisteredMachine();
    if (r && !r->noRemoteAccess()) p_machines.push_back(r->refname());
  }
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_check = new wxButton(this, wxID_ANY, "");
  row->Add(p_check, 0, wxALIGN_CENTER_VERTICAL);
  if (p_machines.size() > 1) {
    p_choice = new wxChoice(this, wxID_ANY);
    for (const string& m : p_machines) p_choice->Append(U(m));
    const auto at = std::find(p_machines.begin(), p_machines.end(), launch.machine);
    p_choice->SetSelection(at == p_machines.end() ? 0 : at - p_machines.begin());
    p_choice->SetToolTip(_("The machine that checks the input"));
    p_choice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { showName(); });
    row->Add(p_choice, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
  }
  p_cancel = new wxButton(this, wxID_ANY, _("Cancel check"));
  p_cancel->Disable();
  row->Add(p_cancel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
  SetSizer(row);
  showName();
  p_check->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { start(); });
  p_cancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { cancel(); });
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { answered(); });
}

//  The thread ends and tidies up without the window.
RemoteCheckRow::~RemoteCheckRow()
{
  p_timer.Stop();
  if (p_shared) p_shared->cancelled = true;
}

string RemoteCheckRow::machine() const
{
  if (p_machines.empty()) return "";
  return p_machines[p_choice ? std::max(0, p_choice->GetSelection()) : 0];
}

void RemoteCheckRow::showName()
{
  p_check->SetLabel(p_machines.empty()
      ? U("Also check with " + p_code + " on a machine")
      : U("Also check with " + p_code + " on " + machine()));
  p_check->Enable(!p_machines.empty() && !p_shared);
  p_check->SetToolTip(p_machines.empty()
      ? U("No machine with " + p_code + " is set up under Register Machines.")
      : _("Copies the inputs to a temporary folder there, runs the program's own "
          "check and removes the folder. No job is started."));
  p_check->InvalidateBestSize();
  if (GetParent()->GetSizer()) GetParent()->Layout();
  Layout();
}

void RemoteCheckRow::say(const string& text)
{
  const long at = p_before.length();
  p_text->SetValue(p_before + "\n\n" + U(text));
  p_text->ShowPosition(at);
}

void RemoteCheckRow::start()
{
  if (p_shared || p_machines.empty()) return;
  if (p_before.empty()) p_before = p_text->GetValue();
  const string on = machine();
  RCommandLogin login;
  RemoteInputCheck::Job job;
  string why;
  try {
    if (!JobCatchUp::loginForMachine(on, login, why, &p_launch)) {
      say(why);
      return;
    }
    job.machine = on;
    job.code = p_code;
    job.limit = RemoteInputCheck::timeLimit();
    p_prepare(job);
  } catch (const std::exception& e) {
    say(string("The input could not be written: ") + e.what());
    return;
  }

  //  AuthCache is this thread's: the worker gets the stored passwords now.
  RCommand::applyDeferredPassCache();
  auto known = std::make_shared<RCommand::PassCacheDeferral>();
  const string who = login.user.empty() ? string(Ecce::realUser()) : login.user;
  RCommand::prefetchPassCache(*known, "ssh", login.machine, who);
  if (!login.frontend.empty())
    RCommand::prefetchPassCache(*known, "ssh", login.frontend, who);

  auto shared = std::make_shared<Shared>();
  p_shared = shared;
  BackgroundWork::start([shared, job, login, known]() {
    RCommand::deferPassCache(known.get());
    try {
      LoginMachine there(login);
      shared->text = RemoteInputCheck::run(job, there, shared->cancelled);
    } catch (...) {
      shared->text = "The input could not be checked on " + job.machine + ".";
    }
    RCommand::deferPassCache(0);
    shared->done = true;
  });
  say("Checking with " + p_code + " on " + on + "...");
  p_check->Disable();
  if (p_choice) p_choice->Disable();
  p_cancel->Enable();
  p_timer.Start(100);
}

void RemoteCheckRow::cancel()
{
  if (!p_shared) return;
  p_shared->cancelled = true;
  p_cancel->Disable();
  say("Cancelled. The temporary folder on " + machine() + " is being removed.");
}

void RemoteCheckRow::answered()
{
  if (!p_shared || !p_shared->done) return;
  p_timer.Stop();
  RCommand::applyDeferredPassCache();
  if (!p_shared->text.empty())
    say("On " + machine() + ":\n" + p_shared->text);
  else if (p_shared->cancelled)
    say("The check on " + machine() + " was cancelled.");
  p_shared.reset();
  if (p_choice) p_choice->Enable();
  p_cancel->Disable();
  showName();
}
