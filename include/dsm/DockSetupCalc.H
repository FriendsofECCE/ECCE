// The project side of the Docking set-up (#1298): which structures a folder offers and the
// calculation Create makes.  No wx.
#ifndef DOCKSETUPCALC_HH
#define DOCKSETUPCALC_HH

#include <string>
#include <vector>
#include "util/EcceURL.H"

namespace DockSetupCalc {

struct Candidate { std::string name, url; bool protein = false; };

/// The calculations of the folder that hold a structure, in name order.
std::vector<Candidate> structures(const EcceURL& folder);

struct Made { bool ok = false; std::string url, summary, why, ligandAtoms; };

/// A Vina calculation `name` in `folder` holding the receptor with the ligand appended
/// (moved clear of it), ES.Runtype.Docking.LigandAtoms set to the ligand's atoms.
Made create(const EcceURL& folder, const std::string& name,
            const std::string& receptorUrl, const std::string& ligandUrl);

}

#endif
