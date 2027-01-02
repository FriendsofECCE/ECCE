// Reading the energy, code, method and basis set of a calculation.
#include "CompareEnergies.H"


#include "dsm/BandTop.H"
#include "dsm/CodeFactory.H"
#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/TGBSConfig.H"
#include "dsm/VDoc.H"
#include "tdat/DensityFitting.H"
#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/PropString.H"
#include "tdat/PropValue.H"
#include "tdat/PropVector.H"
#include "tdat/SpinMult.H"
#include "tdat/TAtm.H"
#include "tdat/TTheory.H"
#include "util/EcceURL.H"
#include "util/ThermoRun.H"
#include "util/VibFrequency.H"

#include <sstream>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using std::string;
using std::vector;

namespace {

// The properties a final energy is made of, read only where they can exist.
// Every folder row asks for them, and a missing one costs a failed read and,
// for a path's energies, a copy of the whole results.h5 (#1299).
class EnergyReader
{
  public:
    explicit EnergyReader(PropertyTask *task)
      : p_task(task), p_stored(task->storedPropertyNames())
    {
      // No listing, or the one "scalars" document of an old calculation.
      p_askAll = p_stored.empty() || p_stored.count("scalars");
      // results.h5 alone holds a scan or IRC only where the traces were
      // taken out of the store, and never for a single-structure run type.
      static const std::set<string> noPath = {"Energy", "Gradient",
          "Vibration", "Polarizability", "Magnetic", "Property", "ESP"};
      const string type = task->getProp(VDoc::getEcceNamespace() + ":runtype");
      p_pathInFile = type == "IRC" ||
          (!noPath.count(type) && !p_stored.count("GEOMTRACE") &&
           !p_stored.count("TEVEC"));
    }
    TProperty *value(const char *key) const
    {
      return p_askAll || p_stored.count(key) ? p_task->getProperty(key) : 0;
    }
    PropVector *path(const char *key) const
    {
      return dynamic_cast<PropVector*>(
          p_pathInFile ? p_task->getProperty(key) : value(key));
    }

  private:
    PropertyTask *p_task;
    std::set<string> p_stored;
    bool p_askAll, p_pathInFile;
};

}

FinalEnergy finalEnergyOf(PropertyTask *task)
{
  FinalEnergy r;
  if (!task) return r;
  const EnergyReader read(task);
  // An IRC's result is its TS: the energy at reaction coordinate 0 (the
  // last SCF is an arbitrary end of the path, and G16 prints no TE).
  PropVector *ircE = read.path("IRCENERGY");
  PropVector *ircC = read.path("IRCCOORD");
  const int at = ircE && ircC
      ? pathResultPoint(task->getProp(VDoc::getEcceNamespace() + ":runtype"),
                        ircC->values(), ircE->values()) : -1;
  // No fall back to TE: the last SCF of a band belongs to an arbitrary image.
  if (at == PATH_NO_BARRIER) {
    r.none = bandNoTopText();
    return r;
  }
  if (at >= 0) {
    r.found = true;
    r.ts = true;
    r.value = ircE->values()[at];
    r.units = "Hartree";
    return r;
  }
  // MOPAC's TE is its heat of formation, so it is named as such.
  TProperty *hof = read.value("HFENERGY");
  TProperty *te = hof ? 0 : read.value("TE");
  // In a relaxed scan TE is whichever SCF the code printed last; the
  // result is the last point's optimised energy.
  PropVector *scan = read.path("SCANENERGY");
  const bool scanned = scan && !scan->values().empty();
  TProperty *e = hof ? hof : te;
  if (!e && !scanned) return r;
  r.found = true;
  r.scanned = scanned;
  r.heat = !scanned && hof;
  r.value = scanned ? scan->values().back() : e->scalarize();
  r.units = scanned ? "Hartree" : e->units();
  return r;
}

namespace {
double valueOf(PropertyTask *t, const char *key, bool *have)
{
  PropValue *p = dynamic_cast<PropValue*>(t->getProperty(key));
  *have = p != 0;
  return p ? p->value() : 0;
}
}

