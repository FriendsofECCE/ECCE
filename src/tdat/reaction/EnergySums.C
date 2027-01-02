#include "tdat/EnergySums.H"

#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

#include "tdat/EnergyFormat.H"

using std::string;
using std::vector;

namespace {

string num(double v, int decimals)
{
  char buf[64];
  snprintf(buf, sizeof buf, "%.*f", decimals, v);
  return buf;
}

string padLeft(const string& s, size_t w)
{
  return s.size() >= w ? s : string(w - s.size(), ' ') + s;
}

string padRight(const string& s, size_t w)
{
  return s.size() >= w ? s : s + string(w - s.size(), ' ');
}

string noneName(const string& s)
{
  return (s.empty() || s == "None" || s == "none" || s == "NONE") ? "none" : s;
}

typedef std::function<string(const EnergyTerm&)> Getter;

// The distinct values among the terms of one side, joined with "/".
string valuesOf(const vector<EnergyTerm>& t, const Getter& get)
{
  std::set<string> seen;
  string r;
  for (const EnergyTerm& e : t) {
    const string x = get(e);
    if (!seen.insert(x).second) continue;
    r += (r.empty() ? "" : "/") + (x.empty() ? string("(none)") : x);
  }
  return r;
}

size_t distinctCount(const vector<EnergyTerm>& a, const vector<EnergyTerm>& b,
                     const Getter& get)
{
  std::set<string> v;
  for (const EnergyTerm& e : a) v.insert(get(e));
  for (const EnergyTerm& e : b) v.insert(get(e));
  return v.size();
}

double sumOf(const vector<EnergyTerm>& t, double RxnState::*f, bool addZpe)
{
  double s = 0;
  for (const EnergyTerm& e : t)
    s += e.coeff * (e.state.*f + (addZpe ? e.state.zpe : 0));
  return s;
}

std::map<string, int> atomSum(const vector<EnergyTerm>& t)
{
  std::map<string, int> m;
  for (const EnergyTerm& e : t)
    for (const auto& kv : e.atoms) m[kv.first] += e.coeff * kv.second;
  for (auto it = m.begin(); it != m.end(); )
    it = it->second == 0 ? m.erase(it) : std::next(it);
  return m;
}

}

string atomFormula(const std::map<string, int>& atoms)
{
  string f;
  for (const auto& kv : atoms)
    f += kv.first + (kv.second == 1 ? string() : std::to_string(kv.second));
  return f.empty() ? "(none)" : f;
}

