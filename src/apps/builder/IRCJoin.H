#ifndef IRCJOIN__H
#define IRCJOIN__H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "util/EnergyUnitChoice.H"

// Several IRC calculations as one reaction path (#1147), without wx so the
// matching and aligning can be tested.  A step is one IRC from reactant side
// to product side; the end of one is matched to the start of the next by
// energy and by structure (rigid fit, atoms matched by element).
namespace ircjoin {

typedef std::array<double, 3> P;
typedef std::vector<P> Frame;            // Angstrom; empty: no structure

struct Step {
  std::string name;
  std::vector<double> coord;             // reaction coordinate, path order
  std::vector<double> hartree;           // absolute energies
  std::vector<std::string> symbols;      // one per row of a frame
  std::vector<Frame> frames;             // per point, empty if it has none
};

struct Options {
  double energyTol = 0.002;              // hartree (about 5 kJ/mol)
  double rmsdTol = 0.2;                  // Angstrom after the fit
  bool acceptGap = false;
};

struct Link {
  bool matched = false;                  // the ends agree
  bool reversed = false;                 // the step was turned round
  bool first = false;                    // it went before the path so far
  double dE = 0, rmsd = 0;               // at the end used
  std::string text;                      // for the user
};

struct Joined {
  std::vector<std::string> symbols;      // atom order of the first step
  std::vector<double> x;                 // cumulative path length
  std::vector<double> hartree;
  std::vector<Frame> frames;             // aligned from point to point
  std::vector<std::string> mark;         // name of a stationary point, or ""
  std::vector<int> stepOf;
  std::vector<std::string> stepNames;
  std::vector<Link> links;               // one per step after the first
};

// Rotation (row-major) and translation taking <mov> onto <ref>:
// mov' = R (mov - cm) + cr.  Horn's quaternion method.
struct Fit { double R[9]; P cm, cr; double rmsd = 1e9; };

inline void jacobi4(double a[4][4], double v[4][4])
{
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) v[i][j] = i == j;
  for (int sweep = 0; sweep < 60; sweep++) {
    double off = 0;
    for (int i = 0; i < 4; i++)
      for (int j = i + 1; j < 4; j++) off += a[i][j] * a[i][j];
    if (off < 1e-30) break;
    for (int p = 0; p < 4; p++)
      for (int q = p + 1; q < 4; q++) {
        if (std::fabs(a[p][q]) < 1e-300) continue;
        const double th = (a[q][q] - a[p][p]) / (2 * a[p][q]);
        const double t = (th >= 0 ? 1 : -1) / (std::fabs(th) + std::sqrt(th * th + 1));
        const double c = 1 / std::sqrt(t * t + 1), s = t * c;
        for (int k = 0; k < 4; k++) {
          const double akp = a[k][p], akq = a[k][q];
          a[k][p] = c * akp - s * akq;
          a[k][q] = s * akp + c * akq;
        }
        for (int k = 0; k < 4; k++) {
          const double apk = a[p][k], aqk = a[q][k];
          a[p][k] = c * apk - s * aqk;
          a[q][k] = s * apk + c * aqk;
        }
        for (int k = 0; k < 4; k++) {
          const double vkp = v[k][p], vkq = v[k][q];
          v[k][p] = c * vkp - s * vkq;
          v[k][q] = s * vkp + c * vkq;
        }
      }
  }
}

inline P transform(const Fit& f, const P& a)
{
  const double d[3] = {a[0] - f.cm[0], a[1] - f.cm[1], a[2] - f.cm[2]};
  P r;
  for (int i = 0; i < 3; i++)
    r[i] = f.R[3 * i] * d[0] + f.R[3 * i + 1] * d[1] + f.R[3 * i + 2] * d[2] + f.cr[i];
  return r;
}

