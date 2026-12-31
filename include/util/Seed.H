#ifndef SEED_HH
#define SEED_HH
/////////////////////////////////////////////////////////////////////////////
// Seeds (#953): a short code that hides groups of menu items, Properties
// panels and codes so that students see only what a course uses.  Hiding
// never blocks anything: a hidden code's calculations still open and
// scripts work as before.
//
// The groups and their bit numbers are data/client/config/seeds.txt (append
// only).  A seed is Crockford base32: 4 version bits, then one bit per group
// (set = hidden), five bits a character, lowest first, then a Luhn mod 32
// check character; shown in groups of four ("XXXX-XXXX-XX").  A group newer
// than the seed has no bit in it and is shown.
//
// The seed in use is $ECCE_SEED if set, else EcceGlobal "Seed" (Edit >
// Preferences > General, or a client configuration that carries one).
/////////////////////////////////////////////////////////////////////////////

#include <set>
#include <string>
#include <vector>

namespace Seed {

struct Group {
  int bit = -1;
  std::string key;       // "orbitals"; tools/make-seed.py takes these
  std::string section;   // Codes, Results or Tools ("-" for the spare)
  std::string label;
  std::vector<std::string> codes;   // applicationType of resource types
  std::vector<std::string> panels;  // Properties panel names, * allowed
  std::vector<std::string> menus;   // menu item labels, * allowed
};

const int VERSION = 1;

bool readTable(const std::string& path, std::vector<Group>& out,
               std::string& error);
// The installed table, read once.
const std::vector<Group>& groups();

// "" when nothing is hidden.  Bits not in the table are left out.
std::string encode(const std::set<int>& hidden,
                   const std::vector<Group>& table = groups());
// "" decodes to nothing hidden.  False with error for a wrong check
// character, a character that is not base32 or an unknown version.
bool decode(const std::string& seed, std::set<int>& hidden,
            std::string& error);
// Upper case, the look-alikes mapped (O->0, I/L->1), regrouped.
std::string normalise(const std::string& seed);

std::string current();
// Stores the seed in EcceGlobal ("" shows everything); false if invalid.
bool store(const std::string& seed, std::string& error);

bool hidesCode(const std::string& applicationType);
bool hidesPanel(const std::string& name);
// A menu item label as wx gives it: & and a trailing "..." or accelerator
// are ignored.
bool hidesMenu(const std::string& label);

bool match(const std::string& pattern, const std::string& text);
std::string plainLabel(const std::string& label);

}  // namespace Seed

#endif