SumResult sumEnergies(const vector<EnergyTerm>& a, const vector<EnergyTerm>& b)
{
  SumResult r;
  const Getter solv = [](const EnergyTerm& e) { return noneName(e.state.solvent); };
  r.solventA = valuesOf(a, solv);
  r.solventB = valuesOf(b, solv);
  if (a.empty() || b.empty()) {
    r.notes.push_back("Each side needs at least one calculation.");
    return r;
  }
  for (const vector<EnergyTerm> *side : {&a, &b})
    for (const EnergyTerm& e : *side)
      if (!e.state.problem.empty())
        r.notes.push_back(e.state.name + ": " + e.state.problem);
  if (!r.notes.empty()) return r;
  r.ok = true;
  bool scans[2] = {false, false};
  for (int i = 0; i < 2; i++)
    for (const EnergyTerm& e : i ? b : a) {
      if (e.heat)
        r.warnings.push_back(e.state.name + " gives a heat of formation, not "
                             "a total energy.");
      if (e.scanned) scans[i] = true;
      // ecce-thermo and the codes skip an imaginary mode, so H and G miss it.
      if (e.imaginary > 0)
        r.warnings.push_back(e.state.name + ": " + std::to_string(e.imaginary) +
                             (e.imaginary == 1 ? " imaginary frequency" : " imaginary frequencies") +
                             ", so it is not a minimum; its H and G leave " +
                             (e.imaginary == 1 ? "that mode" : "those modes") + " out.");
    }
  if (scans[0] != scans[1])
    r.warnings.push_back("One side has the last point of a relaxed scan, the "
                         "other does not.");

  // Gaussian and NWChem name every functional "RDFT", so the functional is
  // compared on its own.
  const struct { const char *what; Getter get; } d[5] = {
    {"code", [](const EnergyTerm& e) { return e.code; }},
    {"method", [](const EnergyTerm& e) { return e.state.method; }},
    {"basis set", [](const EnergyTerm& e) { return e.state.basis; }},
    {"dispersion correction",
     [](const EnergyTerm& e) { return noneName(e.dispersion); }},
    {"functional", [](const EnergyTerm& e) {
       // Density fitting is already in the method, so it is not said twice.
       const string fit = " (density fitting)";
       string x = e.xc;
       if (x.size() >= fit.size() && x.compare(x.size() - fit.size(), fit.size(), fit) == 0)
         x.erase(x.size() - fit.size());
       return x; }}};
  for (int i = 0; i < 5; i++)
    if (distinctCount(a, b, d[i].get) > 1)
      r.warnings.push_back(string("The ") + d[i].what + " differs: A " +
          valuesOf(a, d[i].get) + ", B " + valuesOf(b, d[i].get) + ".");

  // Gas phase against solvent for one molecule is a solvation energy.
  const bool solvDiffers = distinctCount(a, b, solv) > 1;
  bool solvation = false;
  if (a.size() == 1 && b.size() == 1 && solvDiffers) {
    const RxnState& x = a[0].state;
    const RxnState& y = b[0].state;
    const bool oneGas = (noneName(x.solvent) == "none") !=
                        (noneName(y.solvent) == "none");
    solvation = oneGas && x.charge == y.charge &&
        x.multiplicity == y.multiplicity && x.method == y.method &&
        x.basis == y.basis && !a[0].atoms.empty() && a[0].atoms == b[0].atoms &&
        noneName(a[0].dispersion) == noneName(b[0].dispersion);
    if (solvation)
      r.deltaLabel = noneName(y.solvent) == "none"
          ? "minus the solvation energy (A is in solvent, B in gas phase)"
          : "the solvation energy (B in solvent, A in gas phase)";
  }
  if (solvDiffers && !solvation)
    r.warnings.push_back("The solvent model differs: A " + r.solventA + ", B " +
                         r.solventB + ".");

  bool atomsKnown = true;
  for (const vector<EnergyTerm> *side : {&a, &b})
    for (const EnergyTerm& e : *side)
      if (e.atoms.empty()) atomsKnown = false;
  if (atomsKnown) {
    const std::map<string, int> aa = atomSum(a), ab = atomSum(b);
    if (aa != ab) {
      r.balanced = false;
      string w = "The atoms on the two sides differ (not a balanced "
                 "reaction): A " + atomFormula(aa) + ", B " +
                 atomFormula(ab) + ".";
      //  B - A is taken for the student: a minus of their own undoes it.
      bool minus = false;
      for (const vector<EnergyTerm> *side : {&a, &b})
        for (const EnergyTerm& e : *side) minus = minus || e.coeff < 0;
      if (minus)
        w += " Use + for every calculation: the reactants on side A, the "
             "products on side B.";
      r.warnings.push_back(w);
    }
  }

  SumRow e;
  e.label = "E";
  e.available = true;
  e.a = sumOf(a, &RxnState::energy, false);
  e.b = sumOf(b, &RxnState::energy, false);
  r.rows.push_back(e);

  string without;
  double tMin = 0, tMax = 0;
  bool first = true;
  for (const vector<EnergyTerm> *side : {&a, &b})
    for (const EnergyTerm& t : *side) {
      if (!t.state.thermo) {
        without += (without.empty() ? "" : ", ") + t.state.name;
        continue;
      }
      if (t.state.temperature <= 0) continue;
      if (first || t.state.temperature < tMin) tMin = t.state.temperature;
      if (first || t.state.temperature > tMax) tMax = t.state.temperature;
      first = false;
    }
  const bool thermo = without.empty();
  const bool tDiffer = !first && std::fabs(tMax - tMin) > 0.01;
  string tag = " (T)";
  if (!first && !tDiffer) {
    char buf[32];
    snprintf(buf, sizeof buf, " (%.0f K)", tMin);
    tag = buf;
  }
  if (!thermo)
    r.notes.push_back("No frequencies for " + without +
                      ": E + ZPE, H and G need a frequency calculation on "
                      "every calculation.");
  if (thermo && tDiffer)
    r.warnings.push_back("The thermochemistry temperatures differ, so H and G "
                         "are not comparable.");
  if (thermo && !first) r.gTemperature = tMin;
  struct { const char *label; double RxnState::*f; bool zpe; } lv[3] = {
    {"E + ZPE", &RxnState::energy, true}, {"H", &RxnState::enthalpy, false},
    {"G", &RxnState::gibbs, false}};
  for (int i = 0; i < 3; i++) {
    SumRow w;
    w.label = lv[i].label + (i ? tag : string());
    w.available = thermo;
    if (!thermo) w.reason = "needs frequencies";
    else {
      w.a = sumOf(a, lv[i].f, lv[i].zpe);
      w.b = sumOf(b, lv[i].f, lv[i].zpe);
    }
    r.rows.push_back(w);
  }
  return r;
}

