#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "util/MdAnalysis.H"
#include "util/MdRdf.H"
#include "util/MdTrajectory.H"

namespace {
const double kPi = 3.14159265358979323846;
const double kPairs = 2e10;

bool usable(const MdFrame& fr, const MdSource& traj, int natoms, std::string& error)
{
  if (fr.x.empty()) error = traj.path + " has no positions";
  else if (fr.natoms != natoms)
    error = "the topology has a different number of atoms than the trajectory";
  else if (fr.box[0][0] <= 0 || fr.box[1][1] <= 0 || fr.box[2][2] <= 0)
    error = "a density needs a periodic box, which " + traj.path + " does not have";
  return error.empty();
}

double volume(const MdFrame& fr)  // the box is lower triangular
{
  return (double)fr.box[0][0] * fr.box[1][1] * fr.box[2][2];
}

double halfEdge(const MdFrame& fr)
{
  return 0.5 * std::min(fr.box[0][0], std::min(fr.box[1][1], fr.box[2][2]));
}

//  Distance between the two faces that the axis' box vector joins.
double height(const MdFrame& fr, int axis)
{
  const float *a = fr.box[(axis + 1) % 3], *b = fr.box[(axis + 2) % 3];
  const double n[3] = {(double)a[1] * b[2] - a[2] * b[1], (double)a[2] * b[0] - a[0] * b[2],
                       (double)a[0] * b[1] - a[1] * b[0]};
  return volume(fr) / std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
}

/** Adds the pairs of one frame closer than sqrt(max2) to the bins.  With twice
    the groups are the same and in the same order: a pair is looked at once. */
void countPairs(const MdFrame& fr, const MdGroups& groups, bool twice, double max2,
                double perBin, std::vector<double>& count)
{
  const bool straight = fr.box[1][0] == 0 && fr.box[2][0] == 0 && fr.box[2][1] == 0;
  const double L[3] = {fr.box[0][0], fr.box[1][1], fr.box[2][2]};
  const int n = (int)groups.sel.size(), last = (int)count.size() - 1;
  const double each = twice ? 2 : 1;
  //  Atoms folded into the box, so that the nearest image needs no rounding.
  auto place = [&](int atom, int k) {
    const double x = fr.x[3 * atom + k];
    return straight ? x - L[k] * std::floor(x / L[k]) : x;
  };
  std::vector<double> x[3], d2(n);
  for (int k = 0; k < 3; k++)
    for (int j : groups.sel) x[k].push_back(place(j, k));
  const double *px = x[0].data(), *py = x[1].data(), *pz = x[2].data();
  for (size_t m = 0; m < groups.ref.size(); m++) {
    const int i = groups.ref[m], start = twice ? (int)m + 1 : 0;
    const double a = place(i, 0), b = place(i, 1), c = place(i, 2);
    if (straight)
      for (int j = start; j < n; j++) {
        double dx = std::fabs(px[j] - a), dy = std::fabs(py[j] - b), dz = std::fabs(pz[j] - c);
        dx = std::min(dx, L[0] - dx);
        dy = std::min(dy, L[1] - dy);
        dz = std::min(dz, L[2] - dz);
        d2[j] = dx * dx + dy * dy + dz * dz;
      }
    else
      for (int j = start; j < n; j++) {
        double d[3] = {px[j] - a, py[j] - b, pz[j] - c};
        mdMinimumImage(d, fr.box);
        d2[j] = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
      }
    for (int j = start; j < n; j++)
      if (d2[j] < max2 && groups.sel[j] != i)
        count[std::min(last, (int)(std::sqrt(d2[j]) * perBin))] += each;
  }
}

bool inWindow(double t, double from, double to) { return t >= from - 1e-6 && t <= to + 1e-6; }
}

bool readMdGroups(const std::string& path, MdGroups& g, std::string& error)
{
  g = MdGroups();
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot open " + path; return false; }
  std::string line, key;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    if (!(ls >> key)) continue;
    int i;
    double w;
    if (key == "atoms") ls >> g.natoms;
    else if (key == "ref") while (ls >> i) g.ref.push_back(i);
    else if (key == "sel") while (ls >> i) g.sel.push_back(i);
    else if (key == "weight" && ls >> i >> w) { g.sel.push_back(i); g.weight.push_back(w); }
    else { error = path + ": cannot read the line " + line; return false; }
  }
  for (const std::vector<int> *v : { &g.ref, &g.sel })
    for (int i : *v)
      if (i < 0 || i >= g.natoms) { error = path + ": an atom is not in the run"; return false; }
  if (g.sel.empty()) { error = path + " lists no atoms"; return false; }
  return true;
}