EnergyTerm gatherEnergyTerm(const string& url, int coeff)
{
  EnergyTerm s;
  s.coeff = coeff;
  s.state.name = url;
  s.url = url;
  PropertyTask *t = url.empty() ? 0 : EDSIFactory::getPropertyTask(EcceURL(url));
  if (!t) {
    s.state.problem = "the calculation cannot be read.";
    return s;
  }
  s.state.name = t->getName();
  s.code = CodeFactory::displayName(t->getProp(VDoc::getEcceNamespace() + ":application"));
  const FinalEnergy fe = finalEnergyOf(t);
  if (!fe.none.empty()) s.state.problem = fe.none + ".";
  else if (!fe.found) s.state.problem = "it has no final energy.";
  else if (!finalEnergyHartree(fe, &s.state.energy))
    s.state.problem = "its energy is in " + fe.units + ", which cannot be converted.";
  s.heat = fe.heat;
  s.scanned = fe.scanned;

  bool z, h, g, tt;
  const double zpe = valueOf(t, "EZEROPT", &z);
  const double enth = valueOf(t, "ENTHALPY", &h);
  const double gibbs = valueOf(t, "EGIBBS", &g);
  const double temp = valueOf(t, "THERMOTEMP", &tt);
  if (z && h && g) {
    s.state.thermo = true;
    s.state.zpe = zpe;
    s.state.enthalpy = enth;
    s.state.gibbs = gibbs;
    s.state.temperature = tt ? temp : 0;
  }
  PropVector *freq = dynamic_cast<PropVector*>(t->getProperty("VIBFREQ"));
  if (freq)
    for (double f : freq->values())
      if (VibFrequency::isImaginary(f)) s.imaginary++;
  PropString *sm = dynamic_cast<PropString*>(t->getProperty("SOLVMODEL"));
  if (sm) s.state.solvent = sm->value();

  ICalculation *c = dynamic_cast<ICalculation*>(t);
  if (c) {
    TTheory *th = c->theory();
    if (th) {
      s.state.method = th->toConciseString();
      delete th;
    }
    TGBSConfig *gbs = c->gbsConfig();
    if (gbs) {
      s.state.basis = gbs->name();
      delete gbs;
    }
    s.state.multiplicity = SpinMult::toString(c->spinMultiplicity());
    GUIValues *gv = c->guiparams();
    // Each code's theory dialog keeps dispersion under its own section
    // (SCF, DFT, ...); a greyed-out setting was not used by the run.
    if (gv)
      for (const auto& kv : *gv)
        if (kv.second && kv.second->m_sensitive && kv.first.compare(0, 10, "ES.Theory.") == 0 &&
            kv.first.size() > 11 && kv.first.compare(kv.first.size() - 11, 11, ".Dispersion") == 0) {
          s.dispersion = kv.second->getValueAsString();
          break;
        }
    GUIValue *xc = gv ? gv->get("ES.Theory.DFT.XCFunctionals") : 0;
    if (xc && xc->m_sensitive) s.xc = xc->getValueAsString();
    s.state.method += densityFittingNote(gv);
    if (!s.xc.empty()) s.xc += densityFittingNote(gv);
    delete gv;
    Fragment *frag = c->fragment();
    if (frag) {
      s.state.charge = frag->charge();
      vector<TAtm*> *atoms = frag->atoms();
      if (atoms) {
        for (size_t i = 0; i < atoms->size(); i++)
          s.atoms[(*atoms)[i]->atomicSymbol()]++;
        delete atoms;
      }
      delete frag;
    }
  }
  return s;
}

vector<EnergyTerm> gatherSide(const string& spec)
{
  vector<EnergyTerm> out;
  const vector<std::pair<string, int> > terms = parseSide(spec);
  for (size_t i = 0; i < terms.size(); i++)
    out.push_back(gatherEnergyTerm(terms[i].first, terms[i].second));
  return out;
}

std::vector<std::pair<string, string> > calculationsIn(const string& projectUrl)
{
  std::vector<std::pair<string, string> > out;
  Resource *project = EDSIFactory::getResource(EcceURL(projectUrl));
  std::vector<Resource*> *kids = project ? project->getChildren() : 0;
  if (!kids) return out;
  for (size_t i = 0; i < kids->size(); i++)
    if (dynamic_cast<PropertyTask*>((*kids)[i]))
      out.push_back(std::make_pair((*kids)[i]->getName(),
                                   (*kids)[i]->getURL().toString()));
  return out;
}


// Says what the G spread is for: the treatments differ only in the soft modes.
static const char *const kSpreadNote =
    "G spread: how much \xCE\x94G changes with the treatment of the soft "
    "(low-frequency) modes, over six treatments at 1 atm. A large spread means "
    "\xCE\x94G depends on modes that are poorly described as vibrations "
    "(Help: G over treatments).";

