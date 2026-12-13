// Docking set-up (#1298): what the Receptor/Ligand pickers show and what Create builds.
// wx-free; the Organizer dialog only presents it.
#ifndef DOCKSETUP_HH
#define DOCKSETUP_HH

#include <string>

class Fragment;

namespace DockSetup {

/// Cheap protein test: at least 20 residues with standard amino-acid names.
bool looksLikeProtein(const Fragment& f);

/// "4,538 atoms, 2 chains" (the chain count is left out when no atom has a chain).
std::string receptorFacts(const Fragment& f);

/// The ligand's net charge as ecce-pdbqt derives it (ResidueContacts::ligandFormalCharges,
/// summed over all atoms).  False with why when it cannot be decided.
bool ligandNetCharge(const Fragment& f, int& net, std::string& why);

/// "Receptor 1IEP (4,538 atoms, 2 chains) - Ligand benzoate (16 atoms, net charge -1)".
/// Either side may be null (then it reads "none chosen"); an undecidable charge says so.
std::string summaryLine(const std::string& receptorName, const Fragment* receptor,
                        const std::string& ligandName, const Fragment* ligand);

/// The translation that puts atoms [first, n) of f just past the +x face of atoms
/// [0, first) (5 A gap, centred in y and z).  The one placement rule: combine() and the
/// Builder's add-structure path (vinaPlaceAddedLigand) both take it from here.
void ligandShift(const Fragment& f, int first, double d[3]);

/// A copy of the receptor with the ligand appended, the ligand moved just past the
/// receptor's +x face (5 A gap, centred in y and z) as File > Add Structure does for
/// Vina.  first/count are the ligand's atoms in the result.
Fragment *combine(const Fragment& receptor, const Fragment& ligand, int& first, int& count);

/// "1-14" style value of ES.Runtype.Docking.LigandAtoms for atoms [first, first+count).
std::string ligandAtomSpec(int first, int count);

}

#endif
