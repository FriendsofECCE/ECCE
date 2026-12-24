#include "tdat/SurfaceArea.H"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

#include "tdat/TPerTab.H"

using std::vector;

namespace SurfaceArea {

namespace {

const double PI = 3.14159265358979323846;

struct Bondi { int z; double r; };
const Bondi bondi[] = {
  {1, 1.20}, {2, 1.40}, {3, 1.82}, {6, 1.70}, {7, 1.55}, {8, 1.52}, {9, 1.47},
  {10, 1.54}, {11, 2.27}, {12, 1.73}, {14, 2.10}, {15, 1.80}, {16, 1.80},
  {17, 1.75}, {18, 1.88}, {19, 2.75}, {28, 1.63}, {29, 1.40}, {30, 1.39},
  {31, 1.87}, {33, 1.85}, {34, 1.90}, {35, 1.85}, {36, 2.02}, {46, 1.63},
  {47, 1.72}, {48, 1.58}, {49, 1.93}, {50, 2.17}, {52, 2.06}, {53, 1.98},
  {54, 2.16}, {78, 1.75}, {79, 1.66}, {80, 1.55}, {81, 1.96}, {82, 2.02},
  {92, 1.86}};

/// Atoms in cubic cells no smaller than the longest contact looked for.
class Cells
{
public:
  Cells(const vector<double>& xyz, double size) : p_xyz(xyz), p_size(size)
  {
    const size_t n = xyz.size() / 3;
    for (int k = 0; k < 3; k++) {
      double hi = p_lo[k] = xyz[k];
      for (size_t a = 1; a < n; a++) {
        p_lo[k] = std::min(p_lo[k], xyz[3 * a + k]);
        hi = std::max(hi, xyz[3 * a + k]);
      }
      p_span[k] = hi - p_lo[k];
    }
    //  Atoms far apart must not ask for more cells than the memory holds.
    while (count(0) * count(1) * count(2) > 8.0 * n + 64) p_size *= 1.3;
    for (int k = 0; k < 3; k++) p_n[k] = (int)count(k);
    p_cell.resize((size_t)p_n[0] * p_n[1] * p_n[2]);
    for (size_t a = 0; a < n; a++) p_cell[index(at(a, 0), at(a, 1), at(a, 2))].push_back((int)a);
  }
  template <class F> void near(size_t a, F visit) const
  {
    for (int z = std::max(0, at(a, 2) - 1); z <= std::min(p_n[2] - 1, at(a, 2) + 1); z++)
      for (int y = std::max(0, at(a, 1) - 1); y <= std::min(p_n[1] - 1, at(a, 1) + 1); y++)
        for (int x = std::max(0, at(a, 0) - 1); x <= std::min(p_n[0] - 1, at(a, 0) + 1); x++)
          for (int b : p_cell[index(x, y, z)])
            if ((size_t)b != a) visit((size_t)b);
  }

private:
  double count(int k) const { return std::floor(p_span[k] / p_size) + 1; }
  int at(size_t a, int k) const
  {
    return std::min(p_n[k] - 1, (int)((p_xyz[3 * a + k] - p_lo[k]) / p_size));
  }
  size_t index(int x, int y, int z) const { return ((size_t)z * p_n[1] + y) * p_n[0] + x; }

