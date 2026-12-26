// ecce-periodic: split density of states and charge difference of periodic calculations (#704).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropTable.H"
#include "tdat/PropValue.H"
#include "tdat/PropVector.H"
#include "tdat/TAtm.H"
#include "util/EcceURL.H"
#include "util/Filesystem.H"
#include "util/PeriodicParts.H"

using std::string;
using std::vector;
using namespace periodicparts;

static const char *USAGE =
  "usage: ecce-periodic dos CALC [--by element|site|shell] [--element X] [--csv|--json]\n"
  "       ecce-periodic charges A B [--scheme hirshfeld|mulliken] [--tolerance ANGSTROM] [--csv|--json]\n";

static IPropCalculation *calculation(string url)
{
  if (url.find("://") == string::npos) url = "file://" + ecce::fs::absolute(url).generic_string();
  IPropCalculation *calc = dynamic_cast<IPropCalculation*>(EDSIFactory::getResource(EcceURL(url)));
  if (!calc) throw std::runtime_error(url + " is not a calculation");
  return calc;
}

static int dos(IPropCalculation *calc, Split split, const string& element, const string& format)
{
  PropTable *total = dynamic_cast<PropTable*>(calc->getProperty("DOS"));
  if (!total) throw std::runtime_error("no density of states is stored");
  struct Curve { string name; vector<double> y; };
  vector<double> energy;
  for (int i = 0; i < total->rows(); i++) energy.push_back(total->value(i, 0));
  vector<Curve> curves;
  double share = -1;
  auto read = [&](const string& suffix, const string& words) {
    PropTable *all = dynamic_cast<PropTable*>(calc->getProperty(("DOS" + suffix).c_str()));
    if (!all || all->rows() != (int)energy.size()) return;
    Curve sum{"total" + words, {}};
    for (int i = 0; i < all->rows(); i++) sum.y.push_back(all->value(i, 1));
    curves.push_back(sum);
    PropTable *parts = dynamic_cast<PropTable*>(calc->getProperty(("DOSELEMENT" + suffix).c_str()));
    const vector<string> *names = parts ? parts->colLabels() : 0;
    if (!names || parts->rows() != (int)energy.size() || (int)names->size() != parts->columns()) return;
    const vector<string> labels(names->begin() + 1, names->end());
    for (const Group& g : groups(labels, split, element)) {
      Curve c{g.name + words, vector<double>(energy.size())};
      for (int col : g.columns) for (size_t i = 0; i < energy.size(); i++) c.y[i] += parts->value(i, col + 1);
      curves.push_back(c);
    }
    if (!suffix.empty()) return;
    vector<double> every(energy.size());
    for (size_t i = 0; i < energy.size(); i++) for (int c = 1; c < parts->columns(); c++) every[i] += parts->value(i, c);
    double top = energy.back();
    for (const char *key : {"VALENCETOP", "EFERMI"})
      if (PropValue *v = dynamic_cast<PropValue*>(calc->getProperty(key))) top = v->value();
    share = held(energy, sum.y, every, top);
  };
  read("", "");
  read("ALPHA", " spin up");
  read("BETA", " spin down");
  if (curves.size() == 1 || (curves.size() > 1 && share < 0)) std::cerr << "ecce-periodic: the density of states is not split by atoms\n";
  const string words = heldWords(share);
  char v[40];
  if (format == "--json") {
    std::cout << "{\"unit\": \"states per eV and cell\", \"share_of_filled_states\": ";
    if (share < 0) std::cout << "null"; else std::cout << share;
    std::cout << ", \"energy_eV\": [";
    for (size_t i = 0; i < energy.size(); i++) { snprintf(v, sizeof v, "%s%.5f", i ? ", " : "", energy[i]); std::cout << v; }
    std::cout << "], \"curves\": {";
    for (size_t c = 0; c < curves.size(); c++) {
      std::cout << (c ? ", " : "") << "\"" << curves[c].name << "\": [";
      for (size_t i = 0; i < energy.size(); i++) { snprintf(v, sizeof v, "%s%.6f", i ? ", " : "", curves[c].y[i]); std::cout << v; }
      std::cout << "]";
    }
    std::cout << "}}\n";
    return 0;
  }
  if (!words.empty()) std::cerr << words << "\n";
  const char sep = format == "--csv" ? ',' : '\t';
  std::cout << "Energy (eV)";
  for (const Curve& c : curves) std::cout << sep << c.name;
  std::cout << "\n";
  for (size_t i = 0; i < energy.size(); i++) {
    snprintf(v, sizeof v, "%.5f", energy[i]);
    std::cout << v;
    for (const Curve& c : curves) { snprintf(v, sizeof v, "%.6f", c.y[i]); std::cout << sep << v; }
    std::cout << "\n";
  }
  return 0;
}