// Fit of <mov> onto <ref>, atom k to atom k; rmsd 1e9 if the sizes differ.
inline Fit fit(const Frame& ref, const Frame& mov)
{
  Fit f;
  const size_t n = ref.size();
  for (int i = 0; i < 9; i++) f.R[i] = i % 4 == 0;
  f.cm = f.cr = P{0, 0, 0};
  if (n == 0 || mov.size() != n) return f;
  for (size_t k = 0; k < n; k++)
    for (int i = 0; i < 3; i++) { f.cm[i] += mov[k][i] / n; f.cr[i] += ref[k][i] / n; }
  double S[3][3] = {};
  for (size_t k = 0; k < n; k++)
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
        S[i][j] += (mov[k][i] - f.cm[i]) * (ref[k][j] - f.cr[j]);
  double N[4][4] = {
    {S[0][0] + S[1][1] + S[2][2], S[1][2] - S[2][1], S[2][0] - S[0][2], S[0][1] - S[1][0]},
    {S[1][2] - S[2][1], S[0][0] - S[1][1] - S[2][2], S[0][1] + S[1][0], S[2][0] + S[0][2]},
    {S[2][0] - S[0][2], S[0][1] + S[1][0], -S[0][0] + S[1][1] - S[2][2], S[1][2] + S[2][1]},
    {S[0][1] - S[1][0], S[2][0] + S[0][2], S[1][2] + S[2][1], -S[0][0] - S[1][1] + S[2][2]}};
  double V[4][4];
  jacobi4(N, V);
  int best = 0;
  for (int i = 1; i < 4; i++) if (N[i][i] > N[best][best]) best = i;
  const double q0 = V[0][best], qx = V[1][best], qy = V[2][best], qz = V[3][best];
  const double R[9] = {
    q0*q0 + qx*qx - qy*qy - qz*qz, 2*(qx*qy - q0*qz), 2*(qx*qz + q0*qy),
    2*(qy*qx + q0*qz), q0*q0 - qx*qx + qy*qy - qz*qz, 2*(qy*qz - q0*qx),
    2*(qz*qx - q0*qy), 2*(qz*qy + q0*qx), q0*q0 - qx*qx - qy*qy + qz*qz};
  std::copy(R, R + 9, f.R);
  double sum = 0;
  for (size_t k = 0; k < n; k++) {
    const P a = transform(f, mov[k]);
    for (int i = 0; i < 3; i++) sum += (a[i] - ref[k][i]) * (a[i] - ref[k][i]);
  }
  f.rmsd = std::sqrt(sum / n);
  return f;
}

inline Frame applied(const Fit& f, const Frame& mov)
{
  Frame out;
  for (const P& a : mov) out.push_back(transform(f, a));
  return out;
}

// perm[i] = atom of <mov> that corresponds to atom i of <ref>; empty if the
// elements differ.  Atoms are paired in order when that fits, else by the
// nearest atom of the same element, refitting a few times.
inline std::vector<int> atomOrder(const std::vector<std::string>& rs, const Frame& ref,
                                  const std::vector<std::string>& ms, const Frame& mov,
                                  double *rmsd = nullptr)
{
  const size_t n = rs.size();
  std::vector<int> none;
  if (ms.size() != n || ref.size() != n || mov.size() != n || n == 0) return none;
  std::vector<std::string> a = rs, b = ms;
  std::sort(a.begin(), a.end());
  std::sort(b.begin(), b.end());
  if (a != b) return none;
  auto permuted = [&](const std::vector<int>& p) {
    Frame o(n);
    for (size_t i = 0; i < n; i++) o[i] = mov[p[i]];
    return o;
  };
  // Start from the order given, and from pairing atoms of an element by their
  // distance from the centre (it does not depend on the rotation).
  auto byOrder = [&]() {
    std::vector<int> p(n);
    for (size_t i = 0; i < n; i++) p[i] = (int)i;
    if (rs != ms) {
      std::vector<bool> used(n, false);
      for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++)
          if (!used[j] && ms[j] == rs[i]) { used[j] = true; p[i] = (int)j; break; }
    }
    return p;
  };
  auto byRadius = [&]() {
    auto radius = [&](const Frame& f) {
      P c{0, 0, 0};
      for (const P& a : f) for (int i = 0; i < 3; i++) c[i] += a[i] / n;
      std::vector<double> r(n);
      for (size_t k = 0; k < n; k++) {
        r[k] = 0;
        for (int i = 0; i < 3; i++) r[k] += (f[k][i] - c[i]) * (f[k][i] - c[i]);
      }
      return r;
    };
    const std::vector<double> rr = radius(ref), mr = radius(mov);
    std::vector<int> p(n);
    std::vector<bool> used(n, false);
    for (size_t i = 0; i < n; i++) {     // ref atoms by rank of radius within the element
      int rank = 0;
      for (size_t k = 0; k < n; k++)
        if (rs[k] == rs[i] && (rr[k] < rr[i] || (rr[k] == rr[i] && k < i))) rank++;
      std::vector<std::pair<double, int>> cand;
      for (size_t j = 0; j < n; j++) if (ms[j] == rs[i]) cand.push_back({mr[j], (int)j});
      std::sort(cand.begin(), cand.end());
      p[i] = cand[rank].second;
    }
    return p;
  };
  std::vector<int> bestP;
  double bestR = 1e300;
  for (int start = 0; start < 2; start++) {
    std::vector<int> p = start ? byRadius() : byOrder();
    double cur = fit(ref, permuted(p)).rmsd;
    for (int round = 0; round < 8 && cur > 1e-6; round++) {
      const Fit f = fit(ref, permuted(p));
      const Frame m = applied(f, mov);
      std::vector<int> q(n);
      std::vector<bool> used(n, false);
      for (size_t i = 0; i < n; i++) {
        int pick = -1;
        double d2 = 1e300;
        for (size_t j = 0; j < n; j++) {
          if (used[j] || ms[j] != rs[i]) continue;
          double d = 0;
          for (int c = 0; c < 3; c++) d += (m[j][c] - ref[i][c]) * (m[j][c] - ref[i][c]);
          if (d < d2) { d2 = d; pick = (int)j; }
        }
        used[pick] = true;
        q[i] = pick;
      }
      const double r = fit(ref, permuted(q)).rmsd;
      if (r < cur - 1e-9) { cur = r; p = q; } else break;
    }
    if (cur < bestR) { bestR = cur; bestP = p; }
  }
  if (rmsd) *rmsd = bestR;
  return bestP;
}