  const vector<double>& p_xyz;
  double p_size, p_lo[3], p_span[3];
  int p_n[3];
  vector<vector<int>> p_cell;
};

/// Evenly spread unit vectors (golden spiral).
vector<double> sphere(int n)
{
  vector<double> p;
  const double turn = PI * (3 - std::sqrt(5.0));
  for (int i = 0; i < n; i++) {
    const double z = 1 - (2 * i + 1.0) / n, r = std::sqrt(1 - z * z);
    p.insert(p.end(), {r * std::cos(turn * i), r * std::sin(turn * i), z});
  }
  return p;
}

void check(const vector<double>& xyz, const vector<double>& radii, double probe)
{
  if (xyz.size() != 3 * radii.size()) throw std::invalid_argument("coordinates and radii differ in number");
  if (!(probe >= 0)) throw std::invalid_argument("the probe radius is negative");
  for (double v : xyz) if (!std::isfinite(v)) throw std::invalid_argument("a coordinate is not a number");
}

}  // namespace

const char *name(RadiusSet set) { return set == BONDI ? "Bondi" : "ECCE"; }

Radius radius(int z, RadiusSet set)
{
  TPerTab table;
  if (set == BONDI) {
    for (const Bondi& b : bondi) if (b.z == z) return {b.r, false};
  } else if (z > 0 && table.vwr(z) > 0) {
    return {table.vwr(z), false};
  }
  const double covalent = z > 0 ? table.covalentRadius(z) : 0;
  return {covalent > 0 ? covalent + 0.8 : 1.8, true};
}

vector<bool> polarAtoms(const vector<int>& z, const vector<double>& xyz)
{
  vector<bool> polar(z.size());
  if (z.empty()) return polar;
  const Cells cells(xyz, 1.5);
  for (size_t a = 0; a < z.size(); a++) {
    if (z[a] != 1) { polar[a] = z[a] == 7 || z[a] == 8; continue; }
    double best = 1.25 * 1.25;
    cells.near(a, [&](size_t b) {
      if (z[b] <= 1) return;
      double d2 = 0;
      for (int k = 0; k < 3; k++) d2 += std::pow(xyz[3 * a + k] - xyz[3 * b + k], 2);
      if (d2 < best) { best = d2; polar[a] = z[b] == 7 || z[b] == 8; }
    });
  }
  return polar;
}

double Areas::of(const vector<bool>& flagged) const
{
  double sum = 0;
  for (size_t a = 0; a < atom.size() && a < flagged.size(); a++) if (flagged[a]) sum += atom[a];
  return sum;
}

Areas accessible(const vector<double>& xyz, const vector<double>& radii, double probe, int points)
{
  check(xyz, radii, probe);
  if (points < 1) throw std::invalid_argument("the number of points must be at least 1");
  Areas out;
  const size_t n = radii.size();
  out.atom.assign(n, 0);
  if (!n) return out;
  const vector<double> unit = sphere(points);
  double mean[3] = {0, 0, 0};
  for (size_t i = 0; i < unit.size(); i++) mean[i % 3] += unit[i] / points;
  //  Spheres that overlap, directly or through others, form one body.
  vector<size_t> body(n);
  std::iota(body.begin(), body.end(), size_t(0));
  const auto root = [&body](size_t a) {
    while (body[a] != a) a = body[a] = body[body[a]];
    return a;
  };
  vector<double> flux(3 * n);
  const Cells cells(xyz, std::max(0.5, 2 * (*std::max_element(radii.begin(), radii.end()) + probe)));
  //  A point u on sphere a is inside sphere b when u.d > limit.
  struct Other { double d[3], limit; };
  vector<Other> others;
  for (size_t a = 0; a < n; a++) {
    const double R = radii[a] + probe;
    bool buried = !(R > 0);
    others.clear();
    cells.near(a, [&](size_t b) {
      const double S = radii[b] + probe;
      Other o;
      double d2 = 0;
      for (int k = 0; k < 3; k++) { o.d[k] = xyz[3 * b + k] - xyz[3 * a + k]; d2 += o.d[k] * o.d[k]; }
      if (d2 >= (R + S) * (R + S)) return;
      body[root(b)] = root(a);
      const double d = std::sqrt(d2);
      //  Two equal spheres in one place count once, as the first.
      if (d + R < S || (d + R <= S + 1e-9 && b < a)) { buried = true; return; }
      if (d + S <= R + 1e-9) return;
      o.limit = (R * R + d2 - S * S) / (2 * R);
      others.push_back(o);
    });
    if (buried) continue;
    //  Those that cut off most come first, and the last hit before them.
    std::sort(others.begin(), others.end(), [](const Other& p, const Other& q) { return p.limit < q.limit; });
    int free = 0;
    double sum[3] = {0, 0, 0};
    size_t last = 0;
    for (int i = 0; i < points; i++) {
      const double *u = &unit[3 * i];
      const auto inside = [&](const Other& o) {
        return u[0] * o.d[0] + u[1] * o.d[1] + u[2] * o.d[2] > o.limit;
      };
      if (last < others.size() && inside(others[last])) continue;
      size_t b = 0;
      while (b < others.size() && !inside(others[b])) b++;
      if (b < others.size()) { last = b; continue; }
      free++;
      for (int k = 0; k < 3; k++) sum[k] += u[k];
    }
    const double each = 4 * PI * R * R / points;
    out.atom[a] = free * each;
    out.area += out.atom[a];
    //  Divergence theorem; a free sphere has exactly no flux.
    out.volume += each * free * R / 3;
    for (int k = 0; k < 3; k++) flux[3 * a + k] = each * (sum[k] - free * mean[k]);
  }
  //  The distance from the origin multiplies the error of the points: each body
  //  has its own, in its middle.
  vector<double> centre(3 * n), size(n);
  for (size_t a = 0; a < n; a++) {
    const size_t r = root(a);
    size[r]++;
    for (int k = 0; k < 3; k++) centre[3 * r + k] += xyz[3 * a + k];
  }
  for (size_t a = 0; a < n; a++) {
    const size_t r = root(a);
    for (int k = 0; k < 3; k++) out.volume += flux[3 * a + k] * (xyz[3 * a + k] - centre[3 * r + k] / size[r]) / 3;
  }
  return out;
}

Areas shared(const MolSurface::Mesh& m, size_t atoms)
{
  Areas out;
  out.atom.assign(atoms, 0);
  out.volume = m.volume;
  for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
    double u[3], w[3];
    for (int k = 0; k < 3; k++) {
      u[k] = m.xyz[3 * m.tri[t + 1] + k] - m.xyz[3 * m.tri[t] + k];
      w[k] = m.xyz[3 * m.tri[t + 2] + k] - m.xyz[3 * m.tri[t] + k];
    }
    const double x = u[1] * w[2] - u[2] * w[1], y = u[2] * w[0] - u[0] * w[2], z = u[0] * w[1] - u[1] * w[0];
    const double area = 0.5 * std::sqrt(x * x + y * y + z * z);
    out.area += area;
    for (int k = 0; k < 3; k++) {
      const int a = m.atom[m.tri[t + k]];
      if (a >= 0 && (size_t)a < atoms) out.atom[a] += area / 3;
    }
  }
  return out;
}

Areas excluded(const vector<double>& xyz, const vector<double>& radii, double probe, double spacing)
{
  check(xyz, radii, probe);
  if (radii.empty()) return Areas();
  if (!(spacing > 0)) spacing = MolSurface::fittingSpacing(xyz, radii, probe);
  return shared(MolSurface::measured(xyz, radii, MolSurface::EXCLUDED, probe, spacing), radii.size());
}

}  // namespace SurfaceArea
