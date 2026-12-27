#include "dock/PocketFinder.H"

#include "tdat/Fragment.H"
#include "tdat/LigandSelect.H"
#include "dock/ResidueContacts.H"
#include "tdat/LinkCellList.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <thread>
#include <utility>

using std::vector;

namespace PocketFinder {

namespace {

struct Grid {
  int nx, ny, nz;
  double ox, oy, oz, h;
  size_t size() const { return (size_t)nx * ny * nz; }
  size_t idx(int x, int y, int z) const { return ((size_t)z * ny + y) * nx + x; }
  double X(int i) const { return ox + i * h; }
  double Y(int i) const { return oy + i * h; }
  double Z(int i) const { return oz + i * h; }
};

template <class F>
void parallelSlabs(int n, int threads, F f)
{
  threads = std::max(1, std::min(threads, n));
  vector<std::thread> pool;
  for (int t = 0; t < threads; t++)
    pool.emplace_back([=] { for (int k = t; k < n; k += threads) f(k); });
  for (auto& th : pool) th.join();
}

// Spatial lookup over a fixed atom set.  LinkCellList does no clamping, so
// query points are clamped into the atom bounding box first; the exact
// distance test is done on the true point.
struct Lookup {
  vector<TAtm*> atoms;
  vector<double> radius;
  double lo[3], hi[3];
  LinkCellList *cells;

  Lookup(const vector<TAtm*>& a, const vector<double>& r, double cutoff)
    : atoms(a), radius(r), cells(nullptr)
  {
    for (int k = 0; k < 3; k++) { lo[k] = 1e300; hi[k] = -1e300; }
    for (TAtm *t : atoms) {
      const double *c = t->coordinates();
      for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], c[k]); hi[k] = std::max(hi[k], c[k]); }
    }
    cells = new LinkCellList(&atoms, cutoff);
  }
  ~Lookup() { delete cells; }

  // Calls f(atomIndex) for every atom in the cells around p.
  template <class F> void near(const double p[3], F f) const
  {
    double q[3];
    for (int k = 0; k < 3; k++) q[k] = std::min(std::max(p[k], lo[k]), hi[k]);
    int ix = cells->xIndex(q[0]), iy = cells->yIndex(q[1]), iz = cells->zIndex(q[2]);
    const int *head = cells->getHeader(), *link = cells->getLinkCellList();
    for (int kx = cells->ixMin(ix); kx <= cells->ixMax(ix); kx++)
      for (int ky = cells->iyMin(iy); ky <= cells->iyMax(iy); ky++)
        for (int kz = cells->izMin(iz); kz <= cells->izMax(iz); kz++)
          for (int a = head[cells->getCellIndex(kx, ky, kz)]; a >= 0; a = link[a]) f(a);
  }
};

}  // namespace

