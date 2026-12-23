#include "tdat/CifOrder.H"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>

using namespace std;

namespace CifOrder {

namespace {

const double kEV = 14.39964;       // e^2 / (4 pi eps0) in eV Angstrom

void cross(const double* a, const double* b, double* c)
{
  c[0] = a[1]*b[2] - a[2]*b[1];
  c[1] = a[2]*b[0] - a[0]*b[2];
  c[2] = a[0]*b[1] - a[1]*b[0];
}
double dot(const double* a, const double* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

// Counts of each species on the m*N places of one orbit, or false.
bool counts(const vector<Species>& sp, int places, vector<int>& c)
{
  c.clear();
  int sum = 0;
  for (size_t s = 0; s < sp.size(); s++) {
    double want = sp[s].occ * places;
    int k = (int)floor(want + 0.5);
    if (fabs(k - want) > 0.01 * places || (sp[s].occ > 0 && k < 1)) return false;
    c.push_back(k);
    sum += k;
  }
  return sum == places;
}

double multinomial(const vector<int>& c)
{
  double r = 1;
  int n = 0;
  for (size_t s = 0; s < c.size(); s++)
    for (int k = 1; k <= c[s]; k++) r = r * (++n) / k;
  return r;
}

}  // namespace

double potential(const double cell[3][3], const double r0[3])
{
  double bc[3];
  cross(cell[1], cell[2], bc);
  const double V = fabs(dot(cell[0], bc));
  const double alpha = sqrt(M_PI) / cbrt(V);
  const double rc = 3.5 / alpha, kc = 2 * alpha * 3.5;
  // Reciprocal vectors and heights of the cell.
  double rec[3][3], h[3];
  cross(cell[1], cell[2], rec[0]);
  cross(cell[2], cell[0], rec[1]);
  cross(cell[0], cell[1], rec[2]);
  for (int i = 0; i < 3; i++) {
    double d = dot(rec[i], cell[i]);
    h[i] = fabs(d) / sqrt(dot(rec[i], rec[i]));
    for (int k = 0; k < 3; k++) rec[i][k] *= 2 * M_PI / d;
  }
  // r wrapped into the cell centred on the origin.
  double fr[3], r[3] = {0, 0, 0};
  for (int i = 0; i < 3; i++) {
    fr[i] = dot(r0, rec[i]) / (2 * M_PI);
    fr[i] -= floor(fr[i] + 0.5);
  }
  for (int i = 0; i < 3; i++)
    for (int k = 0; k < 3; k++) r[k] += fr[i] * cell[i][k];
  const bool self = dot(r, r) < 1e-12;

  double sum = 0;
  int nr[3], nk[3];
  for (int i = 0; i < 3; i++) {
    nr[i] = (int)ceil(rc / h[i]) + 1;
    nk[i] = (int)floor(kc * sqrt(dot(cell[i], cell[i])) / (2 * M_PI)) + 1;
  }
  for (int a = -nr[0]; a <= nr[0]; a++)
    for (int b = -nr[1]; b <= nr[1]; b++)
      for (int c = -nr[2]; c <= nr[2]; c++) {
        if (self && !a && !b && !c) continue;
        double x[3];
        for (int k = 0; k < 3; k++)
          x[k] = r[k] + a*cell[0][k] + b*cell[1][k] + c*cell[2][k];
        double d = sqrt(dot(x, x));
        if (d < rc) sum += erfc(alpha * d) / d;
      }
  double rs = 0;
  for (int a = -nk[0]; a <= nk[0]; a++)
    for (int b = -nk[1]; b <= nk[1]; b++)
      for (int c = -nk[2]; c <= nk[2]; c++) {
        if (!a && !b && !c) continue;
        double k[3];
        for (int q = 0; q < 3; q++) k[q] = a*rec[0][q] + b*rec[1][q] + c*rec[2][q];
        double k2 = dot(k, k);
        if (k2 > kc * kc) continue;
        rs += exp(-k2 / (4 * alpha * alpha)) / k2 * cos(dot(k, r));
      }
  sum += 4 * M_PI / V * rs - M_PI / (alpha * alpha * V);
  if (self) sum -= 2 * alpha / sqrt(M_PI);
  return sum;
}

bool run(const Problem& p, Result& out)
{
  out = Result();
  if (p.mixed.empty()) { out.message = "There is no partly occupied site."; return false; }

  // Species lists with the vacancy.
  vector<vector<Species> > spl(p.mixed.size());
  for (size_t i = 0; i < p.mixed.size(); i++) {
    spl[i] = p.mixed[i].sp;
    double tot = 0;
    for (size_t s = 0; s < spl[i].size(); s++) tot += spl[i][s].occ;
    if (tot < 0.99) {
      Species v; v.occ = 1 - tot;
      spl[i].push_back(v);
    }
  }
  map<int, int> m;             // places of each orbit in one cell
  map<int, size_t> first;
  for (size_t i = 0; i < p.mixed.size(); i++) {
    if (!m[p.mixed[i].orbit]++) first[p.mixed[i].orbit] = i;
  }

  int N = 0;
  for (int n = 1; n <= p.maxCells && !N; n++) {
    bool ok = true;
    for (map<int, int>::iterator o = m.begin(); o != m.end() && ok; ++o) {
      vector<int> c;
      ok = counts(spl[first[o->first]], o->second * n, c);
    }
    if (ok) N = n;
  }
  if (!N) {
    out.message = "No cell of up to " + to_string(p.maxCells) +
        " unit cells fits the occupancies of the partly occupied sites.";
    return false;
  }
  if ((int)p.mixed.size() * N > 256) {
    out.message = "The partly occupied sites of a cell of " + to_string(N) +
        " unit cells are more than 256.";
    return false;
  }

  // Shape: the longest shortest edge, then the most compact.
  double len[3];
  for (int i = 0; i < 3; i++) len[i] = sqrt(dot(p.cell[i], p.cell[i]));
  double bestMin = -1, bestMax = 0;
  for (int a = 1; a <= N; a++) if (N % a == 0)
    for (int b = 1; b <= N / a; b++) if ((N / a) % b == 0) {
      int c = N / a / b, nn[3] = {a, b, c};
      double mn = 1e30, mx = 0;
      for (int i = 0; i < 3; i++) {
        mn = min(mn, nn[i] * len[i]);
        mx = max(mx, nn[i] * len[i]);
      }
      if (mn > bestMin + 1e-9 || (fabs(mn - bestMin) < 1e-9 && mx < bestMax - 1e-9)) {
        bestMin = mn; bestMax = mx;
        for (int i = 0; i < 3; i++) out.n[i] = nn[i];
      }
    }

  double sc[3][3];
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) sc[i][k] = out.n[i] * p.cell[i][k];
  for (int a = 0; a < out.n[0]; a++) for (int b = 0; b < out.n[1]; b++)
    for (int c = 0; c < out.n[2]; c++)
      for (size_t i = 0; i < p.mixed.size(); i++) {
        Position q;
        q.f[0] = (p.mixed[i].f[0] + a) / out.n[0];
        q.f[1] = (p.mixed[i].f[1] + b) / out.n[1];
        q.f[2] = (p.mixed[i].f[2] + c) / out.n[2];
        q.src = (int)i;
        q.sp = spl[i];
        out.pos.push_back(q);
      }
  const int M = (int)out.pos.size();

