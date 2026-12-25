// The project side of the Docking set-up (#1298): which structures a folder offers and the
// calculation Create makes.  No wx.
#ifndef DOCKSETUPCALC_HH
#define DOCKSETUPCALC_HH

#include <string>
#include <vector>
#include "util/EcceURL.H"

class Fragment;

namespace DockSetupCalc {

struct Candidate { std::string name, url; bool protein = false; };

/// The calculations of the folder that hold a structure, in name order.
std::vector<Candidate> structures(const EcceURL& folder);

/// A structure kept in the folder as a calculation of its own (no code, no job), named
/// after `stem` (-2, -3, ... when taken).  Returns its URL, or "" with `why`.
std::string storeStructure(const EcceURL& folder, const std::string& stem,
                           Fragment& frag, std::string& why);

/// A PDB holding a protein and a plausible ligand, split with the library rule that
/// ai.vina and ecce-docksplit use.  found=false (and why) when it does not.
struct Complex { bool found = false; std::string receptorPdb, ligandPdb, why;
                 std::vector<std::string> warnings;
                 /// A crystal structure often holds the same ligand in every chain.
                 /// The copies that are not the chosen ligand stay in the receptor,
                 /// where they are reported as contacting residues and can fill the
                 /// site docked into, so the student is asked (#1444): copies names
                 /// them ("STI 201 A"), and receptorPdbNoCopies is the receptor
                 /// without them.  Empty when there is only one copy.
                 std::vector<std::string> copies;
                 std::string receptorPdbNoCopies; };
Complex splitComplex(const std::string& pdbPath);

struct Made { bool ok = false; std::string url, summary, why, ligandAtoms; };

/// A Vina calculation `name` in `folder` holding the receptor with the ligand appended
/// (moved clear of it), ES.Runtype.Docking.LigandAtoms set to the ligand's atoms.
Made create(const EcceURL& folder, const std::string& name,
            const std::string& receptorUrl, const std::string& ligandUrl);

/// A member of a docking series (#1373): the Vina calculation `templateUrl` copied as
/// `name` in `folder`, keeping its receptor, its search box and the rest of its set-up,
/// with `ligand` in place of the template's ligand.  Sharing one box is the point --
/// scores from different boxes do not compare -- so the box is never recomputed here;
/// the ligand starts at the box centre.  A template whose box is automatic (the
/// default: centred on the calculation's own ligand) would give every member a
/// different box, so the box is worked out once from the template's ligand, by
/// ai.vina's rule, and written on each member as a placed one.  A template whose
/// automatic box was never placed is refused (why): it follows the ligand docking
/// set-up parked clear of the receptor, so it is not on a binding site.
Made createFromTemplate(const EcceURL& folder, const std::string& name,
                        const std::string& templateUrl, Fragment& ligand);

}

#endif
