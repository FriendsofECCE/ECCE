#include "neighbor.hpp"

#include <algorithm>

namespace md {

size_t NeighborList::pairs() const {
  size_t n = 0;
  for (auto& l : list_) n += l.size();
  return n;
}

bool NeighborList::update(System& s) {
  const long n = static_cast<long>(s.size());
  bool stale = builds_ == 0 || x0_.size() != s.size() ||
               s.box.x != box0_.x || s.box.y != box0_.y || s.box.z != box0_.z;
  if (!stale && rc_ > 0) {
    const double lim = 0.25 * skin_ * skin_;
    int moved = 0;
#pragma omp parallel for schedule(static) reduction(| : moved)
    for (long i = 0; i < n; ++i) {
      const Vec3 d = s.x[i] - x0_[i];
      if (!(dot(d, d) <= lim)) moved |= 1;   // also true for NaN
    }
    stale = moved != 0;
  }
  if (stale) build(s);
  return stale;
}

void NeighborList::build(System& s) {
  const long n = static_cast<long>(s.size());
  for (long i = 0; i < n; ++i)
    for (int k = 0; k < 3; ++k)
      if (!(std::fabs(s.x[i][k]) < 1e6))
        throw Error("atom " + std::to_string(i + 1) + " has left for infinity: the time step is too long, "
                    "or atoms overlap at the start (minimise first)");
  s.wrap();
  x0_ = s.x;
  box0_ = s.box;
  ++builds_;
  list_.resize(n);
  const MinimumImage mi(s);
  const double rl = rc_ + skin_, rl2 = rl * rl;
  // Each pair goes to i or j by parity, so that all lists are equally long
  // and equal shares of the atoms are equal shares of the work.
  auto mine = [](long i, long j) { return ((i + j) & 1) ? j > i : j < i; };

  // Excluded pairs are taken out of the finished list: few atoms have any
  // partner there, and the search stays as it is.
  std::vector<int> mol(s.molecular() ? n : 0);
  for (size_t m = 0; m < s.molecules.size() && !mol.empty(); ++m)
    for (int i = 0; i < s.molecules[m].count; ++i) mol[s.molecules[m].first + i] = static_cast<int>(m);
  auto exclude = [&](long i, std::vector<int>& l) {
    if (mol.empty()) return;
    const Molecule& m = s.molecules[mol[i]];
    if (m.kind < 0) return;
    const std::vector<int>& e = s.kinds[m.kind].excluded[i - m.first];
    l.erase(std::remove_if(l.begin(), l.end(), [&](int j) {
              return j >= m.first && j < m.first + m.count && std::find(e.begin(), e.end(), j - m.first) != e.end();
            }), l.end());
  };

  Vec3 lo, len = s.box;
  int nc[3] = {1, 1, 1};
  bool cells = rc_ > 0;
  if (cells) {
    if (!s.periodic && n > 0) {
      Vec3 hi = lo = s.x[0];
      for (auto& r : s.x)
        for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], r[k]); hi[k] = std::max(hi[k], r[k]); }
      len = hi - lo;
    }
    // More cells than about one per atom only cost memory.
    const int most = 2 + static_cast<int>(2 * std::cbrt(static_cast<double>(n)));
    for (int k = 0; k < 3; ++k)
      nc[k] = static_cast<int>(std::max(1.0, std::min<double>(most, std::floor(len[k] / rl))));
    // Under three periodic cells the 27 neighbours would repeat.
    if (s.periodic) cells = nc[0] >= 3 && nc[1] >= 3 && nc[2] >= 3;
    else cells = nc[0] * nc[1] * nc[2] > 1;
  }

  if (!cells) {
#pragma omp parallel for schedule(static)
    for (long i = 0; i < n; ++i) {
      auto& l = list_[i];
      l.clear();
      for (long j = 0; j < n; ++j) {
        if (i == j || !mine(i, j)) continue;
        if (rc_ > 0) {
          const Vec3 d = mi(s.x[i], s.x[j]);
          if (dot(d, d) >= rl2) continue;
        }
        l.push_back(static_cast<int>(j));
      }
      exclude(i, l);
    }
    return;
  }

  auto coord = [&](double r, int k) {
    const int c = static_cast<int>((r - lo[k]) / len[k] * nc[k]);
    return std::min(std::max(c, 0), nc[k] - 1);
  };
  std::vector<int> cell(n), start(static_cast<size_t>(nc[0]) * nc[1] * nc[2] + 1, 0), order(n);
  for (long i = 0; i < n; ++i) {
    int c[3];
    for (int k = 0; k < 3; ++k) c[k] = nc[k] > 1 ? coord(s.x[i][k], k) : 0;
    cell[i] = (c[0] * nc[1] + c[1]) * nc[2] + c[2];
    ++start[cell[i] + 1];
  }
  for (size_t c = 1; c < start.size(); ++c) start[c] += start[c - 1];
  std::vector<int> fill(start.begin(), start.end() - 1);
  for (long i = 0; i < n; ++i) order[fill[cell[i]]++] = static_cast<int>(i);

#pragma omp parallel for schedule(static)
  for (long i = 0; i < n; ++i) {
    auto& l = list_[i];
    l.clear();
    const int cz = cell[i] % nc[2], cy = cell[i] / nc[2] % nc[1], cx = cell[i] / nc[2] / nc[1];
    for (int ax = cx - 1; ax <= cx + 1; ++ax)
      for (int ay = cy - 1; ay <= cy + 1; ++ay)
        for (int az = cz - 1; az <= cz + 1; ++az) {
          int b[3] = {ax, ay, az};
          bool out = false;
          for (int k = 0; k < 3; ++k) {
            if (b[k] >= 0 && b[k] < nc[k]) continue;
            if (s.periodic) b[k] += b[k] < 0 ? nc[k] : -nc[k];
            else out = true;
          }
          if (out) continue;
          const int c = (b[0] * nc[1] + b[1]) * nc[2] + b[2];
          for (int p = start[c]; p < start[c + 1]; ++p) {
            const int j = order[p];
            if (j == i || !mine(i, j)) continue;
            const Vec3 d = mi(s.x[i], s.x[j]);
            if (dot(d, d) < rl2) l.push_back(j);
          }
        }
    exclude(i, l);
  }
}

}  // namespace md
