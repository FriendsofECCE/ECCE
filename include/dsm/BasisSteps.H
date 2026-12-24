#ifndef BASISSTEPS_HH
#define BASISSTEPS_HH

#include <string>
#include <vector>

#include "dsm/TGaussianBasisSet.H"

class EDSIGaussianBasisSetLibrary;
class Fragment;
class ICalculation;
class JCode;
class TGBSConfig;

/// Per-element and per-atom basis assignment shared by the Calculation
/// Editor and the commands, so both store exactly the same configuration.
namespace BasisSteps {

struct Step {
  std::string name;
  TGaussianBasisSet::GBSType type = TGaussianBasisSet::UnknownGBSType;
  /// Element symbols or atom names (H2); empty = the whole system.
  std::vector<std::string> targets;
};

/// Whether the ECP set has a core for the element (the library lists the
/// wider range of elements).
bool ecpHasCore(EDSIGaussianBasisSetLibrary& library, const std::string& name,
                const std::string& element);

/// Element symbols of the structure, and its atom names (H1, O1, ...).
std::vector<std::string> systemElements(Fragment *frag);
std::vector<std::string> atomNames(Fragment *frag);

/// The steps applied to a copy of `current` (may be 0), as the Calculation
/// Editor's basis choice does. Returns the new configuration, owned by the
/// caller, or 0 with `message` set. On success `message` may hold a note.
/// allSetName/Type is the "use for all atoms" set, updated when a step
/// covers the whole system.
TGBSConfig *apply(Fragment *frag, const JCode *code, TGBSConfig *current,
                  std::string& allSetName, TGaussianBasisSet::GBSType& allSetType,
                  const std::vector<Step>& steps, std::string& message);

/// A copy of `current` without the sets of these types on the targets (as in
/// Step), owned by the caller; the other elements keep all they have. 0 if
/// no target had such a set.
TGBSConfig *remove(Fragment *frag, TGBSConfig *current,
                   const std::vector<TGaussianBasisSet::GBSType>& types,
                   const std::vector<std::string>& targets);

/// Parses `Hg:def2-tzvpp,*:6-31++g**` (`*` = every element not named as an
/// element) against ECCE's orbital basis set library. False with one
/// sentence in `why` for a bad item, an unknown set (with the nearest
/// names) or an element or atom the structure does not have.
bool parseSpec(Fragment *frag, const std::string& spec,
               std::vector<Step>& steps, std::string& why);

/// parseSpec, apply and store on the calculation as the editor does
/// (automatic optimisation, coordinate system the code can take).
bool assignToCalc(ICalculation *calc, const std::string& spec,
                  std::string& why);

}  // namespace BasisSteps

#endif
