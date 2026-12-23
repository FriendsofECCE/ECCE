/// What the searches from many starts share (#643): xtb run on each start with
/// a bar and Cancel, and the window that lists the results.
#ifndef STARTSRUN_H
#define STARTSRUN_H

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/progdlg.h>
#include <wx/string.h>

#include "tdat/IonStarts.H"
#include "tdat/Rotamers.H"

class wxSizer;
class wxWindow;

namespace startsrun {

/// A bar with Cancel, only for what lasts longer than two seconds.
class Progress
{
  public:
    Progress(wxWindow *parent, const wxString& title, int starts)
      : p_parent(parent), p_title(title), p_starts(starts), p_at(0),
        p_from(std::chrono::steady_clock::now()) {}
    void at(int start) { p_at = start; }
    bool cancelled();
  private:
    wxWindow *p_parent;
    wxString p_title;
    int p_starts, p_at;
    std::chrono::steady_clock::time_point p_from;
    std::unique_ptr<wxProgressDialog> p_dialog;
};

/// The xtb of this computer; empty without one.
std::string xtbHere();

/// One xtb run in `dir`, one core, its output kept in `outputFile` if given.  False when the user cancelled.
bool runXtb(const std::string& xtb, const std::string& arguments,
            const wxString& dir, Progress& progress, int& status,
            const char *outputFile = 0);

/// Optimises every start, with GFN2-xTB or, asked for or above 100 atoms,
/// GFN-FF; a start that fails is left out.  False when the user cancelled.
bool relaxStarts(const std::string& xtb, const rotamers::Molecule& mol,
                 const std::vector<rotamers::Coords>& starts, int charge,
                 int unpaired, bool forceField, Progress& progress,
                 std::vector<rotamers::Rotamer>& found, std::string& method);

/// Lets one ion settle round the rigid cluster with GFN-FF; the note tells of
/// anything odd.  A cancelled scan keeps what it has.
ionstarts::SiteScan scanIonSites(const std::string& xtb, const rotamers::Molecule& cluster,
                                 const std::string& ion, int clusterCharge, int ionCharge,
                                 int starts, unsigned seed, Progress& progress,
                                 std::string& note);

std::string energyText(double kJ);

/// The window: `controls` on top, a button that runs `search` (it returns the
/// lines of the list and sets the note), the list with the first `most` of them.
/// The chosen row or -1.
int choose(wxWindow *parent, const wxString& title, const wxString& button,
           const std::string& helpKey,
           const std::function<void(wxWindow*, wxSizer*)>& controls,
           const std::function<std::vector<std::string>(wxWindow*, std::string&)>& search,
           size_t most = 10);

} // namespace startsrun

#endif
