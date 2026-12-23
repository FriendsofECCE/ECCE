#ifndef _EWXSTALLLOG_H
#define _EWXSTALLLOG_H

/**
 * Measures how long the window does not answer.  With ECCE_STALL_LOG=<file>
 * set, a timer on the GUI thread beats every 100 ms and every pause over
 * 300 ms is appended to the file, with the calls the GUI thread was in.
 * Does nothing without the variable.
 */
namespace ewxStallLog
{
  // Called on the GUI thread, by ewxApp::OnInit; a second call does nothing.
  void start(const char* program);
}

#endif
