#include "dock/MolSurface.H"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>

using std::vector;

namespace MolSurface {
namespace {

const float INF = 1e20f;

// Felzenszwalb-Huttenlocher squared distance along one line.
void edt1(const float *f, float *d, int n, int *v, float *z)
{
  int k = 0;
  v[0] = 0;
  z[0] = -1e30f;
  z[1] = 1e30f;
  for (int q = 1; q < n; q++) {
    float s;
    for (;;) {
      const int p = v[k];
      s = ((f[q] + (float)q * q) - (f[p] + (float)p * p)) / (2.0f * (q - p));
      if (s <= z[k]) { if (k == 0) break; k--; } else break;
    }
    if (s <= z[k]) { v[0] = q; z[0] = -1e30f; z[1] = 1e30f; k = 0; continue; }
    k++;
    v[k] = q;
    z[k] = s;
    z[k + 1] = 1e30f;
  }
  k = 0;
  for (int q = 0; q < n; q++) {
    while (z[k + 1] < q) k++;
    const float dq = (float)(q - v[k]);
    d[q] = dq * dq + f[v[k]];
  }
}

struct Grid {
  int nx, ny, nz;
  double h;                       // spacing
  double o[3];                    // corner
  double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};   // the atoms' box
  size_t size() const { return (size_t)nx * ny * nz; }
  size_t idx(int i, int j, int k) const { return ((size_t)k * ny + j) * nx + i; }
};

Grid makeGrid(const vector<double>& c, const vector<double>& rad, double probe, double h)
{
  Grid g;
  const int na = (int)rad.size();
  double rmax = 0;
  for (int a = 0; a < na; a++) {
    rmax = std::max(rmax, rad[a]);
    for (int k = 0; k < 3; k++) {
      g.lo[k] = std::min(g.lo[k], c[3 * a + k]);
      g.hi[k] = std::max(g.hi[k], c[3 * a + k]);
    }
  }
  const double pad = rmax + 2 * probe + 2 * h;
  int n[3];
  for (int k = 0; k < 3; k++) {
    g.o[k] = g.lo[k] - pad;
    n[k] = (int)std::ceil((g.hi[k] - g.lo[k] + 2 * pad) / h) + 1;
  }
  g.h = h;
  g.nx = n[0]; g.ny = n[1]; g.nz = n[2];
  return g;
}

// 1 where the probe centre can be and be reached from outside.
vector<unsigned char> exterior(const Grid& g, const vector<double>& c, const vector<double>& rad,
                               double probe)
{
  const double h = g.h;
  const double *o = g.o;
  const int na = (int)rad.size(), n[3] = {g.nx, g.ny, g.nz};
  const size_t N = g.size();
  // 1 = probe centre forbidden (inside some atom's radius + probe).
  vector<unsigned char> forb(N, 0);
  for (int a = 0; a < na; a++) {
    const double R = rad[a] + probe, R2 = R * R;
    int a0[3], a1[3];
    for (int k = 0; k < 3; k++) {
      a0[k] = std::max(0, (int)std::ceil((c[3 * a + k] - R - o[k]) / h));
      a1[k] = std::min(n[k] - 1, (int)std::floor((c[3 * a + k] + R - o[k]) / h));
    }
    for (int kz = a0[2]; kz <= a1[2]; kz++) {
      const double dz = o[2] + kz * h - c[3 * a + 2];
      for (int ky = a0[1]; ky <= a1[1]; ky++) {
        const double dy = o[1] + ky * h - c[3 * a + 1];
        const double r2 = R2 - dz * dz - dy * dy;
        if (r2 < 0) continue;
        for (int kx = a0[0]; kx <= a1[0]; kx++) {
          const double dx = o[0] + kx * h - c[3 * a];
          if (dx * dx <= r2) forb[g.idx(kx, ky, kz)] = 1;
        }
      }
    }
  }
  // Flood the reachable exterior from the grid corner (padded, so free).
  vector<unsigned char> ext(N, 0);
  vector<size_t> stack;
  stack.push_back(0);
  ext[0] = 1;
  while (!stack.empty()) {
    const size_t p = stack.back();
    stack.pop_back();
    const int i = (int)(p % g.nx), j = (int)((p / g.nx) % g.ny), k = (int)(p / ((size_t)g.nx * g.ny));
    const int di[6] = {-1, 1, 0, 0, 0, 0}, dj[6] = {0, 0, -1, 1, 0, 0}, dk[6] = {0, 0, 0, 0, -1, 1};
    for (int s = 0; s < 6; s++) {
      const int a = i + di[s], b = j + dj[s], d = k + dk[s];
      if (a < 0 || b < 0 || d < 0 || a >= g.nx || b >= g.ny || d >= g.nz) continue;
      const size_t q = g.idx(a, b, d);
      if (!ext[q] && !forb[q]) { ext[q] = 1; stack.push_back(q); }
    }
  }
  return ext;
}

// Distance to the nearest reachable grid point, less the probe radius.
vector<float> excludedField(const Grid& g, const vector<unsigned char>& ext, double probe)
{
  const double h = g.h;
  const size_t N = g.size();
  // Squared distance (voxels) to the nearest reachable probe centre.
  vector<float> D(N), tmp(N);
  for (size_t p = 0; p < N; p++) D[p] = ext[p] ? 0.0f : INF;
  const int L = std::max(g.nx, std::max(g.ny, g.nz));
  vector<float> f(L), d(L), z(L + 1);
  vector<int> v(L);
  for (int k = 0; k < g.nz; k++)
    for (int j = 0; j < g.ny; j++) {
      for (int i = 0; i < g.nx; i++) f[i] = D[g.idx(i, j, k)];
      edt1(f.data(), d.data(), g.nx, v.data(), z.data());
      for (int i = 0; i < g.nx; i++) tmp[g.idx(i, j, k)] = d[i];
    }
  for (int k = 0; k < g.nz; k++)
    for (int i = 0; i < g.nx; i++) {
      for (int j = 0; j < g.ny; j++) f[j] = tmp[g.idx(i, j, k)];
      edt1(f.data(), d.data(), g.ny, v.data(), z.data());
      for (int j = 0; j < g.ny; j++) D[g.idx(i, j, k)] = d[j];
    }
  for (int j = 0; j < g.ny; j++)
    for (int i = 0; i < g.nx; i++) {
      for (int k = 0; k < g.nz; k++) f[k] = D[g.idx(i, j, k)];
      edt1(f.data(), d.data(), g.nz, v.data(), z.data());
      for (int k = 0; k < g.nz; k++) tmp[g.idx(i, j, k)] = d[k];
    }
  // Field: positive inside the solid, in Angstrom.
  for (size_t p = 0; p < N; p++)
    D[p] = (tmp[p] >= INF ? 1e3f : (float)(std::sqrt((double)tmp[p]) * h)) - (float)probe;
  return D;
}

// Triangulate F = 0 (F > 0 inside), with outward normals.
void contour(const Grid& g, const vector<float>& F, Mesh& m)
{
  const double h = g.h;
  const double *o = g.o;
  const size_t N = g.size();
  // Marching tetrahedra: six tetrahedra around each cube's main diagonal.
  static const int corner[8][3] = {{0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
  static const int tets[6][4] = {{0,5,1,6},{0,1,2,6},{0,2,3,6},{0,3,7,6},{0,7,4,6},{0,4,5,6}};
  std::unordered_map<uint64_t, int> edgeVert;
  auto vertexOn = [&](size_t a, size_t b) -> int {
    if (a > b) std::swap(a, b);
    const uint64_t key = (uint64_t)a * N + b;
    auto it = edgeVert.find(key);
    if (it != edgeVert.end()) return it->second;
    const float fa = F[a], fb = F[b];
    const float t = fa / (fa - fb);
    int ia[3] = {(int)(a % g.nx), (int)((a / g.nx) % g.ny), (int)(a / ((size_t)g.nx * g.ny))};
    int ib[3] = {(int)(b % g.nx), (int)((b / g.nx) % g.ny), (int)(b / ((size_t)g.nx * g.ny))};
    for (int k = 0; k < 3; k++)
      m.xyz.push_back((float)(o[k] + h * (ia[k] + t * (ib[k] - ia[k]))));
    const int id = (int)(m.xyz.size() / 3) - 1;
    edgeVert[key] = id;
    return id;
  };
  for (int k = 0; k + 1 < g.nz; k++)
    for (int j = 0; j + 1 < g.ny; j++)
      for (int i = 0; i + 1 < g.nx; i++) {
        size_t id[8];
        float val[8];
        bool anyIn = false, anyOut = false;
        for (int q = 0; q < 8; q++) {
          id[q] = g.idx(i + corner[q][0], j + corner[q][1], k + corner[q][2]);
          val[q] = F[id[q]];
          (val[q] > 0 ? anyIn : anyOut) = true;
        }
        if (!(anyIn && anyOut)) continue;
        for (int t = 0; t < 6; t++) {
          int in[4], out[4], ni = 0, no = 0;
          for (int q = 0; q < 4; q++) {
            const int cq = tets[t][q];
            if (val[cq] > 0) in[ni++] = cq; else out[no++] = cq;
          }
          if (ni == 0 || no == 0) continue;
          auto emit = [&](int a, int b, int cc) { m.tri.push_back(a); m.tri.push_back(b); m.tri.push_back(cc); };
          if (ni == 1) {
            emit(vertexOn(id[in[0]], id[out[0]]), vertexOn(id[in[0]], id[out[1]]),
                 vertexOn(id[in[0]], id[out[2]]));
          } else if (no == 1) {
            emit(vertexOn(id[out[0]], id[in[0]]), vertexOn(id[out[0]], id[in[1]]),
                 vertexOn(id[out[0]], id[in[2]]));
          } else {
            const int a = vertexOn(id[in[0]], id[out[0]]), b = vertexOn(id[in[0]], id[out[1]]);
            const int cc = vertexOn(id[in[1]], id[out[1]]), d = vertexOn(id[in[1]], id[out[0]]);
            emit(a, b, cc);
            emit(a, cc, d);
          }
        }
      }
  edgeVert.clear();

  // Normals = -grad F (outward), by central differences on the field.
  const size_t nv = m.xyz.size() / 3;
  m.normal.assign(3 * nv, 0.0f);
  m.atom.assign(nv, 0);
  auto at = [&](int i, int j, int k) {
    i = std::min(std::max(i, 0), g.nx - 1);
    j = std::min(std::max(j, 0), g.ny - 1);
    k = std::min(std::max(k, 0), g.nz - 1);
    return F[g.idx(i, j, k)];
  };
  for (size_t p = 0; p < nv; p++) {
    const double fx = (m.xyz[3 * p] - o[0]) / h, fy = (m.xyz[3 * p + 1] - o[1]) / h,
                 fz = (m.xyz[3 * p + 2] - o[2]) / h;
    const int i = (int)std::floor(fx), j = (int)std::floor(fy), k = (int)std::floor(fz);
    float gr[3] = {0, 0, 0};
    for (int dk = 0; dk < 2; dk++) for (int dj = 0; dj < 2; dj++) for (int di = 0; di < 2; di++) {
      gr[0] += at(i + di + 1, j + dj, k + dk) - at(i + di - 1, j + dj, k + dk);
      gr[1] += at(i + di, j + dj + 1, k + dk) - at(i + di, j + dj - 1, k + dk);
      gr[2] += at(i + di, j + dj, k + dk + 1) - at(i + di, j + dj, k + dk - 1);
    }
    float len = std::sqrt(gr[0] * gr[0] + gr[1] * gr[1] + gr[2] * gr[2]);
    if (len < 1e-9f) len = 1;
    for (int q = 0; q < 3; q++) m.normal[3 * p + q] = -gr[q] / len;
  }
  // Wind every triangle to agree with its vertex normals.
  for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
    const float *A = &m.xyz[3 * m.tri[t]], *B = &m.xyz[3 * m.tri[t + 1]], *C = &m.xyz[3 * m.tri[t + 2]];
    const float u[3] = {B[0]-A[0], B[1]-A[1], B[2]-A[2]}, w[3] = {C[0]-A[0], C[1]-A[1], C[2]-A[2]};
    const float nrm[3] = {u[1]*w[2]-u[2]*w[1], u[2]*w[0]-u[0]*w[2], u[0]*w[1]-u[1]*w[0]};
    float dot = 0;
    for (int q = 0; q < 3; q++)
      dot += nrm[q] * (m.normal[3*m.tri[t]+q] + m.normal[3*m.tri[t+1]+q] + m.normal[3*m.tri[t+2]+q]);
    if (dot < 0) std::swap(m.tri[t + 1], m.tri[t + 2]);
  }
}

void nearestAtoms(const Grid& g, const vector<double>& c, const vector<double>& rad, Mesh& m)
{
  const int na = (int)rad.size();
  const size_t nv = m.xyz.size() / 3;
  // Nearest atom surface per vertex (colouring), through a coarse cell hash.
  const double cell = 4.0;
  int cn[3];
  for (int k = 0; k < 3; k++) cn[k] = (int)std::ceil((g.hi[k] - g.lo[k]) / cell) + 1;
  vector<vector<int>> cells((size_t)cn[0] * cn[1] * cn[2]);
  auto cellOf = [&](const double *p, int *ci) {
    for (int k = 0; k < 3; k++)
      ci[k] = std::min(std::max((int)std::floor((p[k] - g.lo[k]) / cell), 0), cn[k] - 1);
  };
  for (int a = 0; a < na; a++) {
    int ci[3];
    cellOf(&c[3 * a], ci);
    cells[((size_t)ci[2] * cn[1] + ci[1]) * cn[0] + ci[0]].push_back(a);
  }
  for (size_t p = 0; p < nv; p++) {
    const double q[3] = {m.xyz[3*p], m.xyz[3*p+1], m.xyz[3*p+2]};
    int ci[3];
    cellOf(q, ci);
    double best = 1e30;
    int bi = 0;
    for (int ring = 1; ring <= 3 && best >= 1e30; ring++)
      for (int dz = -ring; dz <= ring; dz++) for (int dy = -ring; dy <= ring; dy++)
        for (int dx = -ring; dx <= ring; dx++) {
          const int x = ci[0] + dx, y = ci[1] + dy, zc = ci[2] + dz;
          if (x < 0 || y < 0 || zc < 0 || x >= cn[0] || y >= cn[1] || zc >= cn[2]) continue;
          for (int a : cells[((size_t)zc * cn[1] + y) * cn[0] + x]) {
            const double ex = q[0]-c[3*a], ey = q[1]-c[3*a+1], ez = q[2]-c[3*a+2];
            const double s = std::sqrt(ex*ex + ey*ey + ez*ez) - rad[a];
            if (s < best) { best = s; bi = a; }
          }
        }
    m.atom[p] = bi;
  }
}

// R + probe - distance, largest over the atoms: exact next to the accessible
// surface, -3h away from it.  A closed void counts as inside.
vector<float> accessibleField(const Grid& g, const vector<unsigned char>& ext,
                              const vector<double>& c, const vector<double>& rad, double probe)
{
  const int n[3] = {g.nx, g.ny, g.nz};
  const float far = (float)(3 * g.h);
  vector<float> F(g.size(), -far);
  for (size_t a = 0; a < rad.size(); a++) {
    const double R = rad[a] + probe, reach = R + far;
    int a0[3], a1[3];
    for (int k = 0; k < 3; k++) {
      a0[k] = std::max(0, (int)std::ceil((c[3 * a + k] - reach - g.o[k]) / g.h));
      a1[k] = std::min(n[k] - 1, (int)std::floor((c[3 * a + k] + reach - g.o[k]) / g.h));
    }
    for (int kz = a0[2]; kz <= a1[2]; kz++)
      for (int ky = a0[1]; ky <= a1[1]; ky++)
        for (int kx = a0[0]; kx <= a1[0]; kx++) {
          const double dx = g.o[0] + kx * g.h - c[3 * a], dy = g.o[1] + ky * g.h - c[3 * a + 1],
                       dz = g.o[2] + kz * g.h - c[3 * a + 2];
          float& f = F[g.idx(kx, ky, kz)];
          f = std::max(f, (float)(R - std::sqrt(dx * dx + dy * dy + dz * dz)));
        }
  }
  for (size_t p = 0; p < F.size(); p++)
    if (!ext[p] && F[p] <= 0) F[p] = (float)g.h;
  return F;
}

// excludedField() measures from grid points, half a cell off.  Next to the
// contour, measure from the accessible surface itself instead.
void sharpen(const Grid& g, const vector<unsigned char>& ext, const vector<float>& A,
             const Mesh& sas, double probe, vector<float>& F)
{
  const double cell = std::max(0.5, 2 * g.h);
  const int n[3] = {(int)(g.nx * g.h / cell) + 1, (int)(g.ny * g.h / cell) + 1,
                    (int)(g.nz * g.h / cell) + 1};
  vector<vector<int>> cells((size_t)n[0] * n[1] * n[2]);
  auto cellOf = [&](double x, int k) {
    return std::min(std::max((int)std::floor((x - g.o[k]) / cell), 0), n[k] - 1);
  };
  for (size_t v = 0; 3 * v < sas.xyz.size(); v++)
    cells[((size_t)cellOf(sas.xyz[3*v+2], 2) * n[1] + cellOf(sas.xyz[3*v+1], 1)) * n[0] +
          cellOf(sas.xyz[3*v], 0)].push_back((int)v);
  const float band = (float)(3 * g.h);
  for (int k = 0; k < g.nz; k++) for (int j = 0; j < g.ny; j++) for (int i = 0; i < g.nx; i++) {
    float& f = F[g.idx(i, j, k)];
    if (ext[g.idx(i, j, k)]) { f = (float)(A[g.idx(i, j, k)] - probe); continue; }
    if (std::fabs(f) > band) continue;
    const double q[3] = {g.o[0] + i * g.h, g.o[1] + j * g.h, g.o[2] + k * g.h};
    const double reach = f + probe + g.h;
    int a0[3], a1[3];
    for (int d = 0; d < 3; d++) { a0[d] = cellOf(q[d] - reach, d); a1[d] = cellOf(q[d] + reach, d); }
    double best = reach * reach;
    for (int z = a0[2]; z <= a1[2]; z++) for (int y = a0[1]; y <= a1[1]; y++)
      for (int x = a0[0]; x <= a1[0]; x++) {
        double gap = 0;                 // to the nearest side of this cell
        const int at[3] = {x, y, z};
        for (int d = 0; d < 3; d++) {
          const double l = g.o[d] + at[d] * cell;
          const double e = std::max(0.0, std::max(l - q[d], q[d] - l - cell));
          gap += e * e;
        }
        if (gap >= best) continue;
        for (int v : cells[((size_t)z * n[1] + y) * n[0] + x]) {
          const double ex = sas.xyz[3*v] - q[0], ey = sas.xyz[3*v+1] - q[1], ez = sas.xyz[3*v+2] - q[2];
          best = std::min(best, ex * ex + ey * ey + ez * ez);
        }
      }
    f = (float)(std::sqrt(best) - probe);
  }
}

}  // namespace

Mesh build(const vector<double>& c, const vector<double>& rad, double probe, double h)
{
  const auto t0 = std::chrono::steady_clock::now();
  Mesh m;
  if (rad.empty() || h < 0.1) return m;
  const Grid g = makeGrid(c, rad, probe, h);
  m.nx = g.nx; m.ny = g.ny; m.nz = g.nz;
  contour(g, excludedField(g, exterior(g, c, rad, probe), probe), m);
  nearestAtoms(g, c, rad, m);
  m.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return m;
}

double fittingSpacing(const vector<double>& c, const vector<double>& rad, double probe)
{
  if (rad.empty()) return 0.2;
  const Grid g = makeGrid(c, rad, probe, 1.0);
  return std::max(0.2, std::cbrt((double)g.size() / 3e6));
}

namespace {

bool inCell(const double f[3])
{
  return f[0] >= 0 && f[0] < 1 && f[1] >= 0 && f[1] < 1 && f[2] >= 0 && f[2] < 1;
}

Mesh measuredIn(const vector<double>& c, const vector<double>& rad, Kind kind, double probe,
                double h, const Cell *cell)
{
  const auto t0 = std::chrono::steady_clock::now();
  Mesh m;
  if (rad.empty() || h < 0.1 || probe < 0) return m;
  const Grid g = makeGrid(c, rad, probe, h);
  const vector<unsigned char> ext = exterior(g, c, rad, probe);
  const vector<float> A = accessibleField(g, ext, c, rad, probe);
  contour(g, A, m);
  vector<float> F;
  if (kind == EXCLUDED) {
    F = excludedField(g, ext, probe);
    sharpen(g, ext, A, m, probe, F);
    m = Mesh();
    contour(g, F, m);
  }
  m.nx = g.nx; m.ny = g.ny; m.nz = g.nz;
  nearestAtoms(g, c, rad, m);
  vector<int> kept;
  for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
    const float *a = &m.xyz[3 * m.tri[t]], *b = &m.xyz[3 * m.tri[t + 1]], *d = &m.xyz[3 * m.tri[t + 2]];
    if (cell) {
      const double mid[3] = {(a[0] + b[0] + d[0]) / 3.0, (a[1] + b[1] + d[1]) / 3.0,
                             (a[2] + b[2] + d[2]) / 3.0};
      double f[3];
      if (!cell->fractional(mid, f) || !inCell(f)) continue;
      kept.insert(kept.end(), &m.tri[t], &m.tri[t] + 3);
    }
    const double u[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]}, w[3] = {d[0]-a[0], d[1]-a[1], d[2]-a[2]};
    const double x[3] = {u[1]*w[2]-u[2]*w[1], u[2]*w[0]-u[0]*w[2], u[0]*w[1]-u[1]*w[0]};
    m.area += 0.5 * std::sqrt(x[0]*x[0] + x[1]*x[1] + x[2]*x[2]);
    m.volume += ((a[0]-g.lo[0])*x[0] + (a[1]-g.lo[1])*x[1] + (a[2]-g.lo[2])*x[2]) / 6;
  }
  if (cell) {
    // The clipped mesh is open, so the volume is a midpoint sum over the
    // cell, the field read between grid points as the contour reads it.
    m.tri.swap(kept);
    const vector<float>& F2 = kind == EXCLUDED ? F : A;
    const double *ax = cell->axes;
    const double vol = std::fabs(
        ax[0] * (ax[4] * ax[8] - ax[5] * ax[7]) - ax[1] * (ax[3] * ax[8] - ax[5] * ax[6]) +
        ax[2] * (ax[3] * ax[7] - ax[4] * ax[6]));
    const double step = std::max(h / 2, std::cbrt(vol / 8e6));
    int n[3];
    for (int k = 0; k < 3; k++) {
      const double len = std::sqrt(ax[3*k] * ax[3*k] + ax[3*k+1] * ax[3*k+1] + ax[3*k+2] * ax[3*k+2]);
      n[k] = std::max(1, (int)std::ceil(len / step));
    }
    const auto field = [&](const double q[3]) {
      double t[3];
      int i0[3];
      const int lim[3] = {g.nx, g.ny, g.nz};
      for (int k = 0; k < 3; k++) {
        const double u = (q[k] - g.o[k]) / h;
        i0[k] = std::min(std::max((int)std::floor(u), 0), lim[k] - 2);
        t[k] = u - i0[k];
      }
      double v = 0;
      for (int c8 = 0; c8 < 8; c8++) {
        const int di = c8 & 1, dj = (c8 >> 1) & 1, dk = (c8 >> 2) & 1;
        v += (di ? t[0] : 1 - t[0]) * (dj ? t[1] : 1 - t[1]) * (dk ? t[2] : 1 - t[2]) *
             F2[g.idx(i0[0] + di, i0[1] + dj, i0[2] + dk)];
      }
      return v;
    };
    size_t inside = 0;
    for (int k = 0; k < n[2]; k++) for (int j = 0; j < n[1]; j++) for (int i = 0; i < n[0]; i++) {
      const double f[3] = {(i + 0.5) / n[0], (j + 0.5) / n[1], (k + 0.5) / n[2]};
      double q[3];
      for (int d = 0; d < 3; d++)
        q[d] = cell->origin[d] + f[0] * ax[d] + f[1] * ax[3 + d] + f[2] * ax[6 + d];
      if (field(q) > 0) inside++;
    }
    m.volume = vol * inside / ((double)n[0] * n[1] * n[2]);
  }
  m.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return m;
}

}  // namespace