  // Species ids over the whole problem: the same name and charge are alike.
  map<pair<string, double>, int> ids;
  vector<double> qs;
  vector<vector<int> > sid(M);
  for (int i = 0; i < M; i++)
    for (size_t s = 0; s < out.pos[i].sp.size(); s++) {
      pair<string, double> key(out.pos[i].sp[s].name, out.pos[i].sp[s].charge);
      if (!ids.count(key)) { int k = (int)ids.size(); ids[key] = k; qs.push_back(key.second); }
      sid[i].push_back(ids[key]);
    }
  const int S = (int)ids.size();
  vector<double> J(S * S);
  for (int a = 0; a < S; a++) for (int b = 0; b < S; b++)
    J[a*S + b] = p.coulomb ? qs[a] * qs[b] * kEV : (a == b ? 1.0 : 0.0);

  // Cartesian places, the pair potentials, the potential of the fixed atoms.
  vector<double> xyz(3 * M);
  for (int i = 0; i < M; i++)
    for (int k = 0; k < 3; k++)
      xyz[3*i + k] = out.pos[i].f[0]*sc[0][k] + out.pos[i].f[1]*sc[1][k] + out.pos[i].f[2]*sc[2][k];
  vector<double> phi((size_t)M * M, 0.0), fieldFixed(M, 0.0);
  for (int i = 0; i < M; i++)
    for (int j = i + 1; j < M; j++) {
      double d[3] = {xyz[3*j] - xyz[3*i], xyz[3*j+1] - xyz[3*i+1], xyz[3*j+2] - xyz[3*i+2]};
      phi[(size_t)i*M + j] = phi[(size_t)j*M + i] = potential(sc, d);
    }
  if (p.coulomb)
    for (int i = 0; i < M; i++)
      for (size_t f = 0; f < p.fixed.size(); f++)
        for (int a = 0; a < out.n[0]; a++) for (int b = 0; b < out.n[1]; b++)
          for (int c = 0; c < out.n[2]; c++) {
            double fx[3] = {(p.fixed[f].f[0] + a) / out.n[0], (p.fixed[f].f[1] + b) / out.n[1],
                            (p.fixed[f].f[2] + c) / out.n[2]}, d[3];
            for (int k = 0; k < 3; k++)
              d[k] = fx[0]*sc[0][k] + fx[1]*sc[1][k] + fx[2]*sc[2][k] - xyz[3*i + k];
            fieldFixed[i] += p.fixed[f].q * potential(sc, d) * kEV;
          }
  // Energy of species s on site i from the fixed atoms.
  auto qv = [&](int s, int i) { return p.coulomb ? qs[s] * fieldFixed[i] : 0.0; };

