#ifndef SERIES_HH
#define SERIES_HH

#include <string>
#include <utility>
#include <vector>

class EcceURL;

/**
 * A series (#621): one calculation's setup applied to a list of structures,
 * one new calculation each.  Used by ecce-series and the Organizer's
 * "New series from this...".  No wx.
 */
class Fragment;

namespace Series {

  /// "file.xyz" or a calculation's URL; charge and multiplicity from the
  /// xyz comment line ("charge=1 mult=3") or the defaults, or from the
  /// calculation.
  struct Outcome {
    std::string name;
    std::string url;      // the new calculation, "" when not made
    bool ok;
    std::string note;     // why not, or a warning
    Outcome() : ok(false) {}
  };

  /// defaultCharge/defaultMult apply to an xyz without its own; a
  /// multiplicity of 0 takes the lowest one the electron count allows.
  /// Each new calculation is the template copied under folder with the
  /// structure's name (code, theory, run type, details, basis set and launch
  /// settings are kept), its results dropped, the basis set rebuilt from the
  /// template's basis name when the elements differ, and its deck generated.
  /// A non-empty basis ("Hg:def2-tzvpp,*:6-31G*", see BasisSteps.H) is then
  /// assigned per element or atom, as the editor does.  Each of settings
  /// (key, value) replaces a stored setting of the template (SetupParams key)
  /// before the deck is written; a key the template does not store makes
  /// nothing and the note lists the template's keys.
  typedef std::vector<std::pair<std::string, std::string> > Settings;
  std::vector<Outcome> make(const EcceURL& templ, const EcceURL& folder,
                            const std::vector<std::string>& sources,
                            int defaultCharge = 0, int defaultMult = 0,
                            const std::string& nameSuffix = "",
                            const std::string& basis = "",
                            const Settings& settings = Settings());

  /// "Follow-up Calculations > Fukui Calculations" (#802): two single points at
  /// the final geometry and level of a finished calculation, one with an
  /// electron more and one with an electron fewer, named after it with
  /// Fukui::ADDED_SUFFIX and REMOVED_SUFFIX.  Ready, not launched.  Each
  /// note says the charge and the multiplicity.
  std::vector<Outcome> makeFukui(const EcceURL& calc);

  /// The template copied to `target` with `frag` (the caller's) as its structure
  /// and `mult` as its multiplicity, as make() does for one source.  For a series
  /// whose structure is built rather than loaded: a docking series keeps the
  /// template's receptor and search box and changes only the ligand (#1373).
  /// With writeDeck false the copy is left Created and no deck is written, for a
  /// caller that has still to change its settings -- a deck written from the
  /// template's would name the template's ligand atoms, not the copy's; the
  /// caller writes it with makeReady once the settings are its own.
  Outcome fromTemplate(const EcceURL& templ, const EcceURL& target,
                       Fragment *frag, int mult, bool writeDeck = true);

  /// "Tools > New Calculations in Another Code": the first calculation, of the code
  /// with resource type typeName, from one source's final structure, charge
  /// and multiplicity, named source + suffix.  Not Ready: the user sets it up.
  Outcome first(const std::string& typeName, const EcceURL& folder,
                const std::string& source, const std::string& nameSuffix);

  /// "Follow-up Calculations > Refine Ensemble": a calculation of the code that offers
  /// the run type "Refine Ensemble (Energy)", next to `source` (a stored conformer,
  /// protomer or tautomer ensemble), named source + "_refine", with the lowest
  /// member's structure and a stored link to `source`; DeckWriter stages the members
  /// from the link on every Save.  With a template (an ECCE-QM calculation) the setup is
  /// the template's and the deck is written, Ready; without, the calculation is left
  /// for the Calculation Editor.
  Outcome refineEnsemble(const EcceURL& source, const EcceURL& templ);

  /// True when `source` is a stored calculation with an ensemble to refine.
  bool hasEnsemble(const EcceURL& source);

  /// A source's final structure (a calculation, a GROMACS run's final frame
  /// or an .xyz file), named source + suffix; 0 with why when there is none.
  /// The caller deletes it.
  Fragment *structure(const std::string& source, const std::string& nameSuffix,
                      std::string& name, std::string& why);

  /// Generate the deck of a calculation and set it Ready (true when it is).
  bool makeReady(const EcceURL& calcUrl, std::string& why);
}

#endif
