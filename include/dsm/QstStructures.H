/**
 * @file
 * The structures behind Gaussian's Opt=QST2/QST3 (#419): which calculations
 * of the project can be picked, what their final structure is, and the
 * files handed to the input generator.  No wx here.
 */
#ifndef QSTSTRUCTURES_HH
#define QSTSTRUCTURES_HH

#include <iosfwd>
#include <string>
#include <vector>

class ICalculation;
class PropertyTask;
class Fragment;

/** How a run type hands two ends to the input generator: as Gaussian's
 *  .qst<k>.frag files with the ES.Runtype.GeomOpt.QST* keys, or as
 *  neb_product.xyz/neb_guess.xyz with the ES.Runtype.NEB.* keys.  By run type
 *  name, which a stored calculation keeps, not by code: a code pack that uses
 *  "Transition State (Two Ends)" gets the .xyz files. */
enum TsEnds { TS_ENDS_NONE, TS_ENDS_QST, TS_ENDS_XYZ };
inline TsEnds tsEndsOf(const std::string& runtype)
{
   if (runtype.compare(0, 22, "Transition State (QST)") == 0) return TS_ENDS_QST;
   if (runtype.compare(0, 25, "Transition State (NEB-TS)") == 0 ||
       runtype.compare(0, 27, "Transition State (Two Ends)") == 0)
      return TS_ENDS_XYZ;
   return TS_ENDS_NONE;
}

struct QstEntry
{
   std::string name;
   std::string url;
   std::string kind;   // "optimised" or "input"
};

/** The one definition of "a calculation's final structure": its optimised
 *  geometry when it has one, else its input structure.  false when the
 *  calculation has no structure. */
bool qstFinalStructure(PropertyTask* calc, std::vector<std::string>& elements,
                       std::vector<double>& xyz, bool& optimised);

/** A pick is a calculation URL, optionally followed by "#point=<spec>" (see
 *  ScanPoint.H) to take one point of a scan or IRC instead of the final
 *  structure (#674). */
std::string qstPickUrl(const std::string& pick);
std::string qstPickPoint(const std::string& pick);
std::string qstMakePick(const std::string& url, const std::string& point);

/** The structure a pick stands for.  title, when given, is the calculation's
 *  name (plus the point); why gets the reason on failure. */
bool qstPickStructure(const std::string& pick, std::vector<std::string>& el,
                      std::vector<double>& xyz, bool& optimised,
                      std::string* title, std::string* why);

/** A copy of a calculation's final structure, for a transition-state job to
 *  store as its own.  Caller deletes; 0 when it has none. */
Fragment* qstReactantFragment(const std::string& url);

/** Other calculations in self's project that have a structure. */
std::vector<QstEntry> qstCandidates(ICalculation* self);

/** Writes the list the Runtype Details dialog reads (name, URL, kind per
 *  line) and returns its path, "" on failure. */
std::string qstWriteCandidateFile(const std::vector<QstEntry>& entries);

/** Writes <name>.qst1.frag ... for the reactant, product and optional TS
 *  guess picked in self's runtype settings, each mapped and aligned onto
 *  self's structure, in the order Gaussian wants.  status is the line shown
 *  to the user (one line), detail the long form for a tooltip; warning is non-empty when the structures do not fit
 *  together (never blocking).  Returns false only on a file error. */
bool qstWriteStructureFiles(ICalculation* self, const std::string& baseName,
                            std::string& status, std::string& warning,
                            std::string* detail = 0,
                            std::string* table = 0);

/** The text of a <name>.qst<k>.frag (atom_list) and of an ORCA NEB-TS .xyz
 *  for one mapped structure: coordinates with 10 decimals. */
void qstWriteFragText(std::ostream& os, const std::string& title,
                      const std::vector<std::string>& el,
                      const std::vector<double>& xyz);
void qstWriteXyzText(std::ostream& os, const std::string& title,
                     const std::vector<std::string>& el,
                     const std::vector<double>& xyz);

/** ORCA NEB-TS and ECCE-QM: writes neb_product.xyz (and neb_guess.xyz when picked) in
 *  the working directory, each mapped and aligned onto self's structure,
 *  which is the reactant.  Same status/warning contract as above. */
bool nebWriteStructureFiles(ICalculation* self, std::string& status,
                            std::string& warning, std::string* detail = 0,
                            std::string* table = 0);

/** The same matching as the two functions above, from the reactant, product
 *  and TS guess URLs as picked, with nothing written: the mapping needs only
 *  the structures, not a saved deck or a basis set (#464). */
bool tsMatchStructures(ICalculation* self, bool neb, const std::string picks[3],
                       std::string& status, std::string& warning,
                       std::string* detail = 0, std::string* table = 0,
                       std::string* pathWarning = 0);

/** The level of theory a calculation was set up with (#468). */
struct TsLevel
{
   std::string theory;       // "DFT", "RHF", ...
   std::string functional;   // only for DFT
   std::string basis;
   bool optimised;           // its structure is an optimised one
   TsLevel() : optimised(false) {}
   bool known() const { return !theory.empty() || !basis.empty(); }
   /** "B3LYP/def2-SVP", "HF/6-31G*"; "" when nothing is known. */
   std::string text() const;
};

/** The stored level of the calculation at url; empty when it has none. */
TsLevel tsLevelOfCalculation(const std::string& url);

/** Warning that the end point `role` was made at a different level than
 *  `mine`, "" when the levels agree or one is unknown.  Components missing on
 *  either side are not compared. */
std::string tsLevelWarning(const char* role, const TsLevel& other,
                           const TsLevel& mine);
#endif
