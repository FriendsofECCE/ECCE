#ifndef ECCE_CONTACTS_H
#define ECCE_CONTACTS_H

#include <map>
#include <string>
#include <vector>

/// First shells of metal ions, hydrogen bonds and the pattern key of a
/// structure (#693, #708).  The command ecce-contacts and the Contacts panel
/// share these rules; no wx.
namespace Contacts {

struct Atom {
  std::string el;          ///< normalised symbol, see element()
  double x, y, z;
};

struct Donor {
  int index;
  double distance;         ///< Å, rounded to 0.001
};

struct Ligand {
  std::string formula;
  std::vector<Donor> donors;   ///< nearest first; their number is the denticity
};

struct Shell {
  int ion;
  std::vector<Ligand> ligands;
  int coordination() const;
};

struct HBond {
  int donor, h, acceptor;
  double distHA, distDA;   ///< Å, rounded to 0.001
  double angle;            ///< D-H...A in degrees, rounded to 0.1
};

/// "FE2+" -> "Fe"; an unknown second letter is dropped ("HW" -> "H").
std::string element(const std::string& label);
bool isMetal(const std::string& el);

/// The connected molecules of the non-metal atoms, each sorted, in the order
/// of their first atoms.
std::vector<std::vector<int>> molecules(const std::vector<Atom>& atoms);
std::string formula(const std::vector<Atom>& atoms,
                    const std::vector<int>& members);

/// `extra` (Å) is added to the ion-donor cutoff r(M) + r(X) + 0.5.
std::vector<Shell> shells(const std::vector<Atom>& atoms, double extra = 0.);
std::vector<HBond> hbonds(const std::vector<Atom>& atoms);

std::string shellKey(const std::vector<Atom>& atoms, const Shell& shell);
std::string hbondKey(const std::vector<Atom>& atoms,
                     const std::vector<HBond>& bonds);
/// "Na: 4×O(H2O), 1×O2(ClO4, bidentate)"; independent of the atom order.
std::string patternKey(const std::vector<Atom>& atoms, bool withHBonds = false);

/// The frames of an ensemble that share a pattern.
struct Group {
  std::string pattern;
  std::vector<int> members;    ///< frames from 0
  int lowest;                  ///< the member of lowest energy
};
/// One group per pattern, lowest energy first; frames without an energy
/// (`has` false) come after those with one.
std::vector<Group> group(const std::vector<std::string>& patterns,
                         const std::vector<double>& energy,
                         const std::vector<bool>& has);

/// A line of the Contacts table.
struct Row {
  enum Kind { COORDINATION, HBOND, COVALENT };
  Kind kind;
  int centre, partner;     ///< metal and donor, or donor D and acceptor A
  int h;                   ///< the hydrogen of a hydrogen bond, else -1
  double distance;         ///< Å; H...A of a hydrogen bond
  double distDA;           ///< Å; 0 unless a hydrogen bond
  double angle;            ///< degrees; 0 unless a hydrogen bond
  std::string molecule;    ///< formula of the partner's molecule
  int denticity;           ///< of that molecule on the metal; else 0
};

/// All coordination contacts, then all hydrogen bonds; by centre, then
/// distance.
std::vector<Row> table(const std::vector<Atom>& atoms);

/// The contacts of one atom, nearest first: its coordination contacts seen
/// from either side, its hydrogen bonds and its covalent neighbours.
std::vector<Row> around(const std::vector<Atom>& atoms, int atom);

/// `el` and the number counted from 1: "Na1".
std::string label(const std::vector<Atom>& atoms, int atom);
const char *kindName(Row::Kind kind);

/// The table with a header line that carries the units; `sep` is ',' for a
/// CSV file and '\t' for the clipboard.
std::string text(const std::vector<Atom>& atoms, const std::vector<Row>& rows,
                 char sep);

/// Quoted when a CSV reader needs it.
std::string csvField(const std::string& s);

}

#endif
