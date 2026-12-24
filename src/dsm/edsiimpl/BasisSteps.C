#include <algorithm>
#include <map>
#include <set>

#include "dsm/BasisSteps.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/GBSAssign.H"
#include "dsm/GBSRules.H"
#include "dsm/ICalculation.H"
#include "dsm/JCode.H"
#include "dsm/TGBSConfig.H"
#include "dsm/TGBSGroup.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TTheory.H"
#include "util/ErrMsg.H"
#include "util/STLUtil.H"

using std::make_pair;
using std::map;
using std::pair;
using std::string;
using std::vector;

namespace {

string lower(string s)
{
  for (char& c : s) c = (char)tolower((unsigned char)c);
  return s;
}

size_t editDistance(const string& a, const string& b)
{
  vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
  for (size_t j = 0; j <= b.size(); j++) prev[j] = j;
  for (size_t i = 1; i <= a.size(); i++) {
    cur[0] = i;
    for (size_t j = 1; j <= b.size(); j++)
      cur[j] = std::min(std::min(prev[j], cur[j - 1]) + 1,
                        prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1));
    prev = cur;
  }
  return prev[b.size()];
}

// Up to three of `names` closest to `want`, as ", did you mean A, B?".
string nearestOf(const string& want, const vector<string>& names)
{
  vector<pair<size_t, string> > ranked;
  for (const string& n : names)
    ranked.push_back(make_pair(editDistance(lower(want), lower(n)), n));
  std::stable_sort(ranked.begin(), ranked.end(),
      [](const pair<size_t, string>& x, const pair<size_t, string>& y) {
        return x.first < y.first; });
  string out;
  for (size_t i = 0; i < ranked.size() && i < 3; i++)
    out += (i ? ", " : "") + ranked[i].second;
  return out.empty() ? out : "; nearest: " + out;
}

string nearest(const string& want, const vector<string>& system,
               const vector<string>& atoms)
{
  vector<string> all = system;
  all.insert(all.end(), atoms.begin(), atoms.end());
  return nearestOf(want, all);
}


// A simple (one group) or empty configuration as one group per element,
// each keeping the sets it had, as the Basis Set Tool's Element mode does.
// An aggregate's ECP part comes back for every element, empty where the
// element has no core (as in GBSAssign::assign); drop it there.
void dropEmptyEcp(vector<TGaussianBasisSet*>& list, const string& element)
{
  for (size_t i = 0; i < list.size();) {
    if (list[i]->p_type == TGaussianBasisSet::ecp &&
        !list[i]->p_contractions.count(element)) {
      delete list[i];
      list.erase(list.begin() + i);
    } else {
      i++;
    }
  }
}

void splitToElements(TGBSConfig *config, EDSIGaussianBasisSetLibrary& library,
                     const vector<string>& elements, bool hadSets)
{
  vector<string> orbitals;
  vector<GBSKey> aux;
  if (hadSets) {
    string gname = config->groupTagOfHeaviestElement();
    vector<string> *o = config->getOrbitalGBSIdentifiers(gname);
    vector<GBSKey> *a = config->getAuxGBSIdentifiers(gname);
    if (o) orbitals = *o;
    if (a) aux = *a;
    delete o;
    delete a;
  }
  config->removeAllGroups();
  for (const string& el : elements) {
    TGBSGroup *group = new TGBSGroup();
    for (const string& o : orbitals) {
      vector<TGaussianBasisSet*> list = library.lookup(
          o.c_str(), TGaussianBasisSet::UnknownGBSType, el.c_str());
      dropEmptyEcp(list, el);
      if (!list.empty()) group->insertOrbitalGBS(o, list, true);
    }
    for (const GBSKey& a : aux) {
      if (a.name.find("appendedFunction") != string::npos) continue;
      vector<TGaussianBasisSet*> list =
          library.lookup(a.name.c_str(), a.type, el.c_str());
      dropEmptyEcp(list, el);
      if (!list.empty()) group->insertGBS(new TGaussianBasisSet(*list[0]), true);
      for (TGaussianBasisSet *g : list) delete g;
    }
    config->insertGBSGroup(el, group);
  }
  config->type(TGBSConfig::element);
}

// One group per element, without those of elements the system has lost.
void splitGroups(TGBSConfig *config, const vector<string>& system)
{
  config->splitGroups();
  if (config->type() != TGBSConfig::element) return;
  vector<string> gone;
  for (const auto& g : *config)
    if (std::find(system.begin(), system.end(), g.first) == system.end())
      gone.push_back(g.first);
  for (const string& tag : gone) config->removeGBSGroup(tag);
}

string joinNames(const vector<string>& v)
{
  string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? ", " : "") + v[i];
  return s;
}

}  // namespace

namespace {

}  // namespace

