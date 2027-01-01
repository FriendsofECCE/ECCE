#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "util/MdAnalysis.H"
#include "util/MdHbond.H"
#include "util/MdTrajectory.H"

namespace {

const double DEG = 180 / M_PI;

//  Finds the bonds of one frame.  Hydrogens are numbered over all donors, so
//  a range of them can be searched alone.
class Finder
{
   public:
      Finder(const HbondSites& sites, const HbondOptions& opt)
        : p_sites(sites), p_opt(opt), p_next(sites.acceptors.size())
      {
        for (const HbondDonor& d : sites.donors) {
          p_first.push_back(p_nh);
          p_nh += (int)d.hydrogens.size();
        }
      }

      int hydrogens() const { return p_nh; }

      /** Sorts the acceptors of the frame into cells at least as wide as the
          distance; false if the box is too small for the nearest image. */
      bool set(const MdFrame& f, std::string& error)
      {
        p_f = &f;
        p_periodic = p_opt.periodic;
        const float (*b)[3] = f.box;
        for (int k = 0; k < 3; k++) if (b[k][k] <= 0) p_periodic = false;
        for (int k = 0; k < 3; k++) p_n[k] = 1;
        if (p_periodic) {
          const double least = std::min(b[0][0], std::min(b[1][1], b[2][2]));
          if (p_opt.distance > 0.5 * least) {
            error = "the distance is more than half the periodic box";
            return false;
          }
          //  Heights of the cell between opposite faces.
          const double x = b[0][0], y = b[1][1], z = b[2][2];
          const double bx = b[1][0], cx = b[2][0], cy = b[2][1];
          const double h[3] = {
            x * y * z / std::sqrt(y * y * z * z + bx * bx * z * z +
                                  (bx * cy - y * cx) * (bx * cy - y * cx)),
            y * z / std::sqrt(z * z + cy * cy), z };
          for (int k = 0; k < 3; k++)
            p_n[k] = std::max(1, (int)std::min(64.0, h[k] / (p_opt.distance * 1.0001)));
        }
        p_head.assign((size_t)p_n[0] * p_n[1] * p_n[2], -1);
        for (size_t i = 0; i < p_sites.acceptors.size(); i++) {
          int c[3];
          cell(p_sites.acceptors[i].atom, c);
          int& head = p_head[((size_t)c[0] * p_n[1] + c[1]) * p_n[2] + c[2]];
          p_next[i] = head;
          head = (int)i;
        }
        return true;
      }

      /** use(hydrogen number, acceptor number, distance, angle) for each bond
          of the hydrogens lo..hi-1. */
      template <class Use> void search(int lo, int hi, Use use) const
      {
        for (size_t d = 0; d < p_sites.donors.size(); d++) {
          const HbondDonor& don = p_sites.donors[d];
          const int nh = (int)don.hydrogens.size();
          if (p_first[d] + nh <= lo) continue;
          if (p_first[d] >= hi) break;
          int c[3], from[3], to[3];
          cell(don.atom, c);
          //  With fewer than three cells the neighbours on both sides coincide.
          for (int k = 0; k < 3; k++) {
            from[k] = p_n[k] < 3 ? 0 : c[k] - 1;
            to[k] = p_n[k] < 3 ? p_n[k] - 1 : c[k] + 1;
          }
          for (int i = from[0]; i <= to[0]; i++)
            for (int j = from[1]; j <= to[1]; j++)
              for (int k = from[2]; k <= to[2]; k++) {
                const size_t at = ((size_t)((i + p_n[0]) % p_n[0]) * p_n[1] +
                                   (j + p_n[1]) % p_n[1]) * p_n[2] + (k + p_n[2]) % p_n[2];
                for (int a = p_head[at]; a >= 0; a = p_next[a])
                  test(don, p_first[d], a, lo, hi, use);
              }
        }
      }

   private:
      template <class Use>
      void test(const HbondDonor& don, int first, int a, int lo, int hi, Use& use) const
      {
        const HbondAcceptor& acc = p_sites.acceptors[a];
        if (acc.atom == don.atom) return;
        if (!((don.side & HBOND_FIRST) && (acc.side & HBOND_SECOND)) &&
            !((don.side & HBOND_SECOND) && (acc.side & HBOND_FIRST))) return;
        double r[3];
        const double r2 = vector(don.atom, acc.atom, r);
        if (r2 > p_opt.distance * p_opt.distance || r2 <= 0) return;
        for (size_t n = 0; n < don.hydrogens.size(); n++) {
          const int h = first + (int)n;
          if (h < lo || h >= hi || don.hydrogens[n] == acc.atom) continue;
          double q[3];
          const double q2 = vector(don.atom, don.hydrogens[n], q);
          if (q2 <= 0) continue;
          const double c = (r[0] * q[0] + r[1] * q[1] + r[2] * q[2]) / std::sqrt(r2 * q2);
          const double angle = std::acos(std::max(-1.0, std::min(1.0, c))) * DEG;
          if (angle <= p_opt.angle) use(h, a, std::sqrt(r2), angle);
        }
      }

