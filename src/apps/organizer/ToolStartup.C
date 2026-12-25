/**
 * @file
 *
 * Feedback while a tool starts (#1071), see ToolStartup.H.
 */
#include <algorithm>
#include <cstdlib>

#include "wx/app.h"
#include "wxgui/StableFrame.H"
#include "wx/button.h"
#include "wx/cursor.h"
#include "wx/frame.h"
#include "wx/gauge.h"
#include "wx/sizer.h"
#include "wx/stattext.h"
#include "wx/utils.h"

#include "wxgui/WindowShot.H"

#include "ToolStartup.H"

namespace {

const long SHOW_AFTER = 1500;    // ms until the small window
const long GIVE_UP_AFTER = 30000;
// A tool of this program opens in the event loop, which then draws nothing
// and gets no notices: time in which no tick came is not the tool's silence.
const long LONGEST_TICK = 500;

// ECCE_TEST_TOOL_DELAY=<ms>: up() is held back that long since begin(),
// so a test can see the slow-start window with any tool.
long testDelay()
{
  const char *d = getenv("ECCE_TEST_TOOL_DELAY");
  return d ? atol(d) : 0;
}

string calcName(string url)
{
  while (!url.empty() && url.back() == '/') url.pop_back();
  size_t slash = url.rfind('/');
  return slash == string::npos ? url : url.substr(slash + 1);
}

string normal(string url)
{
  if (!url.empty() && url.back() != '/') url += '/';
  return url;
}

}


ToolStartup::ToolStartup(wxWindow *parent,
                         std::function<void(const string&)> setStatus)
  : p_parent(parent), p_setStatus(setStatus)
{
  p_timer.SetOwner(this);
  Bind(wxEVT_TIMER, &ToolStartup::tick, this);
}


ToolStartup::~ToolStartup()
{
  p_timer.Stop();
  setBusy(false);
  if (p_frame) p_frame->Destroy();
}


void ToolStartup::setBusy(bool on)
{
  if (on == p_busy) return;
  p_busy = on;
  if (on) wxBeginBusyCursor(); else wxEndBusyCursor();
}


int ToolStartup::starting() const
{
  int n = 0;
  for (const Entry& e : p_entries) if (!e.timedOut) n++;
  return n;
}


bool ToolStartup::begin(const string& app, const string& label,
                        const string& url, bool forceNew)
{
  string key = normal(url);
  if (!forceNew)
    for (size_t i = 0; i < p_entries.size(); i++) {
      Entry& e = p_entries[i];
      if (e.app != app || e.url != key) continue;
      if (!e.timedOut) {
        e.askedAgain = true;
        refresh();
        return false;
      }
      // Replaced by this request: left in, it would take the new one's up
      // notice, and the new one would then be reported as not started.
      p_entries.erase(p_entries.begin() + i);
      break;
    }

  Entry e{app, label, key, calcName(url), wxGetLocalTimeMillis().GetValue(),
          false, false, false};
  p_entries.push_back(e);
  p_launches++;
  setBusy(true);
  refresh();
  if (!p_entries.empty() && !p_timer.IsRunning()) {
    p_lastTick = wxGetLocalTimeMillis().GetValue();
    p_timer.Start(100);
  }
  return true;
}


int ToolStartup::find(const string& app, const string& key) const
{
  int hit = -1;
  for (size_t i = 0; i < p_entries.size(); i++) {
    if (p_entries[i].app != app) continue;
    if (p_entries[i].url == key) return (int)i;
    if (hit < 0) hit = (int)i;
  }
  return hit;
}


void ToolStartup::sign(const string& app, const string& url, bool alive)
{
  const int i = find(app, normal(url));
  if (i < 0) return;
  Entry& e = p_entries[i];
  if (!alive) {
    if (e.timedOut) return;
    giveUp(e);
  } else {
    e.quiet = 0;
    if (!e.timedOut) return;
    e.timedOut = false;
    e.slow = true;
    setBusy(true);
  }
  refresh();
}


void ToolStartup::giveUp(Entry& e)
{
  e.timedOut = true;
  e.hushed = false;
  p_last = "timed out";
  if (starting() == 0) setBusy(false);
}


void ToolStartup::up(const string& app, const string& url)
{
  const int hit = find(app, normal(url));
  if (hit < 0) return;
  long held = testDelay() -
              (wxGetLocalTimeMillis().GetValue() - p_entries[hit].started);
  if (held > 0) { p_entries[hit].deferred = true; return; }
  finish(hit);
}


void ToolStartup::finish(size_t i)
{
  p_entries.erase(p_entries.begin() + i);
  p_last = "up";
  if (starting() == 0) setBusy(false);
  if (p_entries.empty()) p_timer.Stop();
  refresh();
}


void ToolStartup::tick(wxTimerEvent&)
{
  long now = wxGetLocalTimeMillis().GetValue();
  for (size_t i = 0; i < p_entries.size(); i++)
    if (p_entries[i].deferred && now - p_entries[i].started >= testDelay()) {
      finish(i);
      return;
    }
  const long passed = std::min(now - p_lastTick, LONGEST_TICK);
  p_lastTick = now;
  bool changed = false;
  for (Entry& e : p_entries) {
    if (e.timedOut) continue;
    if (!e.deferred) e.quiet += passed;
    if (e.quiet >= GIVE_UP_AFTER) {
      giveUp(e);
      changed = true;
    } else if (!e.slow && now - e.started >= GIVE_UP_AFTER) {
      e.slow = true;
      changed = true;
    }
  }
  if (changed) refresh();
  else if (p_frame && p_frame->IsShown()) { if (p_gauge->IsShown()) p_gauge->Pulse(); }
  else if (starting() > 0)
    for (const Entry& e : p_entries)
      if (!e.timedOut && !e.hushed && now - e.started >= SHOW_AFTER) {
        refresh();
        break;
      }
}