Result findPockets(const Fragment& frag, const Options& opt)
{
  Result res;
  const double h = opt.spacing > 0.05 ? opt.spacing : 1.0;

  vector<TAtm*> *all = frag.atoms();
  vector<bool> skip(all->size(), false);
  vector<bool> isWater(all->size(), false);
  vector<bool> isLigand(all->size(), false);
  {
    for (size_t i = 0; i < all->size(); i++) {
      Residue *r = (*all)[i]->getResidue();
      if (r && LigandSelect::residueClass(r->name()) == LigandSelect::RES_WATER)
        isWater[i] = true;
    }
    for (const LigandSelect::Candidate& c : LigandSelect::ligandCandidates(frag))
      if (c.cls == LigandSelect::RES_OTHER || c.cls == LigandSelect::RES_ADDITIVE)
        for (int a : c.atomIndices) {
          if (a < 0 || a >= (int)skip.size()) continue;
          isLigand[a] = true;
          if (opt.ignoreLigands) skip[a] = true;
        }
  }

  // Polar heavy atoms, for the facing keep-rule (kFacingPolar).  The coordinates
  // belong to the Fragment's atoms, which outlive this call.
  vector<const double*> ligandPolar;
  std::map<const Residue*, vector<const double*>> residuePolar;
  for (size_t i = 0; i < all->size(); i++) {
    int z = (*all)[i]->atomicNumber();
    if (z != 7 && z != 8) continue;
    if (isWater[i]) continue;
    if (isLigand[i]) ligandPolar.push_back((*all)[i]->coordinates());
    else if (Residue *r = (*all)[i]->getResidue()) residuePolar[r].push_back((*all)[i]->coordinates());
  }

  TPerTab tpt;
  vector<TAtm*> atoms;
  vector<double> radius;
  std::set<int> fallbackZ;
  for (size_t i = 0; i < all->size(); i++) {
    if (opt.ignoreWater && isWater[i]) { res.atomsIgnoredWater++; continue; }
    if (skip[i] && !isWater[i]) { res.atomsIgnoredLigand++; continue; }
    TAtm *t = (*all)[i];
    int z = t->atomicNumber();
    double r = z > 0 ? tpt.vwr(z) : 0.0;
    if (!(r > 0.0)) {
      double c = z > 0 ? tpt.covalentRadius(z) : 0.0;
      if (c > 0.0) { r = c + 0.8; res.radiusFromCovalent++; }
      else { r = 1.8; res.radiusFromDefault++; }
      fallbackZ.insert(z);
    }
    atoms.push_back(t);
    radius.push_back(r);
  }
  delete all;
  res.fallbackElements.assign(fallbackZ.begin(), fallbackZ.end());
  res.atomsUsed = (int)atoms.size();
  if (atoms.empty()) return res;

  int threads = opt.threads > 0 ? opt.threads : (int)std::thread::hardware_concurrency();
  if (threads < 1) threads = 1;

  double rmax = *std::max_element(radius.begin(), radius.end());
  Lookup atomLookup(atoms, radius, rmax + opt.probe);

  Grid g;
  g.h = h;
  g.ox = atomLookup.lo[0] - opt.margin;
  g.oy = atomLookup.lo[1] - opt.margin;
  g.oz = atomLookup.lo[2] - opt.margin;
  g.nx = (int)std::ceil((atomLookup.hi[0] - atomLookup.lo[0] + 2 * opt.margin) / h) + 1;
  g.ny = (int)std::ceil((atomLookup.hi[1] - atomLookup.lo[1] + 2 * opt.margin) / h) + 1;
  g.nz = (int)std::ceil((atomLookup.hi[2] - atomLookup.lo[2] + 2 * opt.margin) / h) + 1;

  // 1. protein mask: 1 inside an atom, 2 closer to an atom than a probe fits.
  // Without the probe test, the voids between atoms percolate into one
  // protein-sized "pocket" on a 1 A grid.
  vector<char> prot(g.size(), 0);
  parallelSlabs(g.nz, threads, [&](int iz) {
    for (int iy = 0; iy < g.ny; iy++)
      for (int ix = 0; ix < g.nx; ix++) {
        double p[3] = { g.X(ix), g.Y(iy), g.Z(iz) };
        char m = 0;
        atomLookup.near(p, [&](int a) {
          if (m == 1) return;
          const double *c = atomLookup.atoms[a]->coordinates();
          double dx = p[0]-c[0], dy = p[1]-c[1], dz = p[2]-c[2];
          double d2 = dx*dx + dy*dy + dz*dz, r = atomLookup.radius[a], rp = r + opt.probe;
          if (d2 < r*r) m = 1;
          else if (d2 < rp*rp) m = 2;
        });
        prot[g.idx(ix, iy, iz)] = m;
      }
  });

  // 2. enclosure: directions closed by protein on both sides
  static const int D[7][3] = { {1,0,0},{0,1,0},{0,0,1},{1,1,1},{1,1,-1},{1,-1,1},{-1,1,1} };
  vector<unsigned char> score(g.size(), 0);
  parallelSlabs(g.nz, threads, [&](int iz) {
    for (int iy = 0; iy < g.ny; iy++)
      for (int ix = 0; ix < g.nx; ix++) {
        if (prot[g.idx(ix, iy, iz)] == 1) continue;
        int s = 0;
        for (const auto& d : D) {
          double len = std::sqrt((double)(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]));
          int steps = (int)(opt.maxRay / (h * len));
          bool closed[2] = { false, false };
          for (int side = 0; side < 2; side++) {
            int sg = side ? -1 : 1;
            for (int k = 1; k <= steps; k++) {
              int x = ix + sg*k*d[0], y = iy + sg*k*d[1], z = iz + sg*k*d[2];
              if (x < 0 || y < 0 || z < 0 || x >= g.nx || y >= g.ny || z >= g.nz) break;
              if (prot[g.idx(x, y, z)] == 1) { closed[side] = true; break; }
            }
          }
          if (closed[0] && closed[1]) s++;
        }
        score[g.idx(ix, iy, iz)] = (unsigned char)s;
      }
  });

  // 3. clusters of enclosed free points (26-connected)
  vector<char> seen(g.size(), 0);
  vector<Pocket> found;
  vector<vector<size_t>> members;
  for (int iz = 0; iz < g.nz; iz++)
    for (int iy = 0; iy < g.ny; iy++)
      for (int ix = 0; ix < g.nx; ix++) {
        size_t i0 = g.idx(ix, iy, iz);
        if (seen[i0] || prot[i0] || score[i0] < opt.minScore) continue;
        vector<size_t> stack(1, i0), pts;
        seen[i0] = 1;
        while (!stack.empty()) {
          size_t i = stack.back(); stack.pop_back();
          pts.push_back(i);
          int x = (int)(i % g.nx), y = (int)((i / g.nx) % g.ny), z = (int)(i / ((size_t)g.nx * g.ny));
          for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            int a = x+dx, b = y+dy, c = z+dz;
            if (a < 0 || b < 0 || c < 0 || a >= g.nx || b >= g.ny || c >= g.nz) continue;
            size_t j = g.idx(a, b, c);
            if (seen[j] || prot[j] || score[j] < opt.minScore) continue;
            seen[j] = 1;
            stack.push_back(j);
          }
        }
        double vol = pts.size() * h * h * h;
        if (vol < opt.minVolume) continue;
        Pocket p;
        p.points = (int)pts.size();
        p.volume = vol;
        double sum = 0, esum = 0;
        for (int k = 0; k < 3; k++) { p.lo[k] = 1e300; p.hi[k] = -1e300; }
        for (size_t i : pts) {
          int x = (int)(i % g.nx), y = (int)((i / g.nx) % g.ny), z = (int)(i / ((size_t)g.nx * g.ny));
          std::array<double,3> c = { g.X(x), g.Y(y), g.Z(z) };
          p.pointCoords.push_back(c);
          for (int k = 0; k < 3; k++) {
            p.centre[k] += c[k];
            p.lo[k] = std::min(p.lo[k], c[k]);
            p.hi[k] = std::max(p.hi[k], c[k]);
          }
          sum += score[i];
        }
        esum = sum;
        for (int k = 0; k < 3; k++) p.centre[k] /= pts.size();
        p.meanEnclosure = esum / pts.size();
        p.score = sum * h * h * h / 7.0;
        // Mouth: points with a face neighbour that is open space and outside the
        // pocket; a deep cleft has few, a surface groove many.
        int mouth = 0;
        for (size_t i : pts) {
          int x = (int)(i % g.nx), y = (int)((i / g.nx) % g.ny), z = (int)(i / ((size_t)g.nx * g.ny));
          static const int F[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
          for (const auto& f : F) {
            int a = x+f[0], b = y+f[1], c = z+f[2];
            if (a < 0 || b < 0 || c < 0 || a >= g.nx || b >= g.ny || c >= g.nz) continue;
            size_t j = g.idx(a, b, c);
            if (prot[j] == 0 && score[j] < opt.minScore) { mouth++; break; }
          }
        }
        p.mouthFraction = (double)mouth / pts.size();
        // Spread stands in for fpocket's alpha-sphere density: how far the
        // pocket's points lie from its centre.
        double sum2 = 0;
        for (const auto& c : p.pointCoords) {
          double d = 0;
          for (int k = 0; k < 3; k++) d += (c[k]-p.centre[k])*(c[k]-p.centre[k]);
          sum2 += d;
        }
        p.spread = p.pointCoords.empty() ? 0.0 : std::sqrt(sum2 / p.pointCoords.size());
        double best = 1e300;
        for (const auto& c : p.pointCoords) {
          double d = 0;
          for (int k = 0; k < 3; k++) d += (c[k]-p.centre[k])*(c[k]-p.centre[k]);
          if (d < best) { best = d; p.anchor = c; }
        }
        found.push_back(std::move(p));
      }
  for (Pocket& p : found) p.rankScore = p.score;
  std::sort(found.begin(), found.end(),
            [](const Pocket& a, const Pocket& b) { return a.score > b.score; });

  // 4. lining residues: atoms within liningDistance of any pocket point
  if (!found.empty()) {
    Lookup lin(atoms, radius, std::max(opt.liningDistance, 1.0));
    double d2 = opt.liningDistance * opt.liningDistance;
    for (Pocket& p : found) {
      std::set<const Residue*> seenRes;
      std::set<int> seenAtom;
      int apolar = 0;
      vector<const Residue*> order;
      std::map<const Residue*, int> contacts;  // pocket points within reach of the residue
      for (const auto& c : p.pointCoords) {
        std::set<const Residue*> here;
        lin.near(c.data(), [&](int a) {
          const double *q = lin.atoms[a]->coordinates();
          double dx = c[0]-q[0], dy = c[1]-q[1], dz = c[2]-q[2];
          if (dx*dx + dy*dy + dz*dz > d2) return;
          if (seenAtom.insert(a).second) {
            int z = lin.atoms[a]->atomicNumber();
            if (z == 6 || z == 16) apolar++;
          }
          const Residue *r = lin.atoms[a]->getResidue();
          if (!r) return;
          if (seenRes.insert(r).second) order.push_back(r);
          if (here.insert(r).second) contacts[r]++;
        });
        }
      for (const Residue *r : order) {
        LiningResidue l;
        l.name = r->name();
        while (!l.name.empty() && l.name.back() == ' ') l.name.pop_back();  // the reader pads to 4
        l.number = r->number(); l.chain = r->chain();
        l.contacts = contacts[r];
        p.lining.push_back(l);
      }
      // Every residue within liningDistance of any point is lining (58 on 1IEP), but the
      // wall behind the cavity touches only a few points; the residues touching most of
      // them are the ones that face it.
      {
        vector<int> counts;
        for (const LiningResidue& l : p.lining) counts.push_back(l.contacts);
        for (size_t i : ResidueContacts::topByCount(counts, kFacingMax)) p.lining[i].facing = true;
      // Kept on top of the cap: a lining residue in polar heavy-atom contact with the
      // ligand faces the cavity however little of it it touches (see kFacingPolar).
      // With no ligand there is nothing to be polar to and the cap alone applies.
      if (!ligandPolar.empty()) {
        const double pd2 = kFacingPolar * kFacingPolar;
        for (size_t i = 0; i < order.size() && i < p.lining.size(); i++) {
          if (p.lining[i].facing) continue;
          auto it = residuePolar.find(order[i]);
          if (it == residuePolar.end()) continue;
          for (const double *a : it->second) {
            bool done = false;
            for (const double *b : ligandPolar) {
              double dx = a[0]-b[0], dy = a[1]-b[1], dz = a[2]-b[2];
              if (dx*dx + dy*dy + dz*dz <= pd2) { p.lining[i].facing = true; done = true; break; }
            }
            if (done) break;
          }
        }
      }
      }
      p.apolarFraction = seenAtom.empty() ? 0.0 : (double)apolar / seenAtom.size();
      std::sort(p.lining.begin(), p.lining.end(),
                [](const LiningResidue& a, const LiningResidue& b) {
                  return a.chain != b.chain ? a.chain < b.chain : a.number < b.number; });
    }
  }
  if (opt.ranking == Ranking::ByLinear && !found.empty()) {
    // Each descriptor is min-max normalised over the pockets of THIS structure,
    // then combined linearly: fpocket's shape, not a product of powers.
    auto norm = [&](std::vector<double>& v) {
      double lo = *std::min_element(v.begin(), v.end());
      double hi = *std::max_element(v.begin(), v.end());
      double d = hi - lo;
      for (double& x : v) x = (d > 1e-12) ? (x - lo) / d : 0.5;
    };
    std::vector<double> sz, sp, vo, op;
    for (const Pocket& p : found) {
      sz.push_back(p.points);
      sp.push_back(p.spread);
      vo.push_back(p.volume);
      // The open surface is an amount, not a proportion: a big shallow pocket
      // is penalised more than a small one with the same open fraction.
      op.push_back(p.mouthFraction * p.points);
    }
    norm(sz); norm(sp); norm(vo); norm(op);
    for (size_t i = 0; i < found.size(); i++)
      found[i].rankScore = opt.wSize * sz[i] + opt.wSpread * sp[i]
                         + opt.wVolume * vo[i] + opt.wOpen * op[i];
    std::stable_sort(found.begin(), found.end(),
                     [](const Pocket& a, const Pocket& b) { return a.rankScore > b.rankScore; });
  }
  if (opt.ranking == Ranking::ByDescriptors) {
    for (Pocket& p : found)
      p.rankScore = p.score * std::pow(std::max(p.apolarFraction, 1e-3), opt.wApolar)
                  * std::pow(std::max(p.meanEnclosure / 7.0, 1e-3), opt.wEnclosure)
                  * std::pow(std::max(1.0 - p.mouthFraction, 1e-3), opt.wMouth);
    std::stable_sort(found.begin(), found.end(),
                     [](const Pocket& a, const Pocket& b) { return a.rankScore > b.rankScore; });
  }
  //  A SITE record is the depositor's own answer, and more reliable than any
  //  ranking of ours (this detector puts the real site first only about 40% of
  //  the time).  A pocket that covers one is named by it and goes first; the
  //  rest keep the order the ranking gave them (#1320).
  if (opt.useSites && !frag.sites().empty()) {
    for (Pocket& p : found) {
      std::set<std::pair<char,int>> lining;
      for (const LiningResidue& l : p.lining) lining.insert({l.chain, l.number});
      for (const Fragment::Site& st : frag.sites()) {
        if (st.residues.empty()) continue;
        int hit = 0;
        for (const Fragment::SiteResidue& r : st.residues)
          if (lining.count({r.chain, r.number})) hit++;
        const double f = (double)hit / st.residues.size();
        if (hit >= opt.siteResidues && f >= opt.siteOverlap && f > p.siteFraction) {
          p.site = st.name;
          p.siteFraction = f;
        }
      }
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Pocket& a, const Pocket& b) {
                       if (a.site.empty() != b.site.empty()) return !a.site.empty();
                       if (!a.site.empty() && a.siteFraction != b.siteFraction)
                         return a.siteFraction > b.siteFraction;
                       return false;
                     });
  }
  res.pockets = std::move(found);
  return res;
}

}  // namespace PocketFinder
