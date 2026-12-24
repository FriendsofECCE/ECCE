#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "tdat/Fukui.H"

#include "dsm/EDSIFactory.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"
#include "tdat/PropVector.H"
#include "util/EcceURL.H"

using DensityPlane::Evaluator;

namespace Fukui
{

namespace
{
const double SAME_ENERGY = 2.0e-4;   // Hartree: a degenerate pair as printed

double electrons(const Evaluator& e)
{
  double n = 0;
  for (double o : e.occ) n += o;
  for (double o : e.occBeta) n += o;
  return n;
}

//  The same atoms, in the same order, at the same places.
bool sameGeometry(const Evaluator& a, const Evaluator& b)
{
  if (a.symbols != b.symbols || a.coordsAng.size() != b.coordsAng.size()) return false;
  for (size_t i = 0; i < a.coordsAng.size(); i++)
    if (fabs(a.coordsAng[i] - b.coordsAng[i]) > 0.01) return false;
  return true;
}

std::shared_ptr<Evaluator> partner(IPropCalculation *calc, const Evaluator& n,
                                   int extra, string& why)
{
  const string who = extra > 0 ? "The calculation with one electron more"
                               : "The calculation with one electron fewer";
  std::shared_ptr<Evaluator> e = std::make_shared<Evaluator>();
  if (!calc) { why = who + " is missing."; return 0; }
  if (!e->build(calc)) { why = who + ": " + e->complaint; return 0; }
  if (!sameGeometry(n, *e)) {
    why = who + " has another geometry; the Fukui functions need the same one.";
    return 0;
  }
  const double diff = electrons(*e) - electrons(n);
  if (fabs(diff - extra) > 0.01) {
    char buf[120];
    snprintf(buf, sizeof buf, " has %+.0f electrons compared with this one, not %+d.",
             diff, extra);
    why = who + buf;
    return 0;
  }
  return e;
}
IPropCalculation *ion(IPropCalculation *calc, const char *suffix)
{
  Resource *self = dynamic_cast<Resource*>(calc);
  if (!self) return 0;
  const EcceURL url = self->getURL();
  IPropCalculation *c = dynamic_cast<IPropCalculation*>(EDSIFactory::getResource(
      url.getParent().getChild(url.getFilePathTail() + suffix)));
  return c && c->getProperty("MO") && c->getProperty("ORBOCC") ? c : 0;
}
}  // namespace


IPropCalculation *addedOf(IPropCalculation *calc) { return ion(calc, ADDED_SUFFIX); }
IPropCalculation *removedOf(IPropCalculation *calc) { return ion(calc, REMOVED_SUFFIX); }

const vector<Name>& names()
{
  static const vector<Name> all = {
    {PLUS_LUMO, "f+ (from the LUMO)", "fplus-lumo"},
    {MINUS_HOMO, "f- (from the HOMO)", "fminus-homo"},
    {PLUS, "f+ (one electron added)", "fplus"},
    {MINUS, "f- (one electron removed)", "fminus"},
    {DUAL, "Dual descriptor (f+ - f-)", "dual"}
  };
  return all;
}

bool kindOf(const string& name, Kind& kind)
{
  for (const Name& n : names())
    if (name == n.field || name == n.option) { kind = n.kind; return true; }
  return false;
}

const char *nameOf(Kind kind)
{
  for (const Name& n : names())
    if (n.kind == kind) return n.field;
  return "";
}

bool needsAdded(Kind kind) { return kind == PLUS || kind == DUAL; }
bool needsRemoved(Kind kind) { return kind == MINUS || kind == DUAL; }

int ionMultiplicity(int multiplicity)
{
  return multiplicity <= 1 ? 2 : multiplicity - 1;
}


//  The orbital an electron enters or leaves, of either spin; orbitals of the
//  same energy are averaged, since any one of them would break the symmetry.
bool Function::frontier(bool lumo)
{
  const Evaluator& e = *p_n;
  const double full = e.unrestricted ? 1.0 : 2.0;
  vector< std::pair<int, bool> > fit;
  double best = 0;
  for (int pass = 0; pass < 2; pass++)
    for (int set = 0; set < (e.unrestricted ? 2 : 1); set++) {
      const vector<double>& occ = set ? e.occBeta : e.occ;
      const vector<double>& en = set ? e.energyBeta : e.energy;
      const size_t count = std::min(std::min(occ.size(), en.size()),
                                    (size_t)e.orbitals(set == 1));
      for (size_t m = 0; m < count; m++) {
        if (lumo ? occ[m] > full - 0.5 : occ[m] < 0.5) continue;
        if (pass == 0) {
          if (fit.empty() || (lumo ? en[m] < best : en[m] > best)) {
            best = en[m];
            fit.assign(1, std::make_pair((int)m + 1, set == 1));
          }
        } else if (fabs(en[m] - best) <= SAME_ENERGY) {
          p_orbitals.push_back(std::make_pair((int)m + 1, set == 1));
        }
      }
    }
  if (p_orbitals.empty()) {
    complaint = lumo ? "The calculation stores no unoccupied orbital."
                     : "The calculation stores no occupied orbital.";
    return false;
  }
  p_needA.assign(e.orbitals(false), 0);
  p_needB.assign(e.unrestricted ? e.orbitals(true) : 0, 0);
  for (const auto& o : p_orbitals) (o.second ? p_needB : p_needA)[o.first - 1] = 1;
  return true;
}


bool Function::build(Kind kind, IPropCalculation *calc, IPropCalculation *added,
                     IPropCalculation *removed, const Fragment *shown)
{
  p_kind = kind;
  p_orbitals.clear();
  p_added.reset();
  p_removed.reset();
  complaint.clear();
  p_n = std::make_shared<Evaluator>();
  if (!calc) { complaint = "no calculation"; return false; }
  if (!p_n->build(calc, shown)) { complaint = p_n->complaint; return false; }
  if (kind == PLUS_LUMO || kind == MINUS_HOMO) return frontier(kind == PLUS_LUMO);
  if (needsAdded(kind) && !(p_added = partner(added, *p_n, 1, complaint))) return false;
  if (needsRemoved(kind) && !(p_removed = partner(removed, *p_n, -1, complaint)))
    return false;
  return true;
}


double Function::value(double x, double y, double z) const
{
  if (!p_orbitals.empty()) {
    vector<double> a, b, phi;
    double rho = 0, sum = 0;
    p_n->evaluateAt(x, y, z, p_needA, p_needB, false, a, b, phi, rho);
    for (const auto& o : p_orbitals) {
      const double psi = (o.second ? b : a)[o.first - 1];
      sum += psi*psi;
    }
    return sum/p_orbitals.size();
  }
  const double n = p_n->density(x, y, z);
  const double plus = p_added ? p_added->density(x, y, z) - n : 0;
  const double minus = p_removed ? n - p_removed->density(x, y, z) : 0;
  return p_kind == PLUS ? plus : p_kind == MINUS ? minus : plus - minus;
}


string Function::orbitalText() const
{
  string s;
  for (const auto& o : p_orbitals)
    s += (s.empty() ? "MO " : ", ") + std::to_string(o.first) +
         (p_n->unrestricted ? (o.second ? " beta" : " alpha") : "");
  if (p_orbitals.size() > 1) s += " (equal energies, averaged)";
  return s;
}


vector<Condensed> condensed(IPropCalculation *calc, IPropCalculation *added,
                            IPropCalculation *removed)
{
  static const char *const schemes[][2] = {
    {"MULLIKEN", "Mulliken"}, {"LOEWDIN", "Löwdin"}, {"HIRSHFELD", "Hirshfeld"},
    {"CHELPG", "CHELPG"}, {"MK", "Merz-Kollman"}, {"ESPCHARGE", "ESP"}
  };
  vector<Condensed> out;
  Evaluator frame;
  if (!calc || (!added && !removed) || !frame.build(calc)) return out;
  const vector<string> labels = frame.atomLabels();
  const int natoms = (int)labels.size();
  // Charges are subtracted atom by atom: only of ions with the same atoms in
  // the same order.  A sum of 1 would not show a mistake.
  string why;
  if (added && !partner(added, frame, 1, why)) added = 0;
  if (removed && !partner(removed, frame, -1, why)) removed = 0;
  auto charges = [natoms](IPropCalculation *c, const char *key) {
    PropVector *v = c ? dynamic_cast<PropVector*>(c->getProperty(key)) : 0;
    return v && v->rows() == natoms ? v : (PropVector*)0;
  };
  for (const auto& s : schemes) {
    PropVector *q = charges(calc, s[0]);
    PropVector *qa = charges(added, s[0]), *qr = charges(removed, s[0]);
    if (!q || (!qa && !qr)) continue;
    Condensed c;
    c.charges = s[1];
    c.atoms = labels;
    for (int a = 0; a < natoms; a++) {
      if (qa) c.plus.push_back(q->value(a) - qa->value(a));
      if (qr) c.minus.push_back(qr->value(a) - q->value(a));
    }
    out.push_back(c);
  }
  return out;
}


string table(const Condensed& c)
{
  char buf[120];
  string s = "Atom        f+        f-   f+ - f-\n";
  double sum[2] = {0, 0};
  auto cell = [&buf](const vector<double>& v, size_t a) {
    if (v.empty()) return string("         -");
    snprintf(buf, sizeof buf, "%10.3f", fabs(v[a]) < 5e-4 ? 0.0 : v[a]);
    return string(buf);
  };
  const bool both = !c.plus.empty() && !c.minus.empty();
  vector<double> dual;
  for (size_t a = 0; both && a < c.atoms.size(); a++)
    dual.push_back(c.plus[a] - c.minus[a]);
  for (size_t a = 0; a < c.atoms.size(); a++) {
    snprintf(buf, sizeof buf, "%-4s", c.atoms[a].c_str());
    s += buf;
    s += cell(c.plus, a);
    s += cell(c.minus, a);
    s += cell(dual, a) + "\n";
    if (!c.plus.empty()) sum[0] += c.plus[a];
    if (!c.minus.empty()) sum[1] += c.minus[a];
  }
  const vector<double> total[3] = {
    c.plus.empty() ? vector<double>() : vector<double>(1, sum[0]),
    c.minus.empty() ? vector<double>() : vector<double>(1, sum[1]),
    both ? vector<double>(1, sum[0] - sum[1]) : vector<double>() };
  s += "Sum " + cell(total[0], 0) + cell(total[1], 0) + cell(total[2], 0) + "\n";
  return s;
}


string summary(const Condensed& c)
{
  auto top = [&c](const vector<double>& v) {
    const size_t a = std::max_element(v.begin(), v.end()) - v.begin();
    char buf[60];
    snprintf(buf, sizeof buf, " (%.2f)", v[a]);
    return c.atoms[a] + buf;
  };
  string s;
  if (!c.plus.empty()) s = "Takes up an electron mostly at " + top(c.plus);
  if (!c.minus.empty())
    s += (s.empty() ? "Gives one away mostly at " : "; gives one away mostly at ") +
         top(c.minus);
  return s.empty() ? s : s + ", by the " + c.charges + " charges.";
}


string atomLine(const Condensed& c, Kind kind, size_t most)
{
  if ((needsAdded(kind) && c.plus.empty()) || (needsRemoved(kind) && c.minus.empty()) ||
      !(needsAdded(kind) || needsRemoved(kind))) return string();
  vector< std::pair<double, size_t> > v;
  for (size_t a = 0; a < c.atoms.size(); a++)
    v.push_back({kind == PLUS ? c.plus[a] : kind == MINUS ? c.minus[a]
                                          : c.plus[a] - c.minus[a], a});
  std::stable_sort(v.begin(), v.end(), [](const std::pair<double, size_t>& l,
                                          const std::pair<double, size_t>& r)
                   { return fabs(l.first) > fabs(r.first) + 1e-6; });
  string s;
  char buf[40];
  for (size_t i = 0; i < v.size() && i < most; i++) {
    snprintf(buf, sizeof buf, " %.2f", fabs(v[i].first) < 5e-3 ? 0.0 : v[i].first);
    s += (i ? ", " : "") + c.atoms[v[i].second] + buf;
  }
  if (v.size() > most) s += ", " + std::to_string(v.size() - most) + " smaller";
  return s;
}

}  // namespace Fukui