static Cell cell(IPropCalculation *calc, const string& key)
{
  std::unique_ptr<Fragment> frag(calc->fragment());
  LatticeDef *lattice = frag ? frag->getLattice() : 0;
  if (!lattice) throw std::runtime_error("a calculation has no unit cell");
  PropVector *q = dynamic_cast<PropVector*>(calc->getProperty(key.c_str()));
  if (!q || q->rows() != (int)frag->numAtoms()) throw std::runtime_error("no " + key + " charges for every atom are stored in both calculations");
  Cell out;
  std::unique_ptr<vector<MPoint>> axes(lattice->toVectors());
  for (int i = 0; i < 3; i++) out.rows[i] = {{(*axes)[i].x(), (*axes)[i].y(), (*axes)[i].z()}};
  for (int i = 0; i < q->rows(); i++) {
    const TAtm *atom = frag->atomRef(i);
    const double *x = atom->coordinates();
    const string label = atom->siteLabel();
    out.atoms.push_back(Atom{atom->atomicSymbol(), label.empty() ? atom->atomicSymbol() + std::to_string(i + 1) : label,
                             {{x[0], x[1], x[2]}}, q->value(i)});
  }
  return out;
}

int main(int argc, char **argv)
{
  const string what = argc > 1 ? argv[1] : "";
  vector<string> calcs;
  string format, element, by = "element", scheme = "hirshfeld", reach = "0.8";
  for (int i = 2; i < argc; i++) {
    const string a = argv[i];
    string *to = a == "--by" ? &by : a == "--element" ? &element : a == "--scheme" ? &scheme : a == "--tolerance" ? &reach : 0;
    if (a == "--csv" || a == "--json") format = a;
    else if (to && i + 1 < argc) *to = argv[++i];
    else if (a.compare(0, 2, "--") == 0) { std::cerr << USAGE; return 2; }
    else calcs.push_back(a);
  }
  char *end = 0;
  const double tolerance = strtod(reach.c_str(), &end);
  if ((what == "dos" ? calcs.size() != 1 : what != "charges" || calcs.size() != 2) || *end || !(tolerance > 0) ||
      (by != "element" && by != "site" && by != "shell") || (scheme != "hirshfeld" && scheme != "mulliken")) {
    std::cerr << USAGE;
    return 2;
  }
  try {
    EDSIServerCentral central;
    if (what == "dos") return dos(calculation(calcs[0]), by == "site" ? SITE : by == "shell" ? SHELL : ELEMENT, element, format);
    const string key = scheme == "mulliken" ? "MULLIKEN" : "HIRSHFELD";
    const Cell a = cell(calculation(calcs[0]), key), b = cell(calculation(calcs[1]), key);
    const Difference d = chargeDifference(a, b, tolerance);
    if (format == "--csv" && !d.problem.empty()) { std::cerr << d.problem << "\n"; return 1; }
    std::cout << (format == "--json" ? json(d, a, b) : format == "--csv" ? csv(d, a, b) : text(d, a, b));
    return d.problem.empty() ? 0 : 1;
  } catch (const std::exception& e) {
    std::cerr << "ecce-periodic: " << e.what() << '\n';
    return 1;
  }
}
