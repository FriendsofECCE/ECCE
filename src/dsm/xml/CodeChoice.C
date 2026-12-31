#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <set>

#include "dsm/CodeChoice.H"
#include "dsm/CodeFactory.H"
#include "dsm/MachinePreferences.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "tdat/RefMachine.H"
#include "util/Ecce.H"
#include "util/PreferenceLabels.H"
#include "util/Preferences.H"
#include "util/Seed.H"

using std::string;
using std::vector;

static const char *const kKey = "Codes.Shown";
static const char *const kOffered = "Codes.Offered";  // rows of that choice
static const char *const kUpgraded = "Codes.Upgraded";  // upgradeOnce ran
static std::function<void()> g_listener;

void CodeChoice::setListener(std::function<void()> listener)
{
  g_listener = listener;
}

void CodeChoice::notify()
{
  if (g_listener) g_listener();
}

const vector<CodeEntry>& CodeChoice::known()
{
  static const vector<CodeEntry> list =
      ResourceDescriptor::getResourceDescriptor().getCodes("preferences");
  return list;
}

string CodeChoice::displayName(const string& code)
{
  for (const CodeEntry& i : known())
    if (i.code == code) return i.label;
  return CodeFactory::displayName(code);
}

string CodeChoice::labelOfPrefix(const string& prefix)
{
  auto plain = [](const string& s) {
    string out;
    for (unsigned char c : s)
      if (isalnum(c)) out += (char)tolower(c);
    return out;
  };
  for (const CodeEntry& i : known())
    if (plain(i.label) == prefix || plain(i.shortLabel) == prefix)
      return i.label;
  return prefix;
}

bool CodeChoice::registeredCode(const string& code)
{
  if (RefMachine::bundledCode(code, "localhost")) return true;
  return !MachinePreferences::itemsForCode(code).empty();
}

static const char *const kHand = "Codes.HandInstalled";  // packs then

static bool handInstalled(const string& code)
{
  static const vector<string> codes = Ecce::handInstalledCodes();
  return std::find(codes.begin(), codes.end(), code) != codes.end();
}

// Unasked, only ECCE's own programs are offered: a new user is not met with
// a dozen codes they do not have. A pack installed by hand (user or system
// layer), or a code whose description says nothing for the lists, is choice
// enough; the packs that come with ECCE are not.
static bool shownUnasked(const CodeEntry& e)
{
  return !e.given || RefMachine::bundledCode(e.code, "localhost") ||
         handInstalled(e.code);
}

// siteconfig/Codes: one line "Shown: ECCE-QM ORCA ...", or "Shown: all".
static bool siteList(vector<string>& out)
{
  std::ifstream in((string(Ecce::ecceHome()) + "/siteconfig/Codes").c_str());
  string line;
  while (in && std::getline(in, line)) {
    if (line.compare(0, 6, "Shown:") != 0) continue;
    std::istringstream words(line.substr(6));
    string w;
    while (words >> w) out.push_back(w);
    if (out.size() == 1 && out[0] == "all") {
      out.clear();
      for (const CodeEntry& i : CodeChoice::known()) out.push_back(i.code);
    }
    return true;
  }
  return false;
}

vector<string> CodeChoice::defaultShown()
{
  vector<string> out;
  if (siteList(out)) return out;
  for (const CodeEntry& i : known())
    if (shownUnasked(i)) out.push_back(i.code);
  return out;
}

// The stored list starts with a marker so that "nothing ticked" differs
// from "never chosen" even though an empty list reads back as absent.
bool CodeChoice::hasStoredChoice()
{
  vector<string> v;
  return Preferences(PrefLabels::GLOBALPREFFILE).getStringList(kKey, v) &&
         !v.empty() && v[0] == "chosen";
}

vector<string> CodeChoice::shownCodes()
{
  vector<string> v;
  if (Preferences(PrefLabels::GLOBALPREFFILE).getStringList(kKey, v) &&
      !v.empty() && v[0] == "chosen") {
    v.erase(v.begin());
    // A code that had no row when the choice was made was not unticked. A
    // choice older than the record had the codes with a place of their own.
    vector<string> offered;
    const bool recorded =
        Preferences(PrefLabels::GLOBALPREFFILE).getStringList(kOffered, offered);
    ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
    for (const CodeEntry& i : known()) {
      const bool asked = recorded ?
          std::find(offered.begin(), offered.end(), i.code) != offered.end() :
          rd.getListPlace(i.code, "preferences").list == "preferences";
      if (!asked && shownUnasked(i) &&
          std::find(v.begin(), v.end(), i.code) == v.end())
        v.push_back(i.code);
    }
    // The tick goes with a pack installed by hand: installed since the choice
    // ticks it, removed since takes it away. A choice older than the record
    // (no "packs" marker) keeps its ticks.
    vector<string> hand;
    if (Preferences(PrefLabels::GLOBALPREFFILE).getStringList(kHand, hand) &&
        !hand.empty() && hand[0] == "packs") {
      for (const CodeEntry& i : known()) {
        if (!i.given || RefMachine::bundledCode(i.code, "localhost")) continue;
        const bool was = std::find(hand.begin(), hand.end(), i.code) != hand.end();
        const bool now = handInstalled(i.code);
        auto at = std::find(v.begin(), v.end(), i.code);
        if (now && !was && at == v.end()) v.push_back(i.code);
        if (!now && was && at != v.end()) v.erase(at);
      }
    }
    return v;
  }
  return defaultShown();
}