      double vector(int i, int j, double d[3]) const
      {
        for (int k = 0; k < 3; k++) d[k] = (double)p_f->x[3 * j + k] - p_f->x[3 * i + k];
        if (p_periodic) mdMinimumImage(d, p_f->box);
        return d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
      }

      void cell(int atom, int c[3]) const
      {
        c[0] = c[1] = c[2] = 0;
        if (!p_periodic) return;
        const float *x = &p_f->x[3 * atom];
        const float (*b)[3] = p_f->box;
        double s[3];
        s[2] = x[2] / b[2][2];
        s[1] = (x[1] - s[2] * b[2][1]) / b[1][1];
        s[0] = (x[0] - s[2] * b[2][0] - s[1] * b[1][0]) / b[0][0];
        for (int k = 0; k < 3; k++)
          c[k] = std::min(p_n[k] - 1, (int)((s[k] - std::floor(s[k])) * p_n[k]));
      }

      const HbondSites& p_sites;
      const HbondOptions& p_opt;
      const MdFrame *p_f = nullptr;
      bool p_periodic = true;
      int p_n[3] = {1, 1, 1};
      int p_nh = 0;
      std::vector<int> p_first;          // number of each donor's first hydrogen
      std::vector<int> p_head, p_next;   // acceptors of a cell, a linked list
};

struct Sum { int frames = 0; double distance = 0, angle = 0; };

struct Sample { uint32_t hydrogen, acceptor; int32_t frame; };

bool before(const Sample& a, const Sample& b)
{
  if (a.hydrogen != b.hydrogen) return a.hydrogen < b.hydrogen;
  if (a.acceptor != b.acceptor) return a.acceptor < b.acceptor;
  return a.frame < b.frame;
}

bool better(const HbondPair& a, const HbondPair& b)
{
  if (a.frames != b.frames) return a.frames > b.frames;
  if (a.donor != b.donor) return a.donor < b.donor;
  if (a.hydrogen != b.hydrogen) return a.hydrogen < b.hydrogen;
  return a.acceptor < b.acceptor;
}

//  Lags from one frame to half the run, evenly in log time when many.
std::vector<int> lagFrames(int frames)
{
  const int most = frames / 2, N = 100;
  std::vector<int> lags;
  for (int k = 0; k < N; k++) {
    const int n = most <= N ? k + 1
        : (int)std::lround(std::exp(std::log((double)most) * k / (N - 1)));
    if (n <= most && (lags.empty() || n > lags.back())) lags.push_back(n);
  }
  return lags;
}

void correlate(std::vector<Sample>& s, HbondResult& out)
{
  const int frames = (int)out.time.size();
  if (s.empty() || frames < 2) return;
  std::sort(s.begin(), s.end(), before);
  const double dt = (out.time.back() - out.time.front()) / (frames - 1);
  out.lag.push_back(0);
  out.correlation.push_back(1);
  for (int n : lagFrames(frames)) {
    //  Only times that have a frame n later count, so a bond that never breaks
    //  gives 1 at every lag.
    double kept = 0, all = 0;
    size_t j = 0;
    for (const Sample& a : s) {
      if (a.frame + n >= frames) continue;
      all++;
      const Sample later = { a.hydrogen, a.acceptor, a.frame + n };
      while (j < s.size() && before(s[j], later)) j++;
      if (j < s.size() && !before(later, s[j])) kept++;
    }
    if (!all) break;
    out.lag.push_back(n * dt);
    out.correlation.push_back(kept / all);
  }
  const double level = std::exp(-1.0);
  for (size_t k = 1; k < out.lag.size(); k++) {
    const double a = out.correlation[k - 1], b = out.correlation[k];
    if (b > level) continue;
    out.lifetime = out.lag[k];
    out.state = HbondResult::SHORTER;
    if (k > 1) {
      //  Between two lags as an exponential, or a line down to zero.
      const double part = b > 0 ? std::log(a / level) / std::log(a / b) : (a - level) / a;
      out.lifetime = out.lag[k - 1] + part * (out.lag[k] - out.lag[k - 1]);
      out.state = HbondResult::VALUE;
    }
    return;
  }
  if (out.lag.size() > 1) {
    out.lifetime = out.lag.back();
    out.state = HbondResult::LONGER;
  }
}

}  // namespace

