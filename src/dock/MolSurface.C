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
  size_t idx(int i, int j, int k) const { return ((size_t)k * ny + j) * nx + i; }
};

}  // namespace

Mesh build(const vector<double>& c, const vector<double>& rad, double probe, double h)
{
  const auto t0 = std::chrono::steady_clock::now();
  Mesh m;
  const int na = (int)rad.size();
  if (na == 0 || h < 0.1) return m;
  double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
  double rmax = 0;
  for (int a = 0; a < na; a++) {
    rmax = std::max(rmax, rad[a]);
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], c[3 * a + k]);
      hi[k] = std::max(hi[k], c[3 * a + k]);
    }
  }
  const double pad = rmax + 2 * probe + 2 * h;
  Grid g;
  double o[3];
  int n[3];
  for (int k = 0; k < 3; k++) {
    o[k] = lo[k] - pad;
    n[k] = (int)std::ceil((hi[k] - lo[k] + 2 * pad) / h) + 1;
  }
  g.nx = n[0]; g.ny = n[1]; g.nz = n[2];
  m.nx = g.nx; m.ny = g.ny; m.nz = g.nz;
  const size_t N = (size_t)g.nx * g.ny * g.nz;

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
  forb.clear();
  forb.shrink_to_fit();

  // Squared distance (voxels) to the nearest reachable probe centre.
  vector<float> D(N), tmp(N);
  for (size_t p = 0; p < N; p++) D[p] = ext[p] ? 0.0f : INF;
  ext.clear();
  ext.shrink_to_fit();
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
  vector<float>& F = D;
  for (size_t p = 0; p < N; p++)
    F[p] = (tmp[p] >= INF ? 1e3f : (float)(std::sqrt((double)tmp[p]) * h)) - (float)probe;
  tmp.clear();
  tmp.shrink_to_fit();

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

  // Nearest atom surface per vertex (colouring), through a coarse cell hash.
  const double cell = 4.0;
  int cn[3];
  for (int k = 0; k < 3; k++) cn[k] = (int)std::ceil((hi[k] - lo[k]) / cell) + 1;
  vector<vector<int>> cells((size_t)cn[0] * cn[1] * cn[2]);
  auto cellOf = [&](const double *p, int *ci) {
    for (int k = 0; k < 3; k++)
      ci[k] = std::min(std::max((int)std::floor((p[k] - lo[k]) / cell), 0), cn[k] - 1);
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
  m.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return m;
}

}  // namespace MolSurface
