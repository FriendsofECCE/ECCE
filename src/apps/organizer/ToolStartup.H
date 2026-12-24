/**
 * @file
 *
 * Feedback in the Organizer while a tool starts (#1071): busy cursor and
 * status line at once, a small "Starting ..." window after 1.5 s, "still
 * starting" after 30 s, "has not started" after 30 s without a sign of life
 * (sign()) or as soon as the tool has ended, all cleared by up(), which is the
 * one place that says a tool's window is there.
 */
#ifndef TOOLSTARTUP_HH
#define TOOLSTARTUP_HH

#include <functional>
#include <string>
#include <vector>

#include "wx/timer.h"

using std::string;

class wxFrame;
class wxGauge;
class wxStaticText;
class wxWindow;

class ToolStartup : public wxEvtHandler
{
public:
  // setStatus("") clears the Organizer's status line.
  ToolStartup(wxWindow *parent, std::function<void(const string&)> setStatus);
  ~ToolStartup();

  // A start request for tool `app` (ResourceDescriptor name) on `url`;
  // `label` is the tool's name for the user.  False if the same tool is
  // already starting for the same calculation: the caller must not start
  // another copy (never for forcenew requests). The status line says so.
  bool begin(const string& app, const string& label, const string& url,
             bool forceNew);

  // The tool's window is up (its invoke has been handled).  Called when the
  // tool's "ecce_tool_up" notice arrives; the tab code of one-process mode
  // calls it when a tab appears.
  void up(const string& app, const string& url);

  // The tool, not up yet, still runs (alive) or has ended.
  void sign(const string& app, const string& url, bool alive);

  // Test hook: "starting", "up", "timed out" or "none", and the details.
  string state() const;
  string report() const;
  string pending() const;
  // Saves the small window as a PNG (tests, screenshots); false if none.
  bool shot(const string& file);

private:
  struct Entry {
    string app, label, url, calc;
    long started;     // wxGetLocalTimeMillis at begin
    bool timedOut;
    bool deferred;    // up arrived, held back by the test delay
    bool askedAgain;  // the same request came again while it starts
    long quiet = 0;       // ms since the last sign of life
    bool slow = false;    // told to be still starting
    bool hushed = false;  // its window was closed by the user
  };

  void tick(wxTimerEvent&);
  int find(const string& app, const string& key) const;
  void giveUp(Entry& e);
  void finish(size_t i);
  void refresh();
  void showWindow();
  void hideWindow();
  void dismiss();
  int starting() const;
  void setBusy(bool on);

  wxWindow *p_parent;
  std::function<void(const string&)> p_setStatus;
  std::vector<Entry> p_entries;
  wxTimer p_timer;
  wxFrame *p_frame = 0;
  wxStaticText *p_text = 0;
  wxGauge *p_gauge = 0;
  bool p_busy = false;
  string p_last = "none";   // outcome of the latest tool that is not starting
  string p_status;          // what the status line shows
  long p_lastTick = 0;
  int p_launches = 0;
  int p_refreshes = 0;
};

#endif
