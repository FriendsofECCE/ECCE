#include <algorithm>
#include <cmath>
#include <cstdio>

#include "dsm/BasisRadial.H"

using std::string;
using std::vector;

namespace basisradial {

namespace {

//  Normalises r^l exp(-a r^2) over r^2 dr.
double primitiveNorm(int l, double a)
{
  return std::sqrt(2.0 * std::pow(2.0 * a, l + 1.5) / std::tgamma(l + 1.5));
}

double overlap(int l, double a, double b)
{
  return std::pow(2.0 * std::sqrt(a * b) / (a + b), l + 1.5);
}

string number(double v)
{
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.4g", v);
  return buf;
}

double smallest(const Shell& s)
{
  return *std::min_element(s.exponents.begin(), s.exponents.end());
}

}

char letter(int l)
{
  return l >= 0 && l < 8 ? "spdfghik"[l] : '?';
}

double Shell::primitive(size_t i, double r) const
{
  return weights[i] * primitiveNorm(l, exponents[i]) * std::pow(r, l) * std::exp(-exponents[i] * r * r);
}

double Shell::R(double r) const
{
  double sum = 0;
  for (size_t i = 0; i < exponents.size(); i++) sum += primitive(i, r);
  return sum;
}

vector<Shell> shells(const vector<const TGaussianBasisSet*>& sets, const string& element)
{
  vector<Shell> found;
  for (const TGaussianBasisSet *set : sets) {
    if (!set || set->p_type == TGaussianBasisSet::ecp || set->p_type == TGaussianBasisSet::exchange ||
        set->p_type == TGaussianBasisSet::charge) continue;
    auto at = set->p_contractions.find(element);
    if (at == set->p_contractions.end() || !at->second) continue;
    for (const Contraction_ *c : *at->second) {
      if (!c || c->shells.empty()) continue;
      for (size_t col = 0; col < c->num_coefficients; col++) {
        Shell s;
        //  One column for each letter of an SP shell; otherwise a general
        //  contraction, all of the one letter.
        s.l = c->shells[std::min(col, c->shells.size() - 1)];
        for (size_t row = 0; row < c->num_exponents; row++) {
          const double w = c->coefficient(row, col);
          if (w == 0 || !(c->exponents[row] > 0)) continue;
          s.exponents.push_back(c->exponents[row]);
          s.weights.push_back(w);
        }
        double norm = 0;
        for (size_t i = 0; i < s.weights.size(); i++)
          for (size_t j = 0; j < s.weights.size(); j++)
            norm += s.weights[i] * s.weights[j] * overlap(s.l, s.exponents[i], s.exponents[j]);
        if (!(norm > 0)) continue;
        for (double& w : s.weights) w /= std::sqrt(norm);
        found.push_back(s);
      }
    }
  }
  std::stable_sort(found.begin(), found.end(), [](const Shell& a, const Shell& b) { return a.l < b.l; });
  int n = 0;
  for (size_t i = 0; i < found.size(); i++) {
    n = i && found[i].l == found[i - 1].l ? n + 1 : 1;
    found[i].label = string(1, letter(found[i].l)) + " " + std::to_string(n);
  }
  return found;
}

double extent(const vector<Shell>& shells, double part)
{
  double end = 0;
  for (const Shell& s : shells) {
    //  r^2 R^2 of the widest primitive is over at a few times 1/sqrt(a).
    const double far = std::sqrt((s.l + 12.0) / smallest(s));
    const int n = 2000;
    double most = 0;
    vector<double> y(n + 1);
    for (int i = 0; i <= n; i++) {
      const double r = far * i / n, f = r * s.R(r);
      most = std::max(most, y[i] = f * f);
    }
    int i = n;
    while (i > 0 && y[i] < part * most) i--;
    end = std::max(end, far * i / n);
  }
  return end;
}

bool same(const Shell& a, const Shell& b)
{
  if (a.l != b.l || a.exponents.size() != b.exponents.size()) return false;
  double sum = 0;
  for (size_t i = 0; i < a.weights.size(); i++)
    for (size_t j = 0; j < b.weights.size(); j++)
      sum += a.weights[i] * b.weights[j] * overlap(a.l, a.exponents[i], b.exponents[j]);
  return std::fabs(std::fabs(sum) - 1) < 1e-8;
}

string summary(const vector<Shell>& shells)
{
  string out;
  for (size_t i = 0; i < shells.size(); ) {
    size_t j = i;
    string sizes;
    for (; j < shells.size() && shells[j].l == shells[i].l; j++)
      sizes += (j > i ? ", " : "") + std::to_string(shells[j].exponents.size());
    out += (i ? "; " : "") + std::to_string(j - i) + " " + letter(shells[i].l) + " (" + sizes + ")";
    i = j;
  }
  return out;
}

string difference(const string& baseName, const vector<Shell>& base,
                  const string& moreName, const vector<Shell>& more)
{
  vector<bool> taken(base.size(), false);
  vector<const Shell*> added;
  size_t kept = 0;
  int top = -1;
  for (const Shell& s : base) top = std::max(top, s.l);
  for (const Shell& s : more) {
    size_t i = 0;
    while (i < base.size() && (taken[i] || !same(base[i], s))) i++;
    if (i < base.size()) { taken[i] = true; kept++; }
    else added.push_back(&s);
  }
  if (kept < base.size())
    return moreName + " has " + (kept ? "only some" : "none") + " of the functions of " + baseName +
           ": it is another set, not " + baseName + " with functions added.";
  if (added.empty()) return moreName + " and " + baseName + " have the same functions.";
  string out = moreName + " is " + baseName + " with these added: ";
  for (size_t i = 0; i < added.size(); i++) {
    const Shell& s = *added[i];
    double least = 0;
    for (const Shell& b : base)
      if (b.l == s.l) least = least > 0 ? std::min(least, smallest(b)) : smallest(b);
    out += (i ? "; " : "") + s.label + (s.exponents.size() == 1 ? " (exponent " : " (smallest exponent ") +
           number(smallest(s)) + ", " +
           (s.l > top ? "polarisation: a higher angular momentum than " + baseName + " has"
            : least > 0 && smallest(s) < least ? "diffuse: reaches further out than " + baseName
            : string("inside the range of ") + baseName) + ")";
  }
  return out + ".";
}

}