// An ECP set lists only the elements that have a core in it (Def2-ECP starts
// at Rb), so the library's own element list is too wide for it.
bool BasisSteps::ecpHasCore(EDSIGaussianBasisSetLibrary& library, const string& name,
                const string& element)
{
  if (!library.isSupported(name, TGaussianBasisSet::ecp, element))
    return false;
  vector<TGaussianBasisSet*> sets = library.lookup(
      name.c_str(), TGaussianBasisSet::ecp, element.c_str());
  bool core = false;
  for (TGaussianBasisSet *g : sets) {
    core = core || g->p_contractions.find(element) != g->p_contractions.end();
    delete g;
  }
  return core;
}


vector<string> BasisSteps::systemElements(Fragment *frag)
{
  vector<string> out;
  if (!frag) return out;
  TGBSConfigTags tags(frag->uniqueTagStr().c_str());
  for (size_t i = 0; i < tags.size(); i++) out.push_back(tags[i]);
  return out;
}


vector<string> BasisSteps::atomNames(Fragment *frag)
{
  vector<string> out;
  if (!frag) return out;
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    TAtm *atom = frag->atomRef(i);
    if (!atom || atom->atomicSymbol() == "X") continue;
    // TAtm pads names to 4 characters; a target is typed without the blanks.
    string name = atom->atomName();
    STLUtil::stripLeadingAndTrailingWhiteSpace(name);
    if (!name.empty()) out.push_back(name);
  }
  return out;
}


TGBSConfig *BasisSteps::apply(Fragment *frag, const JCode *code, TGBSConfig *current,
                              string& allSetName,
                              TGaussianBasisSet::GBSType& allSetType,
                              const vector<Step>& steps, string& message)
{
  message.clear();
  if (!frag || !code || steps.empty()) {
    message = "You must have a chemical system defined before you can set up "
              "a basis set.";
    return 0;
  }
  vector<string> system = systemElements(frag);
  vector<string> atoms = atomNames(frag);
  // each target as (tag, element)
  vector<vector<pair<string, string> > > targets(steps.size());
  bool perAtom = false;
  for (size_t s = 0; s < steps.size(); s++) {
    vector<string> want = steps[s].targets.empty() ? system : steps[s].targets;
    for (const string& t : want) {
      if (std::find(system.begin(), system.end(), t) != system.end()) {
        targets[s].push_back(make_pair(t, t));
      } else if (std::find(atoms.begin(), atoms.end(), t) != atoms.end()) {
        TGBSConfigTags sym(t.c_str());
        targets[s].push_back(make_pair(t, sym.size() ? sym[0] : t));
        perAtom = true;
      } else {
        message = t + " is not in this chemical system" + nearest(t, system, atoms);
        return 0;
      }
    }
  }
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary library(central.getDefaultBasisSetLibrary());
  const Step& first = steps[0];
  bool orbital = first.type <= TGaussianBasisSet::DFTOrbital;
  string tag = frag->uniqueTagStr();
  TGBSConfig *config;

  if (steps.size() == 1 && orbital && !perAtom &&
      targets[0].size() == system.size()) {
    config = new TGBSConfig;
    config->insertGBSGroup(tag, new TGBSGroup());
    GBSAssign::Result res = GBSAssign::assign(library, config, tag, first.name,
                                              first.type, false);
    if (res.severity == GBSAssign::ERROR || !res.group) {
      delete config;
      message = res.message;
      return 0;
    }
    if (first.targets.empty()) {
      allSetName = first.name;
      allSetType = first.type;
    }
  } else {
    bool hadSets = current && !current->isEmpty();
    config = current ? new TGBSConfig(*current) : new TGBSConfig;
    if (hadSets) splitGroups(config, system);
    if ((config->type() != TGBSConfig::element &&
         config->type() != TGBSConfig::atom) || config->size() < system.size())
      splitToElements(config, library, system, hadSets);
    if (perAtom) config->type(TGBSConfig::atom);
    vector<string> skipped;
    vector<const Step*> orbitalSteps;
    bool anyEcp = false;
    int done = 0;
    for (size_t s = 0; s < steps.size(); s++) {
      const Step& st = steps[s];
      bool orb = st.type <= TGaussianBasisSet::DFTOrbital;
      anyEcp = anyEcp || st.type == TGaussianBasisSet::ecp;
      if (orb) orbitalSteps.push_back(&st);
      for (const auto& te : targets[s]) {
        const string& t = te.first;
        const string& el = te.second;
        bool covered = library.isSupported(st.name, st.type, el) &&
            (st.type != TGaussianBasisSet::ecp ||
             ecpHasCore(library, st.name, el));
        if (!covered) {
          if (orb) {
            delete config;
            message = "Basis set " + st.name + " does not cover " + t;
            return 0;
          }
          skipped.push_back(t);
          continue;
        }
        if (t != el && config->find(t) == config->end()) {
          TGBSGroup *base = config->findGroup(el);
          config->insertGBSGroup(t, base ? new TGBSGroup(*base)
                                         : new TGBSGroup());
        }
        GBSAssign::Result res = GBSAssign::assign(library, config, t, st.name,
                                                  st.type, false);
        if (res.severity == GBSAssign::ERROR || !res.group) {
          delete config;
          message = res.message;
          return 0;
        }
        done++;
        if (t != el) {
          // remember which atom this is, so a changed molecule can't pass
          // the set on to another atom
          TGBSGroup *ag = config->findGroup(t);
          for (size_t i = 0; ag && i < frag->numAtoms(); i++) {
            TAtm *atom = frag->atomRef(i);
            string an = atom ? atom->atomName() : string();
            STLUtil::stripLeadingAndTrailingWhiteSpace(an);
            if (an == t) {
              ag->atomIdentity((int)i, atom->atomicSymbol());
              break;
            }
          }
        }
      }
    }
    if (!done) {
      delete config;
      message = first.name + " does not cover " + joinNames(skipped);
      return 0;
    }
    // The editor clears a basis with an element left out as inconsistent,
    // so an element without its own set takes the "all atoms" set, else the
    // set just assigned, if that covers it.
    vector<pair<string, TGaussianBasisSet::GBSType> > candidates;
    if (!allSetName.empty())
      candidates.push_back(make_pair(allSetName, allSetType));
    for (size_t i = orbitalSteps.size(); i-- > 0;)
      candidates.push_back(make_pair(orbitalSteps[i]->name,
                                     orbitalSteps[i]->type));
    vector<string> took, missing;
    string tookName;
    for (const string& el : system) {
      TGBSGroup *g = config->findGroup(el);
      vector<const TGaussianBasisSet*> *sets = g ? g->getOrbitalGBSList() : 0;
      bool has = sets && !sets->empty();
      delete sets;
      if (has) continue;
      bool filled = false;
      for (const auto& c : candidates) {
        if (library.isSupported(c.first, c.second, el) &&
            GBSAssign::assign(library, config, el, c.first, c.second,
                              false).group) {
          took.push_back(el);
          tookName = c.first;
          filled = true;
          break;
        }
      }
      if (!filled) missing.push_back(el);
    }
    if (!missing.empty()) {
      delete config;
      message = "Also choose a basis set for " + joinNames(missing) +
                " (the elements need one each).";
      return 0;
    }
    if (!took.empty())
      message = joinNames(took) + " took " + tookName + " for now.";
    if (!skipped.empty())
      message += (message.empty() ? "" : "\n") + ("Not covered by " +
                                                   first.name + ": " +
                                                   joinNames(skipped));
    if (anyEcp) {
      ErrMsg errs;
      errs.flush();
      GBSRules::checkECPCoverage(config);
      if (errs.check("EE_ECP_COVERAGE")) {
        message += (message.empty() ? "" : "\n") +
                   errs.messageText("EE_ECP_COVERAGE");
        errs.flush("EE_ECP_COVERAGE");
      }
    }
  }
  return config;
}


