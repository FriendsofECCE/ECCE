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
   if (runtype.compare(0, 21, "Transition State (NEB") == 0 ||
       runtype.compare(0, 27, "Transition State (Two Ends)") == 0)
      return TS_ENDS_XYZ;
   return TS_ENDS_NONE;
}

/** The run types that refine an ensemble: their structures are the staged input
 *  file ensemble.xyz, written on every Save from the calculation's stored link to the
 *  source ensemble (ecce:ensemblesource), by run type name, not by code (#1590). */
inline bool refinesEnsemble(const std::string& runtype)
{
   return runtype.compare(0, 15, "Refine Ensemble") == 0;
}

/** The run type of a calculation that goes on from the transition state the run
 *  type `was` found, out of those its code offers: an IRC when the frequencies
 *  are known, else the frequencies.  "" when nothing is offered. */
inline std::string runTypeAfterTs(const std::string& was,
                                  const std::vector<std::string>& offered)
{
   const bool freq = was.find("Frequencies") != std::string::npos;
   for (const char* want : {freq ? "IRC" : "Vibration", "Vibration", "Energy"})
      for (const std::string& o : offered)
         if (o == want) return o;
   for (const std::string& o : offered)
      if (tsEndsOf(o) == TS_ENDS_NONE) return o;
   return "";
}

/** True for a run that leaves only the images of a path, no optimised
 *  transition state: NEB and NEB-CI, not NEB-TS. */
inline bool tsImagesOnly(const std::string& runtype)
{
   return runtype.find("(NEB") != std::string::npos &&
          runtype.find("NEB-TS") == std::string::npos;
}

/** True for a run that has ended with its results: Completed, or Loaded from
 *  an output file.  A search from two ends has then found what it can. */
bool tsSearchEnded(PropertyTask* calc);

/** Why an ended band (tsImagesOnly()) has no transition state to go on from:
 *  the highest point is an end, or its images are not stored.  "" when the
 *  highest interior image can be taken, and for every other calculation. */
std::string bandWithoutTs(PropertyTask* calc);

/** Makes calc, whose structure is now the transition state, an ordinary
 *  calculation: no reactant, product, guess or images, and the run type of
 *  runTypeAfterTs().  Returns that run type, "" when calc was left alone. */
std::string qstContinueFromTs(ICalculation* calc);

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

/** A stored pick holds a full URL, and self's project may have been copied, moved
 *  or renamed since.  Picks are always made within the project, so one from
 *  another folder stands for the calculation of that name beside self; it is
 *  returned as it is when there is none. */
std::string qstResolvePick(const ICalculation* self, const std::string& pick);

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

/** "true" when the user's atom order is kept in every TS search (#1541). */
extern const char *const kTsKeepKey;

/** The same matching as the two functions above, from the reactant, product
 *  and TS guess URLs as picked, with nothing written: the mapping needs only
 *  the structures, not a saved deck or a basis set (#464).  keepOrder stands
 *  for the stored kTsKeepKey, which the other two read. */
bool tsMatchStructures(ICalculation* self, bool neb, const std::string picks[3],
                       std::string& status, std::string& warning,
                       std::string* detail = 0, std::string* table = 0,
                       std::string* pathWarning = 0, bool keepOrder = false);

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