bool hydrogenBonds(const MdSource& traj, const HbondSites& sites,
                   const HbondOptions& opt, HbondResult& out, std::string& error)
{
  out = HbondResult();
  error.clear();
  if (!(opt.distance > 0) || !(opt.angle > 0) || opt.angle > 180) {
    error = "the distance must be positive and the angle between 0 and 180 degrees";
    return false;
  }
  Finder finder(sites, opt);
  const int nh = finder.hydrogens();
  if (!nh) { error = "no donor with a hydrogen in the selection"; return false; }
  if (sites.acceptors.empty()) { error = "no acceptor in the selection"; return false; }

  std::vector<int> atomOf(nh), donorOf(nh);
  {
    int n = 0;
    for (const HbondDonor& d : sites.donors)
      for (int h : d.hydrogens) { atomOf[n] = h; donorOf[n++] = d.atom; }
  }

  std::unordered_map<uint64_t, Sum> sums;
  std::vector<Sample> samples;
  const bool all = opt.from > opt.to;
  //  Each pass takes the hydrogens lo..hi-1; hi comes down when their pairs
  //  exceed the limit.  The first pass also counts every bond.
  for (int lo = 0, hi = nh; lo < nh; ) {
    const bool first = lo == 0;
    MdTrajectoryReader rd;
    MdFrame fr;
    if (!rd.open(traj, error)) return false;
    sums.clear();
    while (rd.next(fr, error)) {
      //  Times are stored in single precision.
      const double eps = 1e-6 * (1 + std::fabs(fr.time));
      if (!all && fr.time < opt.from - eps) continue;
      if (!all && fr.time > opt.to + eps) break;
      if (fr.x.empty()) { error = traj.path + " has no positions"; return false; }
      if (fr.natoms != sites.natoms) {
        error = traj.path + " has " + std::to_string(fr.natoms) + " atoms and the topology " +
                std::to_string(sites.natoms);
        return false;
      }
      if (!finder.set(fr, error)) return false;
      const int frame = (int)out.time.size();
      int count = 0;
      finder.search(lo, first ? nh : hi, [&](int h, int a, double d, double angle) {
        count++;
        if (h < hi) {
          Sum& s = sums[(uint64_t)h << 32 | (uint32_t)a];
          s.frames++;
          s.distance += d;
          s.angle += angle;
          while (sums.size() > opt.maxPairs && hi - lo > 1) {
            hi = lo + (hi - lo) / 2;
            for (auto i = sums.begin(); i != sums.end(); )
              i = (int)(i->first >> 32) >= hi ? sums.erase(i) : std::next(i);
          }
        }
        if (first && h % out.stride == 0) {
          samples.push_back({ (uint32_t)h, (uint32_t)a, frame });
          while (samples.size() > opt.maxSamples && out.stride < nh) {
            out.stride *= 2;
            const uint32_t stride = out.stride;
            samples.erase(std::remove_if(samples.begin(), samples.end(),
                              [stride](const Sample& s) { return s.hydrogen % stride != 0; }),
                          samples.end());
          }
        }
      });
      if (first) {
        out.time.push_back(fr.time);
        out.count.push_back(count);
      }
    }
    if (!error.empty()) return false;
    if (out.time.empty()) {
      error = "the trajectory has no frames in the chosen time";
      return false;
    }
    if (first) {
      const size_t n = out.time.size();
      const double dt = n > 1 ? (out.time.back() - out.time.front()) / (n - 1) : 0;
      for (size_t i = 1; i < n; i++)
        if (std::fabs(out.time[i] - out.time[i - 1] - dt) >
            0.01 * dt + 1e-6 * std::fabs(out.time[i])) out.evenFrames = false;
      if (dt <= 0 && n > 1) out.evenFrames = false;
      if (out.evenFrames) correlate(samples, out);
      std::vector<Sample>().swap(samples);
    }
    out.passes++;
    out.totalPairs += (long long)sums.size();
    for (const auto& s : sums) {
      HbondPair p;
      const int h = (int)(s.first >> 32);
      p.donor = donorOf[h];
      p.hydrogen = atomOf[h];
      p.acceptor = sites.acceptors[(uint32_t)s.first].atom;
      p.frames = s.second.frames;
      p.distance = s.second.distance / p.frames;
      p.angle = s.second.angle / p.frames;
      //  A heap with the least of the best on top.
      if (out.pairs.size() < opt.top) {
        out.pairs.push_back(p);
        std::push_heap(out.pairs.begin(), out.pairs.end(), better);
      } else if (opt.top && better(p, out.pairs.front())) {
        std::pop_heap(out.pairs.begin(), out.pairs.end(), better);
        out.pairs.back() = p;
        std::push_heap(out.pairs.begin(), out.pairs.end(), better);
      }
    }
    const int width = hi - lo;
    lo = hi;
    hi = std::min(nh, lo + width);
  }
  std::sort(out.pairs.begin(), out.pairs.end(), better);
  return true;
}

bool readHbondSites(const std::string& path, HbondSites& sites, std::string& error)
{
  sites = HbondSites();
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot open " + path; return false; }
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string kind;
    if (!(ls >> kind)) continue;
    bool ok = true;
    auto atom = [&sites](int i) { return i >= 0 && i < sites.natoms; };
    if (kind == "atoms") {
      ok = (bool)(ls >> sites.natoms) && sites.natoms > 0;
    } else if (kind == "donor") {
      HbondDonor d;
      ok = (bool)(ls >> d.side >> d.atom) && atom(d.atom);
      for (int h; ls >> h; ) { ok = ok && atom(h); d.hydrogens.push_back(h); }
      sites.donors.push_back(d);
    } else if (kind == "acceptor") {
      HbondAcceptor a;
      ok = (bool)(ls >> a.side >> a.atom) && atom(a.atom);
      sites.acceptors.push_back(a);
    } else {
      ok = false;
    }
    if (!ok) { error = path + ": cannot read the line " + line; return false; }
  }
  if (!sites.natoms) { error = path + " does not give the number of atoms"; return false; }
  return true;
}