TGBSConfig *BasisSteps::remove(Fragment *frag, TGBSConfig *current,
                               const vector<TGaussianBasisSet::GBSType>& types,
                               const vector<string>& targets)
{
  if (!current) return 0;
  TGBSConfig *config = new TGBSConfig(*current);
  const vector<string> system = systemElements(frag);
  auto chosen = [&](const string& t) {
    return std::find(targets.begin(), targets.end(), t) != targets.end(); };
  bool everything = targets.empty() ||
      std::all_of(system.begin(), system.end(), chosen);
  if (!everything) {
    // A group of several elements is the set of all of them: the chosen
    // ones need their own before anything is taken from them.
    config->splitGroups();
    for (size_t i = 0; frag && i < frag->numAtoms(); i++) {
      TAtm *atom = frag->atomRef(i);
      if (!atom) continue;
      string name = atom->atomName(), el = atom->atomicSymbol();
      STLUtil::stripLeadingAndTrailingWhiteSpace(name);
      if (!chosen(name) || chosen(el) || name == el ||
          config->find(name) != config->end()) continue;
      TGBSConfig::iterator base = config->find(el);
      if (base == config->end() || !base->second) continue;
      TGBSGroup *own = new TGBSGroup(*base->second);
      own->atomIdentity((int)i, el);
      config->insertGBSGroup(name, own);
      config->type(TGBSConfig::atom);
    }
  }
  bool any = false;
  for (auto& g : *config) {
    if (!g.second) continue;
    if (!everything && !chosen(g.first)) {
      // An element named as a target also covers its atoms' own groups.
      TGBSConfigTags sym(g.first.c_str());
      string el = !g.second->atomElement().empty() ? g.second->atomElement()
                  : sym.size() ? sym[0] : g.first;
      if (!chosen(el)) continue;
    }
    for (TGaussianBasisSet::GBSType t : types)
      if (g.second->removeGBS(t)) any = true;
  }
  if (any) return config;
  delete config;
  return 0;
}


