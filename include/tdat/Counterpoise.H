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
bool assignAtoms(Fragment& fragment, int id, const std::vector<int>& atoms,
                 std::string& error);
// One fragment at a time; validate() checks that the charges add up.
bool setState(Fragment& fragment, int id, int charge, int multiplicity,
              std::string& error);
bool validate(const Fragment& fragment, std::string& error);
std::string query(const Fragment& fragment);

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