bool CodeChoice::shown(const string& code)
{
  // A seed hides a code without unticking it (#953).
  if (Seed::hidesCode(code)) return false;
  bool listed = false;
  for (const CodeEntry& i : known()) listed = listed || i.code == code;
  if (!listed) return true;   // not a code this choice covers
  vector<string> v = shownCodes();
  return std::find(v.begin(), v.end(), code) != v.end();
}

vector<string> CodeChoice::hiddenCodes()
{
  vector<string> v = shownCodes(), out;
  for (const CodeEntry& i : known())
    // A code the seed hides is not one Preferences could bring back.
    if (std::find(v.begin(), v.end(), i.code) == v.end() &&
        !Seed::hidesCode(i.code))
      out.push_back(i.code);
  return out;
}

int CodeChoice::hiddenCount()
{
  return (int)hiddenCodes().size();
}

// Up to 9.7 an unasked user was offered every code of its list registered on
// a machine (site or user). Organizer.ExampleSet is written at the first
// start of every version since 9.4, and at this start only later, so it marks
// an earlier setup; MyMachines does not, as an administrator may write it.
void CodeChoice::upgradeOnce()
{
  string done;
  if (Preferences(PrefLabels::GLOBALPREFFILE).getString(kUpgraded, done) &&
      !done.empty())
    return;
  string earlier;
  Preferences("Organizer", false, 0).getString("Organizer.ExampleSet", earlier);
  vector<string> old, site;
  if (!earlier.empty() && !hasStoredChoice() && !siteList(site) &&
      Preferences("CodeUpgrade", true, 0).getStringList("Codes.Of970", old)) {
    vector<string> v = defaultShown();
    for (const CodeEntry& i : known())
      if (std::find(old.begin(), old.end(), i.code) != old.end() &&
          std::find(v.begin(), v.end(), i.code) == v.end() &&
          registeredCode(i.code))
        v.push_back(i.code);
    setShown(v);
  }
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  pref.setString(kUpgraded, "9.7");
  pref.saveFile();
}

void CodeChoice::setShown(const vector<string>& codes)
{
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  vector<string> v(1, "chosen");
  v.insert(v.end(), codes.begin(), codes.end());
  pref.setStringList(kKey, v);
  vector<string> offered;
  for (const CodeEntry& i : known()) offered.push_back(i.code);
  pref.setStringList(kOffered, offered);
  vector<string> hand(1, "packs");
  for (const CodeEntry& i : known())
    if (handInstalled(i.code)) hand.push_back(i.code);
  pref.setStringList(kHand, hand);
  pref.saveFile();
  if (g_listener) g_listener();
}

void CodeChoice::show(const string& code, bool on)
{
  vector<string> v = shownCodes();
  auto at = std::find(v.begin(), v.end(), code);
  if (on && at == v.end()) v.push_back(code);
  if (!on && at != v.end()) v.erase(at);
  setShown(v);
}

string CodeChoice::codeOfType(ResourceType* type)
{
  if (!type) return string();
  const string at = type->getApplicationType();
  for (const CodeEntry& i : known())
    if (i.code == at) return at;
  return string();
}

bool CodeChoice::typeShown(ResourceType* type)
{
  // A seed also names types that no code choice covers (MDStudy, Workflow).
  if (type && Seed::hidesCode(type->getApplicationType())) return false;
  const string code = codeOfType(type);
  return code.empty() || shown(code);
}

bool CodeChoice::typeNameShown(const string& typeName)
{
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == typeName) return typeShown(types[i]);
  return true;
}

string CodeChoice::moreLabel(int n)
{
  (void)n;
  return "To activate more codes, go to Edit > Preferences...";
}

string CodeChoice::barLabel(int n)
{
  return "+" + std::to_string(n) + " hidden";
}

string CodeChoice::moreTip(int n)
{
  return std::to_string(n) + (n == 1 ? " code is" : " codes are") +
         " hidden; tick " + (n == 1 ? "it" : "them") +
         " in Edit > Preferences > Codes";
}
