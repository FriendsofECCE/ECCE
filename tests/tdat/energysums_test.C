/* Energy Calculator table: a balanced reaction gives an energy, one that is
   not balanced (or has its signs mixed up) says so in its place. */
#include <cstdio>
#include <string>
#include <vector>

#include "tdat/EnergySums.H"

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

  vector<EnergyTerm> one = {donor};
  r = sumEnergies(one, b);
  check(!r.balanced && !has(sumNotes(r), "Use +"),
        "a missing molecule: not balanced, nothing about signs", sumNotes(r));
  return failures ? 1 : 0;
}