bool radialDistribution(const MdSource& traj, const MdGroups& groups, double bin,
                        double rmax, double from, double to, RdfResult& out,
                        std::string& error)
{
  out = RdfResult();
  if (bin <= 0 || groups.ref.empty()) { error = "needs two groups and a bin width"; return false; }
  MdTrajectoryReader rd;
  MdFrame fr;
  const double pairs = (double)groups.ref.size() * groups.sel.size();
  double half = 0;
  long total = 0;
  if (!rd.open(traj, error)) return false;
  while (rd.next(fr, error)) {
    if (!inWindow(fr.time, from, to)) continue;
    if (!usable(fr, traj, groups.natoms, error)) return false;
    half = total ? std::min(half, halfEdge(fr)) : halfEdge(fr);
    total++;
  }
  if (!error.empty()) return false;
  if (!total) { error = traj.path + " has no frames in this time"; return false; }
  out.stride = (int)std::max(1.0, std::ceil(pairs * total / kPairs));
  out.rmax = rmax > 0 ? std::min(rmax, half) : half;

  // Half bins, so that r = 0, bin, 2 bin ... are the centres of whole ones.
  const double h = bin / 2;
  const int nr = (int)std::floor(out.rmax / bin + 1e-6);
  if (nr < 1) { error = "the largest distance is less than one bin"; return false; }
  std::vector<double> count(2 * nr + 1, 0.0);
  const double max2 = std::pow((2 * nr + 1) * h, 2);
  double perVolume = 0;
  long seen = 0;
  const bool twice = groups.ref == groups.sel;
  if (!rd.open(traj, error)) return false;
  while (rd.next(fr, error)) {
    if (!inWindow(fr.time, from, to) || seen++ % out.stride) continue;
    countPairs(fr, groups, twice, max2, 1 / h, count);
    perVolume += 1 / volume(fr);
    if (!out.frames++) out.from = fr.time;
    out.to = fr.time;
  }
  if (!error.empty()) return false;
  const double perRef = 1.0 / (groups.ref.size() * (double)out.frames);
  const double rho = groups.sel.size() * perVolume / out.frames;
  double below = 0;
  for (int i = 0; i <= nr; i++) {
    const double lo = i ? (2 * i - 1) * h : 0, hi = (2 * i + 1) * h;
    const double n = (i ? count[2 * i - 1] : 0) + count[2 * i];
    out.r.push_back(i * bin);
    out.g.push_back(n * perRef / (rho * 4 / 3 * kPi * (hi * hi * hi - lo * lo * lo)));
    if (i) below += count[2 * i - 1];
    out.cn.push_back(below * perRef);
    below += count[2 * i];
  }
  return true;
}

bool densityProfile(const MdSource& traj, const MdGroups& groups, int axis,
                    int slices, double from, double to, ProfileResult& out,
                    std::string& error)
{
  out = ProfileResult();
  if (axis < 0 || axis > 2 || slices < 1) { error = "needs an axis and slices"; return false; }
  MdTrajectoryReader rd;
  MdFrame fr;
  out.density.assign(slices, 0.0);
  if (!rd.open(traj, error)) return false;
  while (rd.next(fr, error)) {
    if (!inWindow(fr.time, from, to)) continue;
    if (!usable(fr, traj, groups.natoms, error)) return false;
    const double L = height(fr, axis), V = volume(fr);
    for (size_t n = 0; n < groups.sel.size(); n++) {
      //  The fraction along the box vector: a Cartesian coordinate of a tilted
      //  box depends on which periodic image of the atom is stored.
      double r[3], s = 0;
      for (int k = 0; k < 3; k++) r[k] = fr.x[3 * groups.sel[n] + k] - fr.origin[k];
      for (int m = 2; m >= axis; m--) {
        s = r[m] / fr.box[m][m];
        for (int k = 0; k < m; k++) r[k] -= s * fr.box[m][k];
      }
      s -= std::floor(s);
      const int k = std::min(slices - 1, (int)(s * slices));
      out.density[k] += (n < groups.weight.size() ? groups.weight[n] : 1) * slices / V;
    }
    out.length += L;
    out.boxVolume += V;
    if (!out.frames++) out.from = fr.time;
    out.to = fr.time;
  }
  if (!error.empty()) return false;
  if (!out.frames) { error = traj.path + " has no frames in this time"; return false; }
  for (double& d : out.density) d /= out.frames;
  out.length /= out.frames;
  out.boxVolume /= out.frames;
  return true;
}