namespace {
const double R_KJ = 8.314462618e-3;   // kJ/mol/K
const double R_LATM = 0.0820574;      // L atm/K/mol, with p0 = 1 atm
}

double standardStateCorrection(int dn, double T)
{
  return dn * R_KJ * T * std::log(R_LATM * T);
}

double logKFromDeltaG(double deltaG, double T)
{
  return -deltaG / (R_KJ * T * std::log(10.0));
}

void applyStandardState(SumResult& r, const vector<EnergyTerm>& a,
                        const vector<EnergyTerm>& b, bool apply)
{
  StdState& s = r.stdState;
  s = StdState();
  if (!r.ok || !r.balanced || r.rows.size() < 4 || !r.rows[3].available ||
      r.gTemperature <= 0)
    return;
  const double T = r.gTemperature;
  for (const EnergyTerm& t : a) s.dn -= t.coeff;
  for (const EnergyTerm& t : b) s.dn += t.coeff;
  s.lnFactor = std::log(R_LATM * T);
  s.correction = standardStateCorrection(s.dn, T);
  s.applied = apply;
  SumRow& g = r.rows[3];
  if (apply) g.b += s.correction / hartreeTo(1.0, EU_KJ);
  s.deltaG = hartreeTo(g.delta(), EU_KJ);
  s.logK = logKFromDeltaG(s.deltaG, T);
  s.available = true;
}

string gibbsTreatmentLine(const SumResult& r)
{
  if (!r.balanced || (!r.gIsOwn && r.gTreatment.empty())) return string();
  if (r.gIsOwn)
    return "\xCE\x94G is the program's own value, with its own treatment of low frequencies.\n";
  string t = "\xCE\x94G: low frequencies treated with " + r.gTreatment + ".\n";
  if (r.haveOwnG)
    t += "The program's own \xCE\x94G is " + fmtDifference(r.ownDeltaG, EU_KJ) + " kJ/mol (" +
         num(r.ownT, 0) + " K, 1 atm).\n";
  return t;
}

namespace {
const SumRow *energyRow(const SumResult& r)
{
  if (r.ok && r.balanced)
    for (const SumRow& w : r.rows)
      if (w.label == "E" && w.available) return &w;
  return 0;
}
}

bool cellVoltage(const SumResult& r, double *volt)
{
  const SumRow *e = energyRow(r);
  if (!e || r.electrons < 1) return false;
  // An energy in eV per elementary charge is a potential in V.
  *volt = -hartreeTo(e->delta(), EU_EV) / r.electrons;
  return true;
}