inline Frame reordered(const Frame& f, const std::vector<int>& perm)
{
  Frame o;
  if (f.empty()) return o;
  for (int i : perm) o.push_back(f[i]);
  return o;
}

namespace detail {
inline int firstWith(const Step& s) { for (size_t i = 0; i < s.frames.size(); i++) if (!s.frames[i].empty()) return (int)i; return -1; }
inline int lastWith(const Step& s) { for (int i = (int)s.frames.size() - 1; i >= 0; i--) if (!s.frames[i].empty()) return i; return -1; }
// The transition state: the point nearest to coordinate 0, if inside the path.
inline int tsPoint(const Step& s)
{
  const int n = (int)s.coord.size();
  if (n < 3) return -1;
  int ts = 0;
  for (int i = 1; i < n; i++) if (std::fabs(s.coord[i]) < std::fabs(s.coord[ts])) ts = i;
  return ts > 0 && ts < n - 1 ? ts : -1;
}
inline Step reversedStep(const Step& s)
{
  Step r = s;
  std::reverse(r.coord.begin(), r.coord.end());
  std::reverse(r.hartree.begin(), r.hartree.end());
  std::reverse(r.frames.begin(), r.frames.end());
  return r;
}
inline void place(Joined& j, const Frame& f, double x, double e, int step, const std::string& mark)
{
  j.x.push_back(x);
  j.hartree.push_back(e);
  j.frames.push_back(f);
  j.mark.push_back(mark);
  j.stepOf.push_back(step);
}
inline const Frame *lastPlaced(const Joined& j)
{
  for (int i = (int)j.frames.size() - 1; i >= 0; i--) if (!j.frames[i].empty()) return &j.frames[i];
  return nullptr;
}
// Appends points of <s> from <from>; each structure is fitted to the one before.
inline void append(Joined& j, const Step& s, int from, const std::vector<int>& perm, int stepNo, int ts)
{
  const int n = (int)s.coord.size();
  for (int i = from; i < n; i++) {
    Frame f = perm.empty() ? s.frames[i] : reordered(s.frames[i], perm);
    if (!f.empty())
      if (const Frame *prev = lastPlaced(j)) f = applied(fit(*prev, f), f);
    const double x = j.x.empty() ? 0 : j.x.back() + (i > 0 ? std::fabs(s.coord[i] - s.coord[i - 1]) : 0);
    place(j, f, x, s.hartree[i], stepNo, i == ts ? "TS" : "");
  }
}
}

inline bool usable(const Step& s)
{
  return s.coord.size() >= 2 && s.coord.size() == s.hartree.size() &&
         s.frames.size() == s.coord.size() && detail::firstWith(s) >= 0;
}

