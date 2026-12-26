#ifndef CIFIO_HH
#define CIFIO_HH

#include <istream>
#include <ostream>
#include <string>
#include <vector>

class Fragment;

/**
 * Crystallographic Information File reader and writer (#358).
 *
 * read() builds the full unit cell (1x1x1) from the asymmetric unit and the
 * symmetry operations the file lists, or, when it gives only a space-group
 * name, through the space-group tables SymmetryOps uses for .car files.
 * write() stores the cell and every atom as P1.  No wx dependency.
 */
class CifIO
{
public:
  // Disorder as the file names it: of each assembly one group is there.
  struct Group {
    std::string id;
    double occupancy = 0;                // mean over its sites
    std::vector<std::string> labels;
  };
  struct Assembly {
    std::string name;                    // "" when the file names none
    std::vector<Group> groups;
    size_t best = 0;                     // highest occupancy: the default
  };
  // Oxygen atoms that lack hydrogens, by what the metals round them give:
  // near 0 to 0.5 for water, near 1 for hydroxide.
  struct Bare {
    std::vector<std::string> labels;     // sites of the file, to show
    std::vector<std::string> ids;        // the same, unique: for hydrogens=
    int atoms = 0;                       // in the unit cell
    double low = 0, high = 0;            // valence sums
  };
  // What a file leaves open, for the question the import asks.
  struct Choices {
    std::vector<Assembly> assemblies;
    // Ordered cells of partly occupied sites, best first (option arrangement=K)
    // and the sentence that says how they were ranked or why there are none.
    std::vector<std::string> orderings;
    std::string orderNote;
    std::vector<Bare> bare;              // for option hydrogens=
    std::vector<std::string> doubts;     // oxygens not offered, and why
  };
  static bool choices(std::istream& in, Choices& out);
  // bare and doubts again, for the structure these options build.
  static bool bareOxygens(std::istream& in, const std::string& options, Choices& out);

  // options: words "key=value".  disorder=A:2,B:1 keeps group 2 of assembly
  // A and 1 of B (".:2" for an unnamed assembly, "2" for every assembly that
  // has it); without it the group of the highest occupancy.  arrangement=K
  // (1 = lowest energy) orders the partly occupied sites in a cell of up to 8
  // unit cells, as Choices::orderings lists; without it the majority species.
  // hydrogens=h2o or oh completes every such oxygen, hydrogens=OW:h2o,O5:oh
  // those sites.  @3 is the site in row 3 of the file's atom list; @3.1 and @3.2
  // are its copies with a valence below and from 0.65 when it has both.  A
  // label that fits several of these is refused.  Without the option they stay as they are and a warning counts them.
  static bool read(Fragment& frag, std::istream& in, bool genBonds,
                   const std::string& options = "");
  static bool write(Fragment& frag, std::ostream& out);

  // Why the last read() or write() returned false.
  static const std::string& lastError();
  // Warnings of the last read(); cleared by the call.
  static std::vector<std::string> takeWarnings();

  // "F m -3 m" -> "Fm-3m", "P 63/m m c" -> "P6_3/mmc": the spelling of
  // data/client/config/SpaceGroups.
  static std::string tableName(const std::string& hm);
};

#endif
