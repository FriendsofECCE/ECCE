#include <algorithm>
#include <cmath>
#include <map>

#include "util/MdAnalysis.H"
#include "util/MdResidence.H"

bool residenceTime(const MdSource& traj, const MdGroups& groups, const ResidenceOptions& opt,
                   ResidenceResult& out, std::string& error)
{
  out = ResidenceResult();
  if (groups.ref.empty() || opt.cutoff <= 0) { error = "needs two groups and a cut-off"; return false; }
  MdTrajectoryReader rd;
  MdFrame fr;
  std::vector<double> times;
  //  member[pair] has one flag per frame; a pair is (centre, solvent atom).
  std::map<long long, std::vector<char>> member;
  std::vector<char> seenMolecule(groups.natoms, 0);
  const double c2 = opt.cutoff * opt.cutoff;
  double inSum = 0;
  if (!rd.open(traj, error)) return false;
  while (rd.next(fr, error)) {
    if (fr.time < opt.from - 1e-6 || fr.time > opt.to + 1e-6) continue;
    if (fr.x.empty() || fr.natoms != groups.natoms) {
      error = fr.x.empty() ? traj.path + " has no positions"
                           : "the topology has a different number of atoms than the trajectory";
      return false;
    }
    if (fr.box[0][0] <= 0 || fr.box[1][1] <= 0 || fr.box[2][2] <= 0) {
      error = "a shell needs a periodic box, which " + traj.path + " does not have";
      return false;
    }
    const int f = (int)times.size();
    times.push_back(fr.time);
    for (int j : groups.sel) {
      bool any = false;
      for (int i : groups.ref) {
        if (i == j) continue;
        double d[3];
        for (int k = 0; k < 3; k++) d[k] = fr.x[3 * j + k] - fr.x[3 * i + k];
        mdMinimumImage(d, fr.box);
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] >= c2) continue;
        std::vector<char>& m = member[(long long)i * groups.natoms + j];
        m.resize(f + 1, 0);
        m[f] = 1;
        any = true;
        inSum += 1;
      }
      if (any) seenMolecule[j] = 1;
    }
  }
  if (!error.empty()) return false;
  const int n = (int)times.size();
  if (n < 2) { error = traj.path + " has fewer than two frames in this time"; return false; }
  out.frames = n;
  out.from = times[0];
  out.to = times[n - 1];
  out.dt = (out.to - out.from) / (n - 1);
  //  xtc and trr store the time in single precision: late in a run it is rounded.
  for (int f = 1; f < n; f++)
    if (std::fabs(times[f] - times[f - 1] - out.dt) > 1e-3 * out.dt + 1e-6 + 2.5e-7 * std::fabs(times[f])) out.even = false;
  if (!out.even) { error = "the frames are not at equal spacing, which the correlation needs"; return false; }
  out.inShell = inSum / n;
  for (char s : seenMolecule) out.molecules += s;

  //  C(k) = pairs that were in at an origin and still count as staying k frames
  //  later, over the pairs in at the origins; a gap of up to gstar frames is allowed.
  const int gstar = (int)std::floor(opt.tstar / out.dt + 1e-6);
  const int maxLag = n / 2;
  std::vector<double> stay(maxLag + 1, 0.0), origins(maxLag + 1, 0.0);
  for (auto& kv : member) {
    std::vector<char>& m = kv.second;
    m.resize(n, 0);
    for (int t0 = 0; t0 < n; t0++) {
      if (!m[t0]) continue;
      for (int k = 0; k <= maxLag && t0 + k < n; k++) origins[k] += 1;
      int gap = 0;
      for (int k = 0; k <= maxLag && t0 + k < n; k++) {
        if (m[t0 + k]) gap = 0;
        else if (++gap > gstar) break;
        if (m[t0 + k]) stay[k] += 1;
      }
    }
  }
  for (int k = 0; k <= maxLag; k++) {
    if (origins[k] <= 0) break;
    out.lag.push_back(k * out.dt);
    out.correlation.push_back(stay[k] / origins[k]);
  }
  //  ln C = -t / tau through the origin, over the lags with C(t) >= fitMin.
  double st = 0, stt = 0;
  int used = 0;
  for (size_t k = 1; k < out.lag.size(); k++) {
    const double c = out.correlation[k];
    if (c < opt.fitMin || c <= 0) break;
    st += out.lag[k] * std::log(c);
    stt += out.lag[k] * out.lag[k];
    out.fitTo = out.lag[k];
    used++;
  }
  if (used >= 2 && st < 0) {
    out.state = ResidenceResult::Value;
    out.residence = -stt / st;
    out.fitFrom = out.lag[1];
    out.coarse = out.residence < 3 * out.dt;
    out.shortRun = out.residence > (out.to - out.from) / 3;
  }
  return true;
}
