#ifndef _EWXREPORTPROBLEM_H
#define _EWXREPORTPROBLEM_H

#include <functional>

#include "wx/arrstr.h"
#include "wx/string.h"

class wxWindow;

/**
 * Help > Report a Problem...: packs the diagnostics a bug report needs,
 * passwords masked, into ~/ecce-bug-<time>/ and ~/ecce-bug-<time>.zip, and
 * says where they are. Nothing is uploaded.
 */
namespace ewxReportProblem {

  /// Collect and zip; returns the archive path, or "" with error saying why
  /// and where the files are. Leaves no empty folder. With an archive, error
  /// names the files that had to be left out of it.
  /// Keeps the event loop running until ecce-diagnose is done.
  wxString collect(wxString& error, wxWindow* parent = nullptr);

  /// Masks the secrets in every file below dir. A file for which that fails
  /// is deleted and named in leftOut. False when one can not be deleted
  /// either: unmasked says which, and nothing may be packed then.
  bool maskFiles(const wxString& dir, wxArrayString& leftOut,
                 wxString& unmasked);

#ifndef __WXMSW__
  /// Ends a process group and waits until it is gone: SIGTERM, then SIGKILL
  /// after wait ms. idle() is called meanwhile and must collect the ended
  /// child. False when something of it is still there.
  bool endProcessGroup(long pid, long wait, const std::function<void()>& idle);
#endif

  /// collect(), then the dialog with "Open folder" / "Open issue page".
  void run(wxWindow* parent);
}

#endif
