#ifndef COUNTERPOISE_H
#define COUNTERPOISE_H

#include <iosfwd>
#include <map>
#include <string>
#include <vector>

class Fragment;

namespace Counterpoise {

struct State {
  int charge = 0;
  int multiplicity = 1;   // negative: the unpaired electrons are spin down
};
using States = std::map<int, State>;

bool autoAssign(Fragment& fragment, std::string& error);
// Other atoms may still be in no fragment (id 0). keepCharge refuses a move that
// spoils a right charge sum, by emptying a charged fragment.
bool assignAtoms(Fragment& fragment, int id, const std::vector<int>& atoms,
                 std::string& error, bool keepCharge = true);
// A new neutral fragment of these atoms, with the lowest free number. False and
// no error when they are a fragment already. Open bonds and dummies are skipped.
bool makeFragment(Fragment& fragment, const std::vector<int>& atoms, std::string& error);
// Its atoms are in no fragment afterwards.
bool removeFragment(Fragment& fragment, int id);
// One fragment at a time; validate() checks that the charges add up.
bool setState(Fragment& fragment, int id, int charge, int multiplicity,
              std::string& error);
bool validate(const Fragment& fragment, std::string& error);
std::string query(const Fragment& fragment);

// Atoms of each fragment, 0-based; id 0 holds those in none.
std::map<int, std::vector<int>> members(const Fragment& fragment);
// The multiplicities (1, 3, 5... or 2, 4, 6...) this charge allows, at most <limit>.
std::vector<int> multiplicities(const Fragment& fragment, int id, int charge, int limit = 12);
// What a user must still put right, in sentences; empty when all adds up.
// multiplicity: the molecule's, 0 when not known.
std::string remarks(const Fragment& fragment, int multiplicity);

// The definitions alone, as one line: "1 0 1;2 0 1|1*3 2*3" (id, charge and
// multiplicity of each fragment; then the fragment of every atom in order).
std::string definitions(const Fragment& fragment);
// Puts such a line on a structure; false, and nothing changed, unless it is
// complete and for this number of atoms.
bool applyDefinitions(Fragment& fragment, const std::string& line);

// activeFragment == 0 writes the complex; other IDs retain only that nucleus set.
bool writeOrcaXyz(std::ostream& out, const Fragment& fragment, int activeFragment,
                  int totalMultiplicity, std::string& error);
bool writeOrcaInputs(const Fragment& fragment, const std::string& folder,
                     const std::string& route, int totalMultiplicity,
                     std::string& error);

}

#endif
