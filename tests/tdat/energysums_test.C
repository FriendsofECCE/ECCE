/* Energy Calculator table: a balanced reaction gives an energy, one that is
   not balanced (or has its signs mixed up) says so in its place. */
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "tdat/EnergySums.H"
#include "tdat/EnergyFormat.H"

using std::string;
using std::vector;

static int failures = 0;
static void check(bool ok, const char *what, const string& why = "")
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) { printf("%s\n", why.c_str()); failures++; }
}

static EnergyTerm term(const char *name, double e, int h, int o, int coeff)
{
  EnergyTerm t;
  t.state.name = name;
  t.state.energy = e;
  t.state.thermo = true;
  t.state.zpe = 0.02;
  t.state.enthalpy = e + 0.024;
  t.state.gibbs = e + 0.003;
  t.state.temperature = 298.15;
  t.state.method = "B3LYP";
  t.code = "X";
  if (h) t.atoms["H"] = h;
  if (o) t.atoms["O"] = o;
  t.coeff = coeff;
  return t;
}

static bool has(const string& s, const char *what)
{
  return s.find(what) != string::npos;
}

int main()
{
  const EnergyTerm donor = term("donor", -76.0, 2, 1, 1);
  const EnergyTerm acceptor = term("acceptor", -76.1, 2, 1, 1);
  const EnergyTerm complex = term("complex", -152.11, 4, 2, 1);
  vector<EnergyTerm> a = {donor, acceptor}, b = {complex};
  SumResult r = sumEnergies(a, b);
  applyStandardState(r, a, b, false);
  string t = sumTable(r, false);
  check(r.balanced && has(t, "-26.3") && has(t, "log K") && !has(t, "alanced"),
        "donor + acceptor -> complex gives -26.3 kJ/mol", t);

  check(!has(t, "low frequencies"), "nothing is said about frequencies nobody treated", t);
  r.gTreatment = "RRHO";
  r.haveOwnG = true;
  r.ownDeltaG = -0.01;
  r.ownT = 298.15;
  t = sumTable(r, false);
  check(has(t, "low frequencies treated with RRHO") && has(t, "is -26.3 kJ/mol (298 K, 1 atm)"),
        "the treatment and the program's own delta G (#1512)", t);
  r.gIsOwn = true;
  check(has(sumTable(r, false).c_str(), "is the program's own value"),
        "an untreated G is called the program's own", t);

  vector<EnergyTerm> minus = {donor, term("acceptor", -76.1, 2, 1, -1)};
  r = sumEnergies(minus, b);
  applyStandardState(r, minus, b, true);
  t = sumTable(r, false);
  check(!r.balanced && t.compare(0, 13, "Not balanced:") == 0,
        "a wrong sign: the table starts with 'Not balanced'", t);
  check(!has(t, "log K") && !has(t, "J/(K mol)") && !has(t, "3996"),
        "a wrong sign: no difference, entropy or log K", t);
  check(has(sumNotes(r), "Use + for every"), "a wrong sign: the note tells the signs",
        sumNotes(r));
  check(!has(sumText(r, true), "3996"), "Copy has no difference either", sumText(r, true));

  // The hydration energy of the lines above as a cell reaction: the voltage is
  // the E row in eV with the sign changed, over n.
  vector<EnergyTerm> plain = {donor, term("acceptor", -76.1, 2, 1, 1)};
  r = sumEnergies(plain, b);
  check(r.balanced, "the reaction for the voltage is balanced", sumNotes(r));
  double volt = 0;
  check(!cellVoltage(r, &volt) && !has(sumTable(r, false), "Voltage") &&
        !has(sumTable(r, false), "formula unit"), "no voltage without n", sumTable(r, false));
  r.electrons = 2;
  r.units = 4;
  const double eV = hartreeTo(r.rows[0].delta(), EU_EV);
  check(cellVoltage(r, &volt) && std::fabs(volt + eV / 2) < 1e-12, "V = -dE/(nF)", "");
  check(has(sumTable(r, false), "with n = 2: ") && has(sumTable(r, false), "E per formula unit (4): "),
        "voltage and energy per formula unit in the table", sumTable(r, false));
  r = sumEnergies(minus, b);
  r.electrons = 2;
  r.units = 4;
  check(!cellVoltage(r, &volt) && !has(sumTable(r, false), "Voltage") &&
        !has(sumTable(r, false), "formula unit"), "not balanced: no voltage", sumTable(r, false));

  // Li + CoO2 -> LiCoO2 with made-up energies, worked out by hand: the cells
  // hold 3 formula units, E(B - A) = -100.45 + 3 * 7.4 + 78.0 = -0.25 hartree,
  // times 27.2114 eV / 3 electrons = 2.2676 V; 27.2114 * -0.25 / 3 eV per unit.
  auto cell = [](const char *name, double e, int li, int host, int coeff) {
    EnergyTerm t;
    t.state.name = name;
    t.state.method = "PBE";
    t.state.energy = e;
    if (li) t.atoms["Li"] = li;
    if (host) { t.atoms["Co"] = host; t.atoms["O"] = 2 * host; }
    t.coeff = coeff;
    return t;
  };
  const vector<EnergyTerm> charged = {cell("Li metal", -7.4, 1, 0, 3), cell("CoO2", -78.0, 0, 3, 1)};
  const vector<EnergyTerm> discharged = {cell("LiCoO2", -100.45, 3, 3, 1)};
  r = sumEnergies(charged, discharged);
  r.electrons = 3;
  r.units = 3;
  check(cellVoltage(r, &volt) && std::fabs(volt - 2.2676) < 1e-4, "2.27 V by hand", sumTable(r, false));
  check(has(sumTable(r, false), "with n = 3: 2.27 V") && has(sumTable(r, false), "-2.268 eV"),
        "the table has 2.27 V and -2.268 eV per LiCoO2", sumTable(r, false));
  r = sumEnergies(discharged, charged);
  r.electrons = 3;
  check(cellVoltage(r, &volt) && std::fabs(volt + 2.2676) < 1e-4, "charging: the sign turns", "");

  // One code and method name ("RDFT") for two functionals: the functional
  // itself has to be compared, or B3LYP and M06-2X subtract without a word.
  EnergyTerm b3 = donor, m06 = acceptor;
  b3.xc = "B3LYP (hybrid)";
  m06.xc = "M06-2X (hybrid meta-GGA)";
  vector<EnergyTerm> mixedA = {b3}, mixedB = {m06};
  r = sumEnergies(mixedA, mixedB);
  check(has(sumNotes(r), "The functional differs: A B3LYP (hybrid), B M06-2X"),
        "B3LYP against M06-2X: the functional differs", sumNotes(r));
  m06.xc = b3.xc;
  mixedB = {m06};
  r = sumEnergies(mixedA, mixedB);
  check(!has(sumNotes(r), "functional"), "one functional: no warning", sumNotes(r));

  vector<EnergyTerm> one = {donor};
  r = sumEnergies(one, b);
  check(!r.balanced && !has(sumNotes(r), "Use +"),
        "a missing molecule: not balanced, nothing about signs", sumNotes(r));
  return failures ? 1 : 0;
}