// Status line and small window follow the entries: the newest tool that is
// still starting, else the newest that gave up, else nothing.
void ToolStartup::refresh()
{
  const Entry *cur = 0;
  for (const Entry& e : p_entries) if (!e.timedOut) cur = &e;
  const Entry *dead = 0;
  for (const Entry& e : p_entries) if (e.timedOut) dead = &e;

  string status;
  const string what = !cur ? "" : cur->label +
                      (cur->calc.empty() ? "" : " for " + cur->calc);
  if (cur && cur->askedAgain)
    status = "The " + what + " is already opening, so this second request "
             "is not needed.";
  else if (cur && cur->slow)
    status = "The " + what + " is still starting\xE2\x80\xA6";
  else if (cur)
    status = "Opening the " + what + "\xE2\x80\xA6";
  else if (dead)
    status = "The " + dead->label + " has not started.";
  p_status = status;
  // The status line draws at once by running the event loop: the tool's up
  // notice can arrive in there, remove the entries cur and dead point to and
  // refresh by itself. This call is then out of date.
  const int serial = ++p_refreshes;
  p_setStatus(status);
  if (serial != p_refreshes) return;

  long now = wxGetLocalTimeMillis().GetValue();
  if (cur && !cur->hushed && now - cur->started >= SHOW_AFTER) {
    showWindow();
    p_text->SetLabel(wxString::FromUTF8(
        (cur->slow ? "The " + cur->label + " is still starting. This can take "
                     "a while on a busy computer."
                   : "Starting the " + cur->label + "\xE2\x80\xA6").c_str()));
    p_gauge->Show(true);
  } else if (dead && !cur) {
    showWindow();
    p_text->SetLabel(wxString::FromUTF8(
        ("The " + dead->label + " has not started.\n"
         "Help > Report a Problem... collects the log files.").c_str()));
    p_gauge->Hide();
  } else {
    hideWindow();
  }
  if (p_frame) p_frame->GetSizer()->Layout();
  if (p_frame) p_frame->Fit();
}


void ToolStartup::showWindow()
{
  if (!p_frame) {
    p_frame = new StableFrame(p_parent, wxID_ANY, "Starting",
                          wxDefaultPosition, wxDefaultSize,
                          wxCAPTION | wxCLOSE_BOX | wxFRAME_FLOAT_ON_PARENT |
                          wxFRAME_NO_TASKBAR);
    p_text = new wxStaticText(p_frame, wxID_ANY, "");
    p_gauge = new wxGauge(p_frame, wxID_ANY, 100, wxDefaultPosition,
                          wxSize(280, 12));
    wxButton *close = new wxButton(p_frame, wxID_CLOSE, "Close");
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { dismiss(); });
    p_frame->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { dismiss(); });
    wxBoxSizer *s = new wxBoxSizer(wxVERTICAL);
    s->Add(p_text, 0, wxALL, 12);
    s->Add(p_gauge, 0, wxLEFT | wxRIGHT | wxEXPAND, 12);
    s->Add(close, 0, wxALL | wxALIGN_RIGHT, 12);
    p_frame->SetSizer(s);
    p_frame->CentreOnParent();
  }
  if (!p_frame->IsShown()) p_frame->Show(true);
}


// The user closed the window: a "has not started" note is then done with.
void ToolStartup::dismiss()
{
  bool note = false;
  for (size_t i = p_entries.size(); i-- > 0;)
    if (p_entries[i].timedOut) { p_entries.erase(p_entries.begin() + i); note = true; }
    else p_entries[i].hushed = true;
  hideWindow();
  if (note && starting() == 0) { p_status.clear(); p_setStatus(""); }
}


void ToolStartup::hideWindow()
{
  if (p_frame && p_frame->IsShown()) p_frame->Hide();
}


string ToolStartup::state() const
{
  return starting() > 0 ? "starting" : p_last;
}


string ToolStartup::report() const
{
  return "state=" + state() + " status=\"" + p_status + "\" busy=" +
         (p_busy ? "1" : "0") + " window=" +
         (p_frame && p_frame->IsShown() ? "shown" : "none") +
         " launches=" + std::to_string(p_launches) + pending();
}


// Test hook: the entries still waiting for their tool's up notice.
string ToolStartup::pending() const
{
  string out = " pending=" + std::to_string(p_entries.size());
  long now = wxGetLocalTimeMillis().GetValue();
  for (const Entry& e : p_entries)
    out += " [" + e.app + " " + e.calc + " age=" +
           std::to_string(now - e.started) + "ms" +
           (e.timedOut ? " timedout" : "") + (e.deferred ? " deferred" : "") +
           "]";
  return out;
}


bool ToolStartup::shot(const string& file)
{
  if (!p_frame || !p_frame->IsShown()) return false;
  return ecceWindowShot(p_frame, wxString::FromUTF8(file.c_str()));
}