bool ownDeltaG(const string& a, const string& b, double& kJ, double& kelvin)
{
  vector<EnergyTerm> side[2];
  for (int s = 0; s < 2; s++) {
    std::istringstream in(s ? b : a);
    for (string item; std::getline(in, item, ','); ) {
      const size_t from = item.find_first_not_of(" \t"), to = item.find_last_not_of(" \t");
      if (from == string::npos) continue;
      for (std::pair<string, int> t : parseSide(item.substr(from, to - from + 1))) {
        if (t.first.find("://") == string::npos)
          t.first = (t.first[0] == '/' ? "file://" : "file:///") + t.first;
        side[s].push_back(gatherEnergyTerm(t.first, t.second));
      }
    }
  }
  if (side[0].empty() || side[1].empty()) return false;
  const SumResult r = sumEnergies(side[0], side[1]);
  if (!r.ok || !r.balanced) return false;
  for (const SumRow& w : r.rows)
    if (w.label.compare(0, 1, "G") == 0 && w.available) {
      kJ = thermoHartreeToKJ(w.delta());
      kelvin = r.gTemperature;
      return true;
    }
  return false;
}

string applyThermoTreatments(SumResult& r, const vector<EnergyTerm>& a,
                             const vector<EnergyTerm>& b, const string& treatment,
                             double kelvin)
{
  SumRow *g = 0, *h = 0;
  for (SumRow& w : r.rows) {
    if (w.label.compare(0, 1, "G") == 0) g = &w;
    if (w.label.compare(0, 1, "H") == 0) h = &w;
  }
  if (!g || !g->available) return "";
  r.gIsOwn = true;
  r.haveOwnG = r.balanced;
  r.ownDeltaG = g->delta();
  r.ownT = r.gTemperature;
  const bool retemp = kelvin > 0 && std::fabs(kelvin - r.gTemperature) > 0.005;
  const string used = retemp && treatment.empty() ? string(THERMO_DEFAULT_TREATMENT) : treatment;
  double ha = 0, hb = 0;
  std::map<string, ThermoRunResult> runs;
  for (const vector<EnergyTerm> *side : {&a, &b})
    for (const EnergyTerm& t : *side) {
      if (runs.count(t.url)) continue;
      const double T = retemp ? kelvin
                     : t.state.temperature > 0 ? t.state.temperature : 298.15;
      runs[t.url] = runThermo(t.url, T, false);
      if (!runs[t.url].ok)
        return "G over treatments needs the stored frequencies: " +
               t.state.name + ": " + runs[t.url].error;
    }
  const vector<ThermoTreatmentInfo>& tr = thermoTreatments();
  double lo = 0, hi = 0, ga = 0, gb = 0;
  bool first = true;
  for (const ThermoTreatmentInfo& info : tr) {
    double sa = 0, sb = 0;
    for (int s = 0; s < 2; s++)
      for (const EnergyTerm& t : s ? b : a) {
        const ThermoValue *v = runs[t.url].find(info.cli);
        if (!v) return "ecce-thermo gave no values for " + string(info.cli) + ".";
        (s ? sb : sa) += t.coeff * v->G;
      }
    const double d = sb - sa;
    if (first || d < lo) lo = d;
    if (first || d > hi) hi = d;
    first = false;
    if (used == info.cli) {
      ga = sa; gb = sb;
      for (int s = 0; s < 2; s++)
        for (const EnergyTerm& t : s ? b : a)
          (s ? hb : ha) += t.coeff * runs[t.url].find(info.cli)->H;
    }
  }
  if (!used.empty()) {
    g->a = ga;
    g->b = gb;
    r.gIsOwn = false;
    r.gTreatment = thermoTreatmentLabel(used);
    r.haveTreatmentH = true;
    r.treatmentHa = ha;
    r.treatmentHb = hb;
    for (const ThermoTreatmentInfo& info : tr)
      if (used == info.cli)
        r.notes.push_back(string(retemp ? "H and G are" : "G is") +
                          " recomputed by ecce-thermo: " + info.label + ", 1 atm. " +
                          kSpreadNote);
  }
  if (retemp) {
    char tag[32];
    snprintf(tag, sizeof tag, " (%.0f K)", kelvin);
    g->label = string("G") + tag;
    if (h && h->available) {
      h->a = ha;
      h->b = hb;
      h->label = string("H") + tag;
    }
    r.gTemperature = kelvin;
  }
  if (!retemp && treatment.empty())
    r.notes.push_back(string("G is the code's own. ") + kSpreadNote);
  g->hasSpread = true;
  g->spread = hi - lo;
  return "";
}