bool BasisSteps::parseSpec(Fragment *frag, const string& spec,
                           vector<Step>& steps, string& why)
{
  steps.clear();
  vector<string> system = systemElements(frag), atoms = atomNames(frag);
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary library(central.getDefaultBasisSetLibrary());
  // every orbital set of the library: lower-case name -> (name, type)
  map<string, pair<string, TGaussianBasisSet::GBSType> > sets;
  vector<string> setNames;
  for (int t = TGaussianBasisSet::pople; t <= TGaussianBasisSet::DFTOrbital; t++) {
    vector<const char*> *names = library.gbsNameList(
        (TGaussianBasisSet::GBSType)t);
    if (!names) continue;
    for (const char *n : *names)
      if (n && !sets.count(lower(n))) {
        sets[lower(n)] = make_pair(string(n), (TGaussianBasisSet::GBSType)t);
        setNames.push_back(n);
      }
    delete names;
  }
  vector<Step> star, rest;
  vector<string> namedElements;
  size_t at = 0;
  while (at <= spec.size()) {
    size_t comma = spec.find(',', at);
    if (comma == string::npos) comma = spec.size();
    string item = spec.substr(at, comma - at);
    at = comma + 1;
    size_t colon = item.find(':');
    if (colon == string::npos || colon == 0 || colon + 1 == item.size()) {
      why = "\"" + item + "\" is not ELEMENT:SET (for example Hg:def2-tzvpp,*:6-31G*).";
      return false;
    }
    string target = item.substr(0, colon), setName = item.substr(colon + 1);
    auto found = sets.find(lower(setName));
    if (found == sets.end()) {
      why = "No basis set called " + setName + " in ECCE's library" +
            nearestOf(setName, setNames) + ".";
      return false;
    }
    Step st;
    st.name = found->second.first;
    st.type = found->second.second;
    if (target == "*") {
      star.push_back(st);
      continue;
    }
    // Set names are read in any case, so elements and atoms are too ("o:cc-pvdz").
    // An exact spelling comes first: atoms may be called CA and Ca.
    auto exact = [&](const vector<string>& all) {
      return std::find(all.begin(), all.end(), target) != all.end(); };
    if (!exact(system) && !exact(atoms)) {
      bool matched = false;
      for (const vector<string> *all : {&system, &atoms})
        for (const string& known : *all)
          if (!matched && lower(known) == lower(target)) {
            target = known;
            matched = true;
          }
    }
    bool isElement = std::find(system.begin(), system.end(), target) != system.end();
    if (!isElement && std::find(atoms.begin(), atoms.end(), target) == atoms.end()) {
      why = target + " is not in this chemical system" +
            nearest(target, system, atoms) + ".";
      return false;
    }
    if (isElement) namedElements.push_back(target);
    st.targets.push_back(target);
    rest.push_back(st);
  }
  // `*` goes first so a named element or atom overrides it.
  for (Step& s : star) {
    for (const string& e : system)
      if (std::find(namedElements.begin(), namedElements.end(), e) ==
          namedElements.end()) s.targets.push_back(e);
    if (!s.targets.empty()) steps.push_back(s);
  }
  steps.insert(steps.end(), rest.begin(), rest.end());
  if (steps.empty()) why = "No basis set given.";
  return !steps.empty();
}


bool BasisSteps::assignToCalc(ICalculation *calc, const string& spec,
                              string& why)
{
  Fragment *frag = calc->fragment();
  const JCode *code = calc->application();
  if (!frag || !code) {
    delete frag;
    why = "The calculation has no structure or code.";
    return false;
  }
  vector<Step> steps;
  if (!parseSpec(frag, spec, steps, why)) {
    delete frag;
    return false;
  }
  TGBSConfig *current = calc->gbsConfig();
  string allName;
  TGaussianBasisSet::GBSType allType = TGaussianBasisSet::UnknownGBSType;
  TGBSConfig *config = apply(frag, code, current, allName, allType, steps, why);
  delete current;
  delete frag;
  if (!config) return false;
  TTheory *theory = calc->theory();
  GBSRules::autoOptimize(config, code, theory);
  delete theory;
  GBSRules::enforceCodeCoordSys(config, code);
  if (!calc->gbsConfig(config)) {
    why = "The basis set could not be stored.";
    delete config;
    return false;
  }
  return true;
}
