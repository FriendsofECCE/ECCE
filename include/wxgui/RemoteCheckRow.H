#ifndef REMOTECHECKROW_H
#define REMOTECHECKROW_H

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "wx/panel.h"
#include "wx/timer.h"
#include "dsm/TaskJob.H"
#include "wxgui/RemoteInputCheck.H"

class wxButton;
class wxChoice;
class wxTextCtrl;

/// "Also check with <code> on <machine>" below the local checks of a Verify
/// window: the code's own check on a compute machine, off the GUI thread.
/// The answer is added to the text of the checks.
class RemoteCheckRow : public wxPanel
{
  public:
    /// prepare fills in the job on the GUI thread, without waiting for a
    /// file or a server; an exception's text is shown.  launch: the task's machine and login.
    RemoteCheckRow(wxWindow *parent, wxTextCtrl *text, const std::string& code,
                   const Launchdata& launch,
                   std::function<void(RemoteInputCheck::Job&)> prepare);
    ~RemoteCheckRow() override;

    void start();
    void cancel();

  private:
    struct Shared;
    std::string machine() const;
    void showName();
    void say(const std::string& text);
    void answered();

    wxTextCtrl *p_text;
    const std::string p_code;
    const Launchdata p_launch;
    std::vector<std::string> p_machines;
    std::function<void(RemoteInputCheck::Job&)> p_prepare;
    wxButton *p_check, *p_cancel;
    wxChoice *p_choice = nullptr;
    wxTimer p_timer;
    wxString p_before;                 // the text without this check
    std::shared_ptr<Shared> p_shared;  // with the thread, while one runs
};

#endif