Mesh measured(const vector<double>& c, const vector<double>& rad, Kind kind, double probe, double h)
{
  return measuredIn(c, rad, kind, probe, h, nullptr);
}

bool Cell::fractional(const double x[3], double f[3]) const
{
  const double *a = axes, *b = axes + 3, *c = axes + 6;
  const double bc[3] = {b[1]*c[2]-b[2]*c[1], b[2]*c[0]-b[0]*c[2], b[0]*c[1]-b[1]*c[0]};
  const double ca[3] = {c[1]*a[2]-c[2]*a[1], c[2]*a[0]-c[0]*a[2], c[0]*a[1]-c[1]*a[0]};
  const double ab[3] = {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
  const double vol = a[0]*bc[0] + a[1]*bc[1] + a[2]*bc[2];
  if (std::fabs(vol) < 1e-6) return false;
  const double d[3] = {x[0] - origin[0], x[1] - origin[1], x[2] - origin[2]};
  f[0] = (d[0]*bc[0] + d[1]*bc[1] + d[2]*bc[2]) / vol;
  f[1] = (d[0]*ca[0] + d[1]*ca[1] + d[2]*ca[2]) / vol;
  f[2] = (d[0]*ab[0] + d[1]*ab[1] + d[2]*ab[2]) / vol;
  return true;
}

void cellImages(const vector<double>& c, const vector<double>& rad, const Cell& cell,
                double probe, double h, vector<double>& outC, vector<double>& outR,
                vector<int>& image)
{
  outC.clear(); outR.clear(); image.clear();
  double rmax = 0;
  for (double r : rad) rmax = std::max(rmax, r);
  //  A probe centre that touches a point of the cell feels atoms out to its
  //  own radius plus theirs; the grid adds a few points of slack.
  const double reach = rmax + 2 * probe + 4 * h;
  const double *ax = cell.axes;
  double margin[3];
  int span[3];
  for (int k = 0; k < 3; k++) {
    const double *u = ax + 3 * ((k + 1) % 3), *w = ax + 3 * ((k + 2) % 3), *v = ax + 3 * k;
    const double n[3] = {u[1]*w[2]-u[2]*w[1], u[2]*w[0]-u[0]*w[2], u[0]*w[1]-u[1]*w[0]};
    const double nn = std::sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
    const double width = nn > 0 ? std::fabs(v[0]*n[0] + v[1]*n[1] + v[2]*n[2]) / nn : 0;
    if (width < 1e-3) { outC = c; outR = rad; for (size_t a = 0; a < rad.size(); a++) image.push_back((int)a); return; }
    margin[k] = reach / width;
    span[k] = (int)std::ceil(margin[k]) + 1;
  }
  for (size_t a = 0; a < rad.size(); a++) {
    double f[3];
    cell.fractional(&c[3 * a], f);
    for (int k = 0; k < 3; k++) f[k] -= std::floor(f[k]);     // into the cell first
    for (int i = -span[0]; i <= span[0]; i++)
      for (int j = -span[1]; j <= span[1]; j++)
        for (int l = -span[2]; l <= span[2]; l++) {
          const double g[3] = {f[0] + i, f[1] + j, f[2] + l};
          bool near = true;
          for (int k = 0; k < 3; k++) near = near && g[k] >= -margin[k] && g[k] <= 1 + margin[k];
          if (!near) continue;
          for (int k = 0; k < 3; k++)
            outC.push_back(cell.origin[k] + g[0] * ax[k] + g[1] * ax[3 + k] + g[2] * ax[6 + k]);
          outR.push_back(rad[a]);
          image.push_back((int)a);
        }
  }
}

Mesh measuredInCell(const vector<double>& c, const vector<double>& rad, const Cell& cell,
                    Kind kind, double probe, double h)
{
  return measuredIn(c, rad, kind, probe, h, &cell);
}

}  // namespace MolSurface
