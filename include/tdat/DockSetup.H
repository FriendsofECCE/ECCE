// Docking set-up (#1298): what the Receptor/Ligand pickers show and what Create builds.
// wx-free; the Organizer dialog only presents it.
#ifndef DOCKSETUP_HH
#define DOCKSETUP_HH

#include <string>
#include <vector>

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

/// What the structure still needs before it is docked: crystal waters left in
/// the receptor, and hydrogens that are not there.  Vina scores a hydrogen
/// bond only where a polar hydrogen marks the donor, so a structure straight
/// from the RCSB is judged without its donors; waters sit in volume the ligand
/// would otherwise use.  ECCE neither strips nor adds them: this is the text
/// that says so, empty when there is nothing to say.  ligand may be null (it
/// is then not judged); whole is the receptor with the ligand already in it.
std::string preparationNote(const Fragment& receptor, const Fragment* ligand);

/// The same, for one structure holding both: ligandAtoms are the ligand's
/// 0-based atoms (the deck's LIGAND_ATOMS).  Each side is judged on its own,
/// or a hydrogen-bearing ligand hides a receptor that has none.
std::string preparationNote(const Fragment& both, const std::vector<int>& ligandAtoms);

/// The translation that puts atoms [first, n) of f just past the +x face of atoms
/// [0, first) (5 A gap, centred in y and z).  The one placement rule: combine() and the
/// Builder's add-structure path (vinaPlaceAddedLigand) both take it from here.
void ligandShift(const Fragment& f, int first, double d[3]);

/// Atoms [first, first+count) are the ligand: if none of them has a residue -- a
/// ligand built from SMILES has none -- give them one named LIG, numbered past the
/// receptor's last.  Without it the ligand is nameless in pose contacts and in any
/// PDB written from the structure, the MVM round trip invents a blank residue for
/// it, and Fragment::deleteAtom asserts fatally on a receptor that does have
/// residues.  A ligand that came from a file keeps the residues it brought.
void nameLigandResidue(Fragment& f, int first, int count);

/// A copy of the receptor with the ligand appended, the ligand moved just past the
/// receptor's +x face (5 A gap, centred in y and z) as File > Add Structure does for
/// Vina.  first/count are the ligand's atoms in the result.  A ligand with no
/// residues of its own (one built from SMILES) is given one named LIG, so that
/// contacts and written PDB lines name it.
Fragment *combine(const Fragment& receptor, const Fragment& ligand, int& first, int& count);

/// "1-14" style value of ES.Runtype.Docking.LigandAtoms for atoms [first, first+count).
std::string ligandAtomSpec(int first, int count);

}

#endif