inline bool start(Joined& j, const Step& s)
{
  j = Joined();
  if (!usable(s)) return false;
  j.symbols = s.symbols;
  j.stepNames.push_back(s.name);
  detail::append(j, s, 0, std::vector<int>(), 0, detail::tsPoint(s));
  j.mark.front() = "Reactant";
  return true;
}

// The names drawn on the plot, one per point ("" for none): Reactant, TS,
// Intermediate, Product; numbered when there is more than one.
inline std::vector<std::string> names(const Joined& j)
{
  std::vector<std::string> out = j.mark;
  if (out.empty()) return out;
  out.back() = "Product";
  int nts = 0, nim = 0, ts = 0, im = 0;
  for (const std::string& m : out) { nts += m == "TS"; nim += m == "Intermediate"; }
  for (std::string& m : out)
    if (m == "TS" && nts > 1) m = "TS " + std::to_string(++ts);
    else if (m == "Intermediate" && nim > 1) m = "Intermediate " + std::to_string(++im);
  return out;
}

namespace detail {
// Two halves of one IRC meet at their highest point, the transition state;
// two whole IRCs, with one of their own, meet at a minimum between them.
inline std::string junctionMark(const Joined& j, int at, int stepA, int stepB)
{
  for (size_t i = 0; i < j.hartree.size(); i++)
    if ((j.stepOf[i] == stepA || j.stepOf[i] == stepB) &&
        (j.mark[i] == "TS" || j.hartree[i] > j.hartree[at] + 1e-6)) return "Intermediate";
  return "TS";
}

// Puts <s>, whose last structure is the path's first, before the path.
inline void prepend(Joined& j, const Step& s, const std::vector<int>& perm, int ts)
{
  Joined k;
  k.symbols = j.symbols;
  k.links = j.links;
  k.stepNames.push_back(s.name);
  k.stepNames.insert(k.stepNames.end(), j.stepNames.begin(), j.stepNames.end());
  append(k, s, 0, perm, 0, ts);
  // The path keeps its place in space: the new structures are fitted to it.
  const Frame *to = &j.frames[0];
  for (size_t i = 0; to->empty() && i < j.frames.size(); i++) to = &j.frames[i];
  for (int i = (int)k.frames.size() - 1; i >= 0; i--)
    if (!k.frames[i].empty()) {
      k.frames[i] = applied(fit(*to, k.frames[i]), k.frames[i]);
      to = &k.frames[i];
    }
  const double x0 = k.x.back();
  const int at = (int)k.x.size() - 1;
  for (size_t i = 1; i < j.x.size(); i++)
    place(k, j.frames[i], x0 + j.x[i], j.hartree[i], j.stepOf[i] + 1, j.mark[i]);
  k.mark.front() = "Reactant";
  k.mark[at] = junctionMark(k, at, 0, 1);
  j = k;
}
}