  // The places of each orbit and the species counts.
  map<int, vector<int> > places;
  for (int i = 0; i < M; i++) places[p.mixed[out.pos[i].src].orbit].push_back(i);
  vector<vector<int> > orbitPlaces;
  vector<vector<int> > orbitCounts;
  double total = 1;
  for (map<int, vector<int> >::iterator o = places.begin(); o != places.end(); ++o) {
    vector<int> c;
    counts(out.pos[o->second[0]].sp, (int)o->second.size(), c);
    orbitPlaces.push_back(o->second);
    orbitCounts.push_back(c);
    total = min(1e18, total * multinomial(c));
  }

  auto energy = [&](const vector<int>& sp) {
    double e = 0;
    for (int i = 0; i < M; i++) {
      int a = sid[i][sp[i]];
      e += qv(a, i);
      for (int j = i + 1; j < M; j++) e += J[a*S + sid[j][sp[j]]] * phi[(size_t)i*M + j];
    }
    return e;
  };

  vector<pair<double, vector<int> > > found;
  out.exact = total <= p.maxExact;
  if (out.exact) {
    vector<vector<vector<int> > > perms(orbitPlaces.size());
    for (size_t o = 0; o < orbitPlaces.size(); o++) {
      vector<int> v;
      for (size_t s = 0; s < orbitCounts[o].size(); s++) v.insert(v.end(), orbitCounts[o][s], (int)s);
      do perms[o].push_back(v); while (next_permutation(v.begin(), v.end()));
    }
    vector<size_t> at(perms.size(), 0);
    vector<int> sp(M, 0);
    for (bool more = true; more; ) {
      for (size_t o = 0; o < perms.size(); o++)
        for (size_t k = 0; k < orbitPlaces[o].size(); k++) sp[orbitPlaces[o][k]] = perms[o][at[o]][k];
      found.push_back(make_pair(energy(sp), sp));
      size_t o = 0;
      while (o < at.size() && ++at[o] == perms[o].size()) at[o++] = 0;
      more = o < at.size();
    }
  } else {
    // mt19937 and % so that every platform gives the same answer.
    mt19937 rng(1);
    for (int st = 0; st < p.starts; st++) {
      vector<int> sp(M, 0);
      for (size_t o = 0; o < orbitPlaces.size(); o++) {
        vector<int> v;
        for (size_t s = 0; s < orbitCounts[o].size(); s++) v.insert(v.end(), orbitCounts[o][s], (int)s);
        for (size_t k = v.size(); k > 1; k--) swap(v[k-1], v[rng() % k]);
        for (size_t k = 0; k < v.size(); k++) sp[orbitPlaces[o][k]] = v[k];
      }
      // u[s][i]: sum of phi(i,j) over the sites j that hold species s.
      vector<double> u((size_t)S * M, 0.0);
      for (int j = 0; j < M; j++)
        for (int i = 0; i < M; i++) u[(size_t)sid[j][sp[j]] * M + i] += phi[(size_t)i*M + j];
      auto h = [&](int t, int i) {
        double e = qv(t, i);
        for (int s = 0; s < S; s++) e += J[t*S + s] * u[(size_t)s*M + i];
        return e;
      };
      for (bool better = true; better; ) {
        better = false;
        for (size_t o = 0; o < orbitPlaces.size(); o++)
          for (size_t x = 0; x < orbitPlaces[o].size(); x++)
            for (size_t y = x + 1; y < orbitPlaces[o].size(); y++) {
              int i = orbitPlaces[o][x], j = orbitPlaces[o][y];
              if (sp[i] == sp[j]) continue;
              int a = sid[i][sp[i]], b = sid[j][sp[j]];
              if (a == b) continue;
              double pij = phi[(size_t)i*M + j];
              double gi = h(b, i) - J[b*S + b] * pij - (h(a, i) - J[a*S + b] * pij);
              double gj = h(a, j) - J[a*S + a] * pij - (h(b, j) - J[b*S + a] * pij);
              if (gi + gj < -1e-9) {
                for (int k = 0; k < M; k++) {
                  u[(size_t)a*M + k] += phi[(size_t)k*M + j] - phi[(size_t)k*M + i];
                  u[(size_t)b*M + k] += phi[(size_t)k*M + i] - phi[(size_t)k*M + j];
                }
                swap(sp[i], sp[j]);
                better = true;
              }
            }
      }
      found.push_back(make_pair(energy(sp), sp));
    }
  }

  sort(found.begin(), found.end(),
       [](const pair<double, vector<int> >& a, const pair<double, vector<int> >& b) {
         return a.first < b.first - 1e-12; });
  for (size_t i = 0; i < found.size(); i++) {
    if (!out.best.empty() && fabs(found[i].first - out.best.back().energy) < 1e-4) {
      out.best.back().count++;
      continue;
    }
    if (out.best.size() == 5) break;
    Arrangement a;
    a.energy = found[i].first;
    a.species = found[i].second;
    out.best.push_back(a);
  }
  return true;
}

}  // namespace CifOrder
