#include "tdat/DotCloud.H"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace {

//  std::uniform_real_distribution may differ between standard libraries.
double uniform(std::mt19937_64& gen)
{
  return (gen() >> 11) * (1.0 / 9007199254740992.0);
}

}

DotCloud::Cloud DotCloud::sample(const float *field, const int dims[3],
                                 const double origin[3], const double corner[3],
                                 bool squared, int count, unsigned int seed)
{
  Cloud cloud;
  if (field == 0 || count <= 0) return cloud;
  double step[3];
  for (int k = 0; k < 3; k++) {
    if (dims[k] < 2) return cloud;
    step[k] = (corner[k] - origin[k]) / (dims[k] - 1);
  }
  const std::size_t nx = dims[0], ny = dims[1], nz = dims[2];
  const std::size_t cx = nx - 1, cy = ny - 1, cz = nz - 1;

  //  Offsets of a cell's corners; bit 0 is x, bit 1 y, bit 2 z.
  std::size_t at[8];
  for (int c = 0; c < 8; c++)
    at[c] = (c & 1) + nx * (((c >> 1) & 1) + ny * ((c >> 2) & 1));

  //  A trilinear field is nowhere larger in a cell than at its corners, so
  //  the largest corner bounds the probability there.  Cells are picked by
  //  that bound and points kept by the ratio to it, which makes the points
  //  follow the interpolated field itself, down to a nodal plane.
  std::vector<double> bound(cx * cy * cz), sum(cx * cy * cz);
  double total = 0.0;
  std::size_t cell = 0;
  for (std::size_t z = 0; z < cz; z++)
    for (std::size_t y = 0; y < cy; y++)
      for (std::size_t x = 0; x < cx; x++, cell++) {
        const float *f = field + x + nx * (y + ny * z);
        double most = 0.0;
        for (int c = 0; c < 8; c++) {
          const double v = std::fabs(f[at[c]]);
          if (!std::isfinite(v)) { most = 0.0; break; }
          if (v > most) most = v;
        }
        bound[cell] = squared ? most * most : most;
        total += bound[cell];
        sum[cell] = total;
      }
  if (!(total > 0.0) || !std::isfinite(total)) return cloud;

  std::mt19937_64 gen(seed);
  //  A field that alternates in sign from point to point rejects nearly
  //  everything; the limit keeps such a one from holding the program.
  const std::int64_t tries = std::int64_t(count) * 200;
  int kept = 0;
  for (std::int64_t t = 0; t < tries && kept < count; t++) {
    const std::size_t i = std::upper_bound(sum.begin(), sum.end(),
                                           uniform(gen) * total) - sum.begin();
    const double u = uniform(gen), v = uniform(gen), w = uniform(gen);
    const double keep = uniform(gen);
    if (i >= sum.size()) continue;
    const std::size_t x = i % cx, y = (i / cx) % cy, z = i / (cx * cy);
    const float *f = field + x + nx * (y + ny * z);
    double value = 0.0;
    for (int c = 0; c < 8; c++)
      value += f[at[c]] * (c & 1 ? u : 1 - u) * (c & 2 ? v : 1 - v) *
               (c & 4 ? w : 1 - w);
    const double p = squared ? value * value : std::fabs(value);
    if (p <= keep * bound[i]) continue;
    std::vector<float>& out = value > 0.0 ? cloud.positive : cloud.negative;
    out.push_back(float(origin[0] + (x + u) * step[0]));
    out.push_back(float(origin[1] + (y + v) * step[1]));
    out.push_back(float(origin[2] + (z + w) * step[2]));
    kept++;
  }
  return cloud;
}
