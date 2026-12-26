// The energy units every energy plot and table offers, and the conversion
// from Hartree.  Header-only and free of wx, so a test can compile it alone.
#ifndef ENERGYUNITCHOICE_HH
#define ENERGYUNITCHOICE_HH

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace EnergyUnitChoice {

enum Unit { HARTREE = 0, KCAL = 1, KJ = 2 };

// CODATA 2018; the only place these factors are written for the windows.
const double KJ_PER_HARTREE = 2625.4996394799;
const double KCAL_PER_HARTREE = KJ_PER_HARTREE / 4.184;

// What a user who never chose a unit sees.
const Unit DEFAULT_UNIT = KJ;

inline const char *name(Unit u)
{
  return u == HARTREE ? "Hartree" : u == KCAL ? "kcal/mol" : "kJ/mol";
}

inline double perHartree(Unit u)
{
  return u == HARTREE ? 1.0 : u == KCAL ? KCAL_PER_HARTREE : KJ_PER_HARTREE;
}

// Parses a stored name; false leaves u alone (empty: no choice ever made).
inline bool parse(const std::string& s, Unit& u)
{
  for (int i = 0; i < 3; i++)
    if (s == name((Unit)i)) { u = (Unit)i; return true; }
  return false;
}

// Every panel offers the same units in the same order, so one choice fits all.
inline std::vector<Unit> choices() { return {KJ, KCAL, HARTREE}; }

// Decimals for a difference in a table or a readout: 0.001 kJ/mol is about
// the sixth decimal in Hartree.
inline int decimals(Unit u) { return u == HARTREE ? 6 : 3; }

// The same resolution for a number written with kj decimals in kJ/mol.
inline int decimalsFor(Unit u, int kj) { return u == HARTREE ? kj + 3 : kj; }

// The value of a script command's unit word: absent or unknown is kJ/mol,
// whatever the user's setting, so a script always gets the same numbers.
inline Unit fromWord(const std::string& w)
{
  return w == "kcal" ? KCAL : w == "hartree" ? HARTREE : KJ;
}

inline double fromHartree(double e, Unit u) { return e * perHartree(u); }

inline double convert(double e, Unit from, Unit to)
{
  return from == to ? e : e / perHartree(from) * perHartree(to);
}

// An energy held in kJ/mol as text in unit u; kj: the decimals in kJ/mol.
inline std::string textFromKJ(double e, Unit u, int kj)
{
  char b[64];
  snprintf(b, sizeof b, "%.*f", decimalsFor(u, kj), convert(e, KJ, u));
  return b;
}

// How a value a program wrote in `unit` is shown: an energy in unit u, anything
// else (K, bar, reduced units, kJ/mol/nm) as it is, with factor 1.
struct Shown { std::string unit; double factor; bool energy; };
inline Shown shownAs(const std::string& unit, Unit u)
{
  Unit from = KJ;
  if (unit == "kJ/mol" || (unit == "kcal/mol" && parse(unit, from)))
    return {name(u), convert(1.0, from, u), true};
  return {unit, 1.0, false};
}

// The same for a label with its unit at the end, "Potential (kJ/mol)".
inline Shown shownLabel(const std::string& label, Unit u)
{
  const size_t open = label.rfind('(');
  if (open == std::string::npos || label.back() != ')') return {label, 1.0, false};
  const Shown s = shownAs(label.substr(open + 1, label.size() - open - 2), u);
  return {label.substr(0, open + 1) + s.unit + ")", s.factor, s.energy};
}

// A program's sentence with every "<number> kJ/mol" in unit u; a force
// (kJ/mol/nm) is left as it is.
inline std::string noteFromKJ(const std::string& note, Unit u)
{
  const std::string kj = " kJ/mol";
  std::string out = note;
  if (u == KJ) return out;
  for (size_t at = 0; (at = out.find(kj, at)) != std::string::npos; ) {
    const size_t end = at + kj.size();
    size_t from = at;
    while (from > 0 && (isdigit((unsigned char)out[from - 1]) || out[from - 1] == '.')) from--;
    if (from > 0 && from < at && out[from - 1] == '-') from--;
    if (from == at || (end < out.size() && out[end] == '/')) { at = end; continue; }
    const std::string number = out.substr(from, at - from);
    const size_t dot = number.find('.');
    const std::string now = textFromKJ(atof(number.c_str()), u,
        dot == std::string::npos ? 1 : (int)(number.size() - dot - 1)) + " " + name(u);
    out.replace(from, end - from, now);
    at = from + now.size();
  }
  return out;
}

// Name of a unit at the end of a column name of an exported table.
inline const char *columnName(Unit u, bool per)
{
  return u == HARTREE ? "hartree" : u == KCAL ? (per ? "kcal_per_mol" : "kcal_mol")
                                              : (per ? "kJ_per_mol" : "kJ_mol");
}

// A CSV table with its energy columns (names that end in _kJ_mol or
// _kJ_per_mol) in unit u and renamed.  Lines from '#' on are kept, and so is
// everything after an empty line, which starts another table.
inline std::string csvFromKJ(const std::string& csv, Unit u)
{
  if (u == KJ) return csv;
  std::string out;
  std::vector<bool> energy;
  bool head = true, done = false;
  for (size_t at = 0; at < csv.size(); ) {
    size_t nl = csv.find('\n', at);
    const bool ended = nl != std::string::npos;
    if (!ended) nl = csv.size();
    std::string line = csv.substr(at, nl - at), eol = ended ? "\n" : "";
    at = nl + 1;
    if (!line.empty() && line.back() == '\r') { line.pop_back(); eol = "\r" + eol; }
    if (line.empty() && !head) done = true;
    if (done || line.empty() || line[0] == '#') { out += line + eol; continue; }
    std::vector<std::string> f(1);
    bool quoted = false;
    for (char c : line) {
      if (c == '"') quoted = !quoted;
      if (c == ',' && !quoted) f.push_back("");
      else f.back() += c;
    }
    for (size_t i = 0; i < f.size(); i++) {
      if (head) {
        energy.push_back(false);
        for (bool per : {false, true}) {
          const std::string end = std::string("_") + columnName(KJ, per);
          if (f[i].size() < end.size() ||
              f[i].compare(f[i].size() - end.size(), end.size(), end)) continue;
          f[i] = f[i].substr(0, f[i].size() - end.size() + 1) + columnName(u, per);
          energy[i] = true;
          break;
        }
      } else if (i < energy.size() && energy[i]) {
        char *stop = 0;
        const double v = strtod(f[i].c_str(), &stop);
        if (stop == f[i].c_str() || *stop) continue;   // empty, or a word
        const size_t dot = f[i].find('.');
        f[i] = textFromKJ(v, u, dot == std::string::npos ? 3 : std::max(3, (int)(f[i].size() - dot - 1)));
      }
    }
    head = false;
    for (size_t i = 0; i < f.size(); i++) out += (i ? "," : "") + f[i];
    out += eol;
  }
  return out;
}

}

#endif
