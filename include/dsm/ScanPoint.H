/**
 * @file
 * One point of a relaxed scan or an IRC as a structure (#674).  A point is
 * named by a spec: "" the calculation's final structure, "last", "max" (the
 * highest-energy point) or a 1-based number.  No wx here.
 */
#ifndef SCANPOINT_HH
#define SCANPOINT_HH

#include <string>
#include <vector>

class Fragment;
class PropertyTask;
class PropTSVecTable;

namespace ScanPoint {

  /// "", "last", "max", a positive number, or "cK": the K-th conformer of a
  /// CREST ensemble by relative energy (1 = lowest).
  bool valid(const std::string& spec);

  /// "last point", "maximum", "point 5"; "" for the final structure.
  std::string words(const std::string& spec);

  /// Number of conformers or docking poses (GEOMTRACE frames with a CONFREL or
  /// POSESCORE each, ranked by that value); 0 if none.
  int ensembleSize(PropertyTask *calc);

  /// Index of the frame of `trace` that is the calculation's result: the last
  /// one, or the lowest member when `trace` is an ensemble (its frames are
  /// ranked, so the last is the highest). -1 if there is no frame.
  int finalFrame(PropertyTask *calc, const PropTSVecTable *trace);

  /// True if the ensemble is a docking pose ensemble (POSESCORE), not CREST's.
  bool ensembleIsPoses(PropertyTask *calc);
  // SITEDE: one member per MLP-screened site, energy relative to the host in eV.
  bool ensembleIsSites(PropertyTask *calc);

  /// Relative energy or score (kcal/mol) of the member of rank `rank`, 0 if none.
  double conformerEnergy(PropertyTask *calc, int rank);

  /// Another per-member value (one per GEOMTRACE frame, such as CREST's
  /// HGEINT) of the member of rank `rank`; false if the calculation has none.
  bool ensembleValue(PropertyTask *calc, const char *key, int rank,
                     double& value);

  /// One coordination pattern of a CREST ensemble: its label (the key of
  /// ecce-contacts, e.g. "Na: 6×O(H2O)"), the number of conformers that have
  /// it and its lowest-energy member as a rank (1 = lowest) with that
  /// member's relative energy (kcal/mol).
  struct Pattern {
    std::string label;
    int count;
    int rank;
    double relative;
    std::vector<int> members;   // every rank (1 = lowest) that has the pattern
  };

  /// Groups the ensemble by first-shell donor atoms with the rules of
  /// ecce-contacts (util/Contacts), lowest energy first.  False with `why` set
  /// if there is no ensemble or no ion in it.
  bool ensemblePatterns(PropertyTask *calc, std::vector<Pattern>& out,
                        std::string& why);

  /// The ensemble as a multi-frame xyz file at `path`, lowest member first: the
  /// comment line of member K reads "member K source_energy_kcal X" (relative
  /// energy, kcal/mol), the input of ECCE-QM's Refine Ensemble (#1590).  False
  /// with why set when there is no ensemble or a frame cannot be placed.
  bool writeEnsembleXyz(PropertyTask *calc, const std::string& path, std::string& why);

  /// True if the calculation has an energy and a structure per point.
  bool isScan(PropertyTask *calc);

  /// Index of the point (0-based), or -1 with why set.
  int frame(PropertyTask *calc, const std::string& spec, std::string& why);

  /// The point's atoms and coordinates (Angstrom), in the calculation's own
  /// atom order.  False with why set.
  bool structure(PropertyTask *calc, const std::string& spec,
                 std::vector<std::string>& elements, std::vector<double>& xyz,
                 std::string& why);

  /// A copy of the calculation's fragment placed at the point.  Caller
  /// deletes; 0 with why set.
  Fragment *fragment(PropertyTask *calc, const std::string& spec,
                     std::string& why);

  /// Puts x y z per atom onto frag; dummy atoms ("X") are skipped when the
  /// structure has no rows for them.  False, frag unchanged, with why set
  /// if the atom count fits neither way.
  bool apply(Fragment *frag, const std::vector<double>& xyz, std::string& why);

  /// A CREST protomer or solvent cluster frame has more atoms than the
  /// calculation's input: when xyz fits the trace's "n-El" row labels but
  /// not frag, rebuild frag's atoms from those labels (kept as a prefix if
  /// they match).  True if atoms were changed.
  bool adoptTraceAtoms(Fragment *frag, const PropTSVecTable *trace,
                       const std::vector<double>& xyz);
}

#endif