// Adds <next> to the path so far: after it, or before it when it only meets
// the start (the halves of one IRC in the other order).  Not added (false) if
// it meets neither and the gap is not accepted; <link> says why.
inline bool add(Joined& j, const Step& next, const Options& opt, Link& link)
{
  link = Link();
  if (j.frames.empty() || !usable(next)) {
    link.text = "This calculation has no path with structures to add.";
    return false;
  }
  const Frame *end = detail::lastPlaced(j);
  const double eEnd = j.hartree.back();
  struct Try { bool rev; double dE, rmsd; std::vector<int> perm; bool ok; } t[2];
  for (int r = 0; r < 2; r++) {
    const Step s = r ? detail::reversedStep(next) : next;
    const int fi = detail::firstWith(s);
    t[r].rev = r;
    t[r].dE = s.hartree.front() - eEnd;
    t[r].perm = atomOrder(j.symbols, *end, s.symbols, s.frames[fi], &t[r].rmsd);
    if (t[r].perm.empty()) t[r].rmsd = 1e9;
    t[r].ok = !t[r].perm.empty() && std::fabs(t[r].dE) <= opt.energyTol && t[r].rmsd <= opt.rmsdTol;
  }
  if (t[0].perm.empty() && t[1].perm.empty()) {
    link.text = "The atoms of " + next.name + " are not the atoms of the path so far.";
    return false;
  }
  if (!t[0].ok && !t[1].ok && !j.frames.front().empty()) {
    for (int r = 0; r < 2; r++) {
      const Step s = r ? next : detail::reversedStep(next);   // read from its end
      const int fi = detail::firstWith(s);
      double rmsd = 0;
      const std::vector<int> perm =
          atomOrder(j.symbols, j.frames.front(), s.symbols, s.frames[fi], &rmsd);
      const double dE = s.hartree.front() - j.hartree.front();
      if (perm.empty() || std::fabs(dE) > opt.energyTol || rmsd > opt.rmsdTol) continue;
      link.matched = link.first = true;
      link.reversed = r == 1;
      link.dE = dE;
      link.rmsd = rmsd;
      link.text = std::string(r ? "Turned round and joined: " : "Joined: ") + next.name +
                  " ends where the path so far starts, so it comes first.";
      j.links.push_back(link);
      int ts = detail::tsPoint(next);
      if (r && ts >= 0) ts = (int)next.coord.size() - 1 - ts;
      detail::prepend(j, r ? detail::reversedStep(next) : next, perm, ts);
      return true;
    }
  }
  int use = t[0].ok && t[1].ok ? (t[1].rmsd < t[0].rmsd) : t[1].ok ? 1 : t[0].ok ? 0 : -1;
  link.matched = use >= 0;
  if (use < 0) {
    // Nearest end by structure, then energy.
    use = t[0].rmsd + std::fabs(t[0].dE) * 100 <= t[1].rmsd + std::fabs(t[1].dE) * 100 ? 0 : 1;
    char b[300];
    std::snprintf(b, sizeof b, "Gap between the path and %s: the energies differ by %.4f Eh "
                  "(%.1f kJ/mol) and the structures by %.2f \xC3\x85 after fitting.",
                  next.name.c_str(), t[use].dE, t[use].dE * EnergyUnitChoice::KJ_PER_HARTREE, t[use].rmsd);
    link.text = b;
    link.reversed = use == 1;
    link.dE = t[use].dE;
    link.rmsd = t[use].rmsd;
    if (!opt.acceptGap) return false;
    link.text += " Joined anyway.";
  } else {
    link.reversed = use == 1;
    link.dE = t[use].dE;
    link.rmsd = t[use].rmsd;
    link.text = std::string(link.reversed ? "Turned round and joined: " : "Joined: ") + next.name +
                " starts where the path so far ends.";
  }
  const Step s = use ? detail::reversedStep(next) : next;
  int ts = detail::tsPoint(next);
  if (use && ts >= 0) ts = (int)next.coord.size() - 1 - ts;
  const int stepNo = (int)j.stepNames.size();
  j.stepNames.push_back(next.name);
  j.links.push_back(link);
  const int at = (int)j.mark.size() - 1;
  // The shared point is in the path already.
  detail::append(j, s, link.matched ? 1 : 0, t[use].perm, stepNo, ts);
  j.mark[at] = detail::junctionMark(j, at, stepNo - 1, stepNo);
  return true;
}

// Takes the step added last off again; false if only one is left.  The point it
// shared with the step before becomes that step's end.
inline bool removeLast(Joined& j)
{
  if (j.stepNames.size() < 2) return false;
  if (j.links.back().first) {
    int n = 0;
    while (j.stepOf[n + 1] == 0) n++;       // the shared point stays
    const double x0 = j.x[n];
    j.x.erase(j.x.begin(), j.x.begin() + n);
    j.hartree.erase(j.hartree.begin(), j.hartree.begin() + n);
    j.frames.erase(j.frames.begin(), j.frames.begin() + n);
    j.mark.erase(j.mark.begin(), j.mark.begin() + n);
    j.stepOf.erase(j.stepOf.begin(), j.stepOf.begin() + n);
    for (double& x : j.x) x -= x0;
    for (int& s : j.stepOf) s = s > 0 ? s - 1 : 0;
    j.mark.front() = "Reactant";
    j.stepNames.erase(j.stepNames.begin());
    j.links.pop_back();
    return true;
  }
  const int last = (int)j.stepNames.size() - 1;
  while (!j.stepOf.empty() && j.stepOf.back() == last) {
    j.x.pop_back(); j.hartree.pop_back(); j.frames.pop_back();
    j.mark.pop_back(); j.stepOf.pop_back();
  }
  if (!j.mark.empty()) j.mark.back() = "";
  j.stepNames.pop_back();
  j.links.pop_back();
  return true;
}

}

#endif
