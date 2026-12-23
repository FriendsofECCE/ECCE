#ifndef REMOTEWAIT_HH
#define REMOTEWAIT_HH

#include <functional>
#include <string>

#include "comm/RCommand.H"
#include "comm/RunMgmt.H"

class wxWindow;
class wxProgressDialog;

/**
 * Remote commands without freezing the window: the work runs on a worker
 * thread, the window answers, and a dialog with Cancel shows after a second.
 * Other windows take no input meanwhile. Events are handled during the wait:
 * the caller's window may be gone afterwards (keep a wxWeakRef).
 */
class RemoteWait
{
public:
  /** Opens `login` on a worker thread, the GUI answering meanwhile: `pd`
   *  pulses, or a dialog of its own shows after a second.  Cancel abandons
   *  the connect (the worker drops its late result) and returns false, as
   *  does a failed login; `why` says which.  Every connect from a
   *  GUI thread goes through here: a host that accepts TCP and
   *  never answers otherwise freezes the window for a minute per try. */
  static bool openLogin(wxWindow *parent, wxProgressDialog *pd,
                        const RCommandLogin& login, RCommand*& conn,
                        std::string& why, bool *cancelled = 0);

  /** Runs `work` (remote commands after the login) on a worker thread as
   *  openLogin connects: `pd` pulses with `what`, or a dialog of its own
   *  shows after a second.  False on Cancel: the worker is abandoned and
   *  finishes alone, so `work` must own what it uses.  Else `result` is
   *  what `work` returned. */
  static bool runRemote(wxWindow *parent, wxProgressDialog *pd,
                        const std::string& what,
                        const std::function<bool()>& work, bool& result);

  /** Broker messages wait while this lives (as for Launch Selected). */
  struct DeferMessages {
    DeferMessages();
    ~DeferMessages();
  };

  /** openLogin and runRemote in the form RunMgmt and EcceShell take; they
   *  fail once `parent` is gone. */
  static RunMgmt::LoginFn loginFn(wxWindow *parent);
  static RunMgmt::RemoteFn remoteFn(wxWindow *parent);
};

#endif
