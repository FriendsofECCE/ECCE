#ifndef SEED_HH
#define SEED_HH
/////////////////////////////////////////////////////////////////////////////
// Seeds (#953): a short id, such as 0001-2, that names an entry in a seed
// table.  The entry says which groups of menu items, Properties panels and
// codes a course shows; everything in the other groups is hidden.  Hiding
// never blocks anything: a hidden code's calculations still open and
// scripts work as before.
//
// Groups: data/client/config/seeds.txt.  Shipped seeds:
// data/client/config/seed-table.txt (append only; an id is never reused).
// Ids beginning with Z are a teacher's own: read from ~/.ECCE/seeds/*.seed
// and the directories in $ECCE_SEED_PATH, never shipped.
//
// An id is four characters of Crockford base32 and a check character: the
// Damm check over the quasigroup x*y = 2x + y in GF(32), which catches every
// single wrong character and every swap of two neighbours.  tools/seed.py
// computes the same.
//
// The seed in use is $ECCE_SEED if set, else EcceGlobal "Seed" (Edit >
// Preferences > General, or a client configuration that carries one).
/////////////////////////////////////////////////////////////////////////////

#include <string>
#include <vector>

namespace Seed {

struct Group {
  int number = -1;
  std::string key;       // "orbitals"; seed entries name groups by key
  std::string section;   // Codes, Results or Tools ("-" for the spare)
  std::string label;
  std::vector<std::string> codes;   // applicationType of resource types
  std::vector<std::string> panels;  // Properties panel names, * allowed
  std::vector<std::string> menus;   // menu item labels, * allowed
};

struct Item {
  std::string kind;      // code, panel or menu
  std::string pattern;
};

struct Entry {
  std::string id;        // "0001-2"
  std::string name;
  std::string about;
  std::vector<std::string> show;   // group keys
  std::vector<Item> add;           // shown although their group is hidden
  std::vector<Item> remove;        // hidden although their group is shown
  std::string file;                // where it was read
};

bool readGroups(const std::string& path, std::vector<Group>& out,
                std::string& error);
// The installed group table, read once.
const std::vector<Group>& groups();

// Entries of a seed file.  shipped: Z ids refused; else only Z ids.
bool readSeeds(const std::string& path, bool shipped,
               std::vector<Entry>& out, std::string& error);
// The shipped table and the local seed files.
const std::vector<Entry>& seeds();
// Forget what was read, so a new local seed file is seen.
void reload();
// Local seed directory: ~/.ECCE/seeds/.
std::string localDir();

// Upper case, look-alikes mapped (O->0, I/L->1), dash and spaces dropped.
std::string normalise(const std::string& id);
char checkChar(const std::string& four);
// "" when id is a well-formed id with a right check, else what is wrong.
std::string checkId(const std::string& id);
// "XXXX-X" for a well-formed id, else id unchanged.
std::string pretty(const std::string& id);

// The entry for id, or NULL with what is wrong.
const Entry* find(const std::string& id, std::string& error);

// Writes entry as a new local Z seed under localDir() with a free id;
// returns the id, or "" with error.
std::string saveLocal(Entry entry, std::string& error);
std::string format(const Entry& entry);

std::string current();
// Stores the seed in EcceGlobal ("" shows everything); false if unknown.
bool store(const std::string& id, std::string& error);

bool hidesCode(const std::string& applicationType);
bool hidesPanel(const std::string& name);
// A menu item label as wx gives it: & and a trailing "..." or accelerator
// are ignored.
bool hidesMenu(const std::string& label);
// Same, for a given entry (NULL hides nothing).
bool hides(const Entry* entry, const std::string& kind,
           const std::string& text);

bool match(const std::string& pattern, const std::string& text);
std::string plainLabel(const std::string& label);

}  // namespace Seed

#endif