string sumTable(const SumResult& r, bool full)
{
  if (!r.ok) return string();
  auto abs = [&](double v) { return full ? num(v, 10) : fmtAbsolute(v); };
  auto diff = [&](double v, int u) {
    return full ? num(hartreeTo(v, u), 10) : fmtDifference(v, u);
  };
  const size_t LW = 12, AW = 15, DW = full ? 18 : 11, EW = full ? 16 : 10;
  string t;
  if (!r.balanced)
    t = "Not balanced: the atoms of A and B differ, so there is no reaction "
        "energy.\n\n";
  t += padRight("", LW) + padLeft("A (sum)", AW) + padLeft("B (sum)", AW) +
             padLeft("B - A", DW);
  bool spread = false;
  for (const SumRow& w : r.rows) spread = spread || (w.available && w.hasSpread && r.balanced);
  t += string(spread ? string(DW + EW, ' ') + padLeft("G spread", 12) : string()) + "\n";
  t += padRight("", LW) + padLeft("Hartree", AW) + padLeft("Hartree", AW) +
       padLeft("kJ/mol", DW) + padLeft("kcal/mol", DW) + padLeft("eV", EW) +
       (spread ? padLeft("kJ/mol", 12) : string()) + "\n";
  for (const SumRow& w : r.rows) {
    t += padRight(w.label, LW);
    if (!w.available) {
      t += w.reason + "\n";
      continue;
    }
    t += padLeft(abs(w.a), AW) + padLeft(abs(w.b), AW);
    if (!r.balanced) {   // a difference would look like a reaction energy
      t += "   not balanced\n";
      continue;
    }
    t += padLeft(diff(w.delta(), EU_KJ), DW) +
         padLeft(diff(w.delta(), EU_KCAL), DW) +
         padLeft(diff(w.delta(), EU_EV), EW);
    if (w.hasSpread)
      t += padLeft((full ? num(hartreeTo(w.spread, EU_KJ), 10)
                         : fmtDifference(w.spread, EU_KJ)), 12);
    t += "\n";
  }
  // Delta S = (Delta H - Delta G) / T (#1044), from the rows as shown (the
  // 1 M correction, when applied, is in G and so in S).
  const SumRow *hr = 0, *gr = 0;
  for (const SumRow& w : r.rows) {
    if (w.label.compare(0, 1, "H") == 0) hr = &w;
    if (w.label.compare(0, 1, "G") == 0) gr = &w;
  }
  if (r.balanced && hr && gr && hr->available && gr->available && r.gTemperature > 0) {
    const double dH = r.haveTreatmentH ? r.treatmentHb - r.treatmentHa : hr->delta();
    const double dS = (hartreeTo(dH, EU_KJ) - hartreeTo(gr->delta(), EU_KJ)) *
                      1000.0 / r.gTemperature;
    t += padRight("S" + gr->label.substr(1), LW) + padLeft("", 2 * AW) +
         padLeft(full ? num(dS, 10) : num(dS, 1), DW) + "  J/(K mol)\n";
  }
  const SumRow *er = energyRow(r);
  if (er && r.units > 1) {
    const double per = er->delta() / r.units;
    t += "E per formula unit (" + std::to_string(r.units) + "): " +
         diff(per, EU_KJ) + " kJ/mol, " +
         num(hartreeTo(per, EU_EV), full ? 10 : 3) + " eV\n";
  }
  double volt = 0;
  if (cellVoltage(r, &volt))
    t += "Voltage, -(B - A of E)/(nF) with n = " + std::to_string(r.electrons) +
         ": " + num(volt, full ? 10 : 2) + " V\n";
  t += gibbsTreatmentLine(r);
  t += "Solvent: " + r.solventA + " / " + r.solventB + "\n";
  if (!r.deltaLabel.empty() && r.balanced) t += "B - A is " + r.deltaLabel + ".\n";
  const StdState& s = r.stdState;
  if (s.available) {
    if (s.applied && s.dn == 0)
      t += "1 M standard state: \xCE\x94n = 0, the correction is zero.\n";
    else if (s.applied)
      t += "1 M standard state: \xCE\x94n = " + std::to_string(s.dn) +
           ", RT ln(" + num(std::exp(s.lnFactor), 2) + ") per species, " +
           num(s.correction, 2) + " kJ/mol added to \xCE\x94G\n";
    t += "log K = " + num(s.logK, 2) + "\n";
  }
  return t;
}

string sumNotes(const SumResult& r)
{
  string t;
  for (const string& w : r.warnings) t += "Warning: " + w + "\n";
  for (const string& n : r.notes) t += n + "\n";
  return t;
}

string sumText(const SumResult& r, bool full)
{
  return sumTable(r, full) + sumNotes(r);
}
