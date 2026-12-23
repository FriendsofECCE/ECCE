/**
 * @file
 *
 * Fukui functions and the dual descriptor (#802): where a molecule takes up
 * an electron (f+) and where it gives one away (f-).  Electrons per bohr^3.
 * No wx.
 */
#ifndef FUKUI_HH
#define FUKUI_HH

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "tdat/DensityPlane.H"

class Fragment;
class IPropCalculation;

namespace Fukui
{
  using std::string;
  using std::vector;

  enum Kind {
    PLUS_LUMO,    ///< frontier orbital approximation: |LUMO|^2
    MINUS_HOMO,   ///< frontier orbital approximation: |HOMO|^2
    PLUS,         ///< rho(N+1) - rho(N)
    MINUS,        ///< rho(N) - rho(N-1)
    DUAL          ///< f+ - f-
  };

  /** Names of the kinds: `field` is the surface's type, `option` the one
   *  ecce-density-field takes. */
  struct Name { Kind kind; const char *field; const char *option; };
  const vector<Name>& names();
  /** False when `field` (or option) is no Fukui function. */
  bool kindOf(const string& name, Kind& kind);
  const char *nameOf(Kind kind);
  /** Where a surface is drawn at first, electrons per bohr^3. */
  const double ISOVALUE = 0.005;
  bool needsAdded(Kind kind);
  bool needsRemoved(Kind kind);

  /** The calculations with one electron more and one fewer are named after
   *  the calculation, with these endings, in its folder. */
  const char *const ADDED_SUFFIX = "_electron_added";
  const char *const REMOVED_SUFFIX = "_electron_removed";
  /** Those calculations, once they have orbitals; 0 where there is none. */
  IPropCalculation *addedOf(IPropCalculation *calc);
  IPropCalculation *removedOf(IPropCalculation *calc);

  /** Multiplicity after one electron is added or removed: the lowest that is
   *  one step away, so a singlet gives a doublet and a doublet a singlet. */
  int ionMultiplicity(int multiplicity);

  class Function
  {
    public:
      /**
       * `added` and `removed` are the calculations with one electron more and
       * one fewer; only those `kind` needs are read.  Refused, with the
       * reason in `complaint`, when an electron count or a geometry does not
       * fit.  `shown` as for Evaluator::build.
       */
      bool build(Kind kind, IPropCalculation *calc, IPropCalculation *added,
                 IPropCalculation *removed, const Fragment *shown = 0);
      /** At a point, Angstrom, stored frame. */
      double value(double x, double y, double z) const;
      const DensityPlane::Evaluator& neutral() const { return *p_n; }
      /** "MO 9", or "MO 20, 21 (equal energies, averaged)". */
      string orbitalText() const;

      string complaint;

    private:
      Kind p_kind = PLUS_LUMO;
      std::shared_ptr<DensityPlane::Evaluator> p_n, p_added, p_removed;
      vector< std::pair<int, bool> > p_orbitals;   // 1-based number, beta
      vector<char> p_needA, p_needB;
      bool frontier(bool lumo);
  };

  /** Fukui functions summed up per atom, from one kind of atomic charges:
   *  f+ = q(N) - q(N+1), f- = q(N-1) - q(N). */
  struct Condensed
  {
    string charges;               ///< "Mulliken", "CHELPG", ...
    vector<string> atoms;         ///< "C1", "O2", ...
    vector<double> plus, minus;   ///< empty when that calculation is absent
  };
  /** One entry for every kind of charge the given calculations share.
   *  `added` or `removed` may be 0. */
  vector<Condensed> condensed(IPropCalculation *calc, IPropCalculation *added,
                              IPropCalculation *removed);
  /** A plain text table of `c`. */
  string table(const Condensed& c);
  /** One line: the atom with the largest f+ and the one with the largest f-. */
  string summary(const Condensed& c);
  /** One line for `kind` (PLUS, MINUS or DUAL), the largest values first:
   *  "C1 0.41, O2 0.25", at most `most` atoms and then how many are left out.
   *  Empty when a calculation it needs is absent. */
  string atomLine(const Condensed& c, Kind kind, size_t most = 12);
}

#endif
