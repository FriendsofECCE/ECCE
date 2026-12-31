#ifndef CODECHOICE_HH
#define CODECHOICE_HH
/////////////////////////////////////////////////////////////////////////////
// Class: CodeChoice
//
// Which codes a user is offered when making a NEW calculation (#1049):
// File > New, right-click New, Continue in Another Code, the workflow view
// and the Calculation Editor's code bar all filter through this one class.
// Existing calculations of a hidden code are never affected.
//
// The choice is per user (EcceGlobal "Codes.Shown", a string list).  With no
// stored choice the default is ECCE's own programs (ECCE-QM, -SE, -MD, -PW,
// MLP) and hand-installed packs, or the site's list (siteconfig/Codes).
// Installing a pack by hand ticks its codes; removing it takes the tick away.
/////////////////////////////////////////////////////////////////////////////

#include <functional>
#include <string>
#include <vector>

#include "dsm/CodeEntry.H"

class ResourceType;

class CodeChoice
{
  public:
    // Every supported code, in the order of its <ListPlace list="preferences">.
    static const std::vector<CodeEntry>& known();
    static std::string displayName(const std::string& code);
    // The label for a folder name's first word ("ecceqm"); else the word.
    static std::string labelOfPrefix(const std::string& prefix);

    static bool shown(const std::string& code);
    static std::vector<std::string> shownCodes();
    static std::vector<std::string> hiddenCodes();
    static int hiddenCount();

    static std::vector<std::string> defaultShown();
    static bool registeredCode(const std::string& code);
    static bool hasStoredChoice();

    // Once per user, at start before this start registers the machine: a
    // user of an earlier version who never chose keeps the codes that
    // version offered unasked (data/client/config/CodeUpgrade).
    static void upgradeOnce();

    static void setShown(const std::vector<std::string>& codes);
    static void show(const std::string& code, bool on = true);

    // False for a type that makes a new calculation of a hidden code.
    static bool typeShown(ResourceType* type);
    // Same, for a resource type given by its name ("orca_es").
    static bool typeNameShown(const std::string& typeName);
    // The last list entry: "To activate more codes, go to Edit > Preferences...",
    // and the editor bar's "+9 hidden".
    static std::string moreLabel(int count);
    static std::string barLabel(int count);
    static std::string moreTip(int count);

    // Called after the choice changes, so a menu built earlier can be rebuilt.
    static void setListener(std::function<void()> listener);
    // Calls the listener: something else changed what is shown (a seed).
    static void notify();

    // The code a ResourceType makes calculations of, "" for other types.
    static std::string codeOfType(ResourceType* type);
};

#endif
