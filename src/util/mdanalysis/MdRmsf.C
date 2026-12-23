#include <cmath>
#include <fstream>
#include <functional>
#include <sstream>

#include "util/MdAnalysis.H"
#include "util/MdRmsf.H"
#include "util/MdTrajectory.H"

namespace {

typedef std::vector<double> Coords;   // 3 per atom, nm

//  Eigenvector of the largest eigenvalue of a symmetric 4x4 matrix (Jacobi).
void largestEigenvector(double a[4][4], double q[4])
{
  double v[4][4];
  for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) v[i][j] = i == j;
  for (int sweep = 0; sweep < 60; sweep++) {
    double off = 0, diag = 0;
    for (int i = 0; i < 4; i++) {
      diag += a[i][i] * a[i][i];
      for (int j = i + 1; j < 4; j++) off += a[i][j] * a[i][j];
    }
    if (off <= 1e-30 * diag) break;
    for (int p = 0; p < 3; p++)
      for (int r = p + 1; r < 4; r++) {
        if (a[p][r] == 0) continue;
        const double th = (a[r][r] - a[p][p]) / (2 * a[p][r]);
        const double t = (th >= 0 ? 1 : -1) / (std::fabs(th) + std::sqrt(th * th + 1));
        const double c = 1 / std::sqrt(t * t + 1), s = t * c;
        for (int k = 0; k < 4; k++) {
          const double x = a[k][p], y = a[k][r];
          a[k][p] = c * x - s * y;
          a[k][r] = s * x + c * y;
        }
        for (int k = 0; k < 4; k++) {
          const double x = a[p][k], y = a[r][k];
          a[p][k] = c * x - s * y;
          a[r][k] = s * x + c * y;
        }
        for (int k = 0; k < 4; k++) {
          const double x = v[k][p], y = v[k][r];
          v[k][p] = c * x - s * y;
          v[k][r] = s * x + c * y;
        }
      }
  }
  int best = 0;
  for (int i = 1; i < 4; i++) if (a[i][i] > a[best][best]) best = i;
  for (int k = 0; k < 4; k++) q[k] = v[k][best];
}

//  Move the fit atoms' centre of mass to the origin.
void centre(Coords& x, const std::vector<RmsfAtom>& atoms)
{
  double c[3] = {0, 0, 0}, m = 0;
  for (size_t i = 0; i < atoms.size(); i++) {
    if (!atoms[i].fit) continue;
    m += atoms[i].mass;
    for (int k = 0; k < 3; k++) c[k] += atoms[i].mass * x[3 * i + k];
  }
  for (size_t i = 0; i < x.size(); i++) x[i] -= c[i % 3] / m;
}

//  Rotate centred x onto centred ref: Horn's quaternion, a proper rotation
//  also for flat or linear groups.
void rotateOnto(Coords& x, const Coords& ref, const std::vector<RmsfAtom>& atoms)
{
  double s[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
  for (size_t i = 0; i < atoms.size(); i++) {
    if (!atoms[i].fit) continue;
    for (int a = 0; a < 3; a++)
      for (int b = 0; b < 3; b++)
        s[a][b] += atoms[i].mass * x[3 * i + a] * ref[3 * i + b];
  }
  double n[4][4] = {
    {s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]},
    {0, s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2]},
    {0, 0, -s[0][0] + s[1][1] - s[2][2], s[1][2] + s[2][1]},
    {0, 0, 0, -s[0][0] - s[1][1] + s[2][2]}};
  for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) n[i][j] = n[j][i];
  double q[4];
  largestEigenvector(n, q);
  const double w = q[0], a = q[1], b = q[2], c = q[3];
  const double r[3][3] = {
    {w * w + a * a - b * b - c * c, 2 * (a * b - w * c), 2 * (a * c + w * b)},
    {2 * (a * b + w * c), w * w - a * a + b * b - c * c, 2 * (b * c - w * a)},
    {2 * (a * c - w * b), 2 * (b * c + w * a), w * w - a * a - b * b + c * c}};
  for (size_t i = 0; i < atoms.size(); i++) {
    const double p[3] = {x[3 * i], x[3 * i + 1], x[3 * i + 2]};
    for (int k = 0; k < 3; k++)
      x[3 * i + k] = r[k][0] * p[0] + r[k][1] * p[1] + r[k][2] * p[2];
  }
}

//  Put each molecule at the periodic image nearest to where its centre was;
//  returns how many had to be moved.
int follow(Coords& x, const std::vector<RmsfAtom>& atoms, const float box[3][3],
           std::vector<double>& centres)
{
  int moved = 0;
  const bool first = centres.empty();
  size_t m = 0;
  for (size_t i = 0; i < atoms.size(); m++) {
    size_t end = i;
    double c[3] = {0, 0, 0};
    for (; end < atoms.size() && atoms[end].molecule == atoms[i].molecule; end++)
      for (int k = 0; k < 3; k++) c[k] += x[3 * end + k];
    for (int k = 0; k < 3; k++) c[k] /= (double)(end - i);
    if (first) {
      centres.insert(centres.end(), c, c + 3);
    } else {
      double step[3], shift[3], size = 0;
      for (int k = 0; k < 3; k++) step[k] = c[k] - centres[3 * m + k];
      mdMinimumImage(step, box);
      for (int k = 0; k < 3; k++) {
        shift[k] = centres[3 * m + k] + step[k] - c[k];
        size += std::fabs(shift[k]);
        centres[3 * m + k] += step[k];
      }
      if (size > 1e-6) {
        moved++;
        for (size_t j = i; j < end; j++)
          for (int k = 0; k < 3; k++) x[3 * j + k] += shift[k];
      }
    }
    i = end;
  }
  return moved;
}

bool positions(const MdFrame& f, const std::string& path, size_t natoms, Coords& x,
               std::string& error)
{
  if (f.x.empty()) { error = path + " has no positions"; return false; }
  if ((size_t)f.natoms != natoms) {
    error = path + " has a different number of atoms than the selection";
    return false;
  }
  x.assign(f.x.begin(), f.x.end());
  return true;
}

}  // namespace

bool rmsf(const std::string& reference, const std::string& traj,
          const std::vector<RmsfAtom>& atoms, double from, double to,
          RmsfResult& out, std::string& error)
{
  out = RmsfResult();
  error.clear();
  int nfit = 0, nout = 0;
  double fitMass = 0;
  for (const RmsfAtom& a : atoms) {
    if (a.fit) { nfit++; fitMass += a.mass; }
    nout += a.out;
  }
  if (nfit < 3 || fitMass <= 0) {
    error = "the fit needs at least three atoms with mass";
    return false;
  }
  if (!nout) { error = "no atoms to analyse"; return false; }

  MdFrame fr;
  Coords ref, x;
  std::vector<double> centres;
  {
    MdTrajectoryReader rd;
    if (!rd.open(reference, error)) return false;
    if (!rd.next(fr, error)) {
      if (error.empty()) error = reference + " has no frames";
      return false;
    }
    if (!positions(fr, reference, atoms.size(), ref, error)) return false;
  }
  follow(ref, atoms, fr.box, centres);
  centre(ref, atoms);

  //  Running mean and sum of squares (Welford): no large sums to subtract.
  Coords mean(ref.size(), 0.0);
  std::vector<double> sq(atoms.size(), 0.0);
  MdTrajectoryReader rd;
  if (!rd.open(traj, error)) return false;
  const bool all = from > to;
  while (rd.next(fr, error)) {
    if (!positions(fr, traj, atoms.size(), x, error)) return false;
    out.jumps += follow(x, atoms, fr.box, centres);
    //  Times are stored in single precision.
    const double eps = 1e-6 * (1 + std::fabs(fr.time));
    if (!all && fr.time < from - eps) continue;
    if (!all && fr.time > to + eps) break;
    centre(x, atoms);
    rotateOnto(x, ref, atoms);
    if (!out.frames++) out.from = fr.time;
    out.to = fr.time;
    for (size_t i = 0; i < x.size(); i++) {
      const double d = x[i] - mean[i];
      mean[i] += d / out.frames;
      sq[i / 3] += d * (x[i] - mean[i]);
    }
  }
  if (!error.empty()) return false;
  if (out.frames < 2) {
    error = "a fluctuation needs at least two frames; the trajectory has " +
            std::to_string(out.frames) + " in the chosen time";
    return false;
  }

  double sum = 0, mass = 0, plain = 0;
  int n = 0, last = 0;
  auto close = [&]() {
    if (n) out.residue.push_back(std::sqrt(mass > 0 ? sum / mass : plain / n));
    sum = mass = plain = 0;
    n = 0;
  };
  for (size_t i = 0; i < atoms.size(); i++) {
    if (!atoms[i].out) continue;
    const double msf = sq[i] / out.frames;
    out.atom.push_back(std::sqrt(msf));
    if (n && atoms[i].residue != last) close();
    last = atoms[i].residue;
    sum += atoms[i].mass * msf;
    mass += atoms[i].mass;
    plain += msf;
    n++;
  }
  close();
  return true;
}

bool rmsd(const std::string& reference, const std::string& traj,
          const std::vector<RmsfAtom>& atoms, const RmsdOptions& opt,
          RmsdResult& out, std::string& error)
{
  out = RmsdResult();
  error.clear();
  int nfit = 0, nout = 0;
  double fitMass = 0, outMass = 0;
  for (const RmsfAtom& a : atoms) {
    if (a.fit) { nfit++; fitMass += a.mass; }
    if (a.out) { nout++; outMass += a.mass; }
  }
  if (nfit < 3 || fitMass <= 0) {
    error = "the fit needs at least three atoms with mass";
    return false;
  }
  if (!nout || outMass <= 0) { error = "no atoms with mass to analyse"; return false; }

  //  Calls use(x, time) with each frame of the chosen window, molecules followed
  //  across the box and the fit atoms centred; stop when it returns false.
  auto each = [&](bool windowed, std::vector<double>& centres, int& jumps,
                  const std::function<bool(Coords&, double)>& use) {
    MdTrajectoryReader rd;
    MdFrame fr;
    Coords x;
    if (!rd.open(traj, error)) return false;
    while (rd.next(fr, error)) {
      if (!positions(fr, traj, atoms.size(), x, error)) return false;
      jumps += follow(x, atoms, fr.box, centres);
      const double eps = 1e-6 * (1 + std::fabs(fr.time));
      if (windowed && opt.from <= opt.to) {
        if (fr.time < opt.from - eps) continue;
        if (fr.time > opt.to + eps) break;
      }
      centre(x, atoms);
      if (!use(x, fr.time)) break;
    }
    return error.empty();
  };

  Coords ref;
  if (opt.reference == RmsdOptions::Frame) {
    std::vector<double> centres;
    int jumps = 0;
    bool found = false;
    if (!each(false, centres, jumps, [&](Coords& x, double t) {
          if (t < opt.frameTime - 1e-6 * (1 + std::fabs(t))) return true;
          ref = x;
          out.referenceTime = t;
          found = true;
          return false;
        }))
      return false;
    if (!found) { error = "the trajectory has no frame at or after the reference time"; return false; }
  } else {
    MdTrajectoryReader rd;
    MdFrame fr;
    std::vector<double> centres;
    if (!rd.open(reference, error)) return false;
    if (!rd.next(fr, error)) {
      if (error.empty()) error = reference + " has no frames";
      return false;
    }
    if (!positions(fr, reference, atoms.size(), ref, error)) return false;
    follow(ref, atoms, fr.box, centres);
    centre(ref, atoms);
  }

  if (opt.reference == RmsdOptions::Average) {
    std::vector<double> centres;
    int jumps = 0, n = 0;
    Coords mean(ref.size(), 0.0);
    const Coords start = ref;
    if (!each(true, centres, jumps, [&](Coords& x, double) {
          rotateOnto(x, start, atoms);
          n++;
          for (size_t i = 0; i < x.size(); i++) mean[i] += (x[i] - mean[i]) / n;
          return true;
        }))
      return false;
    if (!n) { error = "no frames in the chosen time"; return false; }
    ref = mean;
    centre(ref, atoms);
  }

  std::vector<double> centres;
  if (!each(true, centres, out.jumps, [&](Coords& x, double t) {
        rotateOnto(x, ref, atoms);
        double sum = 0;
        for (size_t i = 0; i < atoms.size(); i++) {
          if (!atoms[i].out) continue;
          double d2 = 0;
          for (int k = 0; k < 3; k++) d2 += (x[3 * i + k] - ref[3 * i + k]) * (x[3 * i + k] - ref[3 * i + k]);
          sum += atoms[i].mass * d2;
        }
        out.time.push_back(t);
        out.value.push_back(std::sqrt(sum / outMass));
        return true;
      }))
    return false;
  if (out.time.empty()) { error = "no frames in the chosen time"; return false; }
  return true;
}

bool readRmsfAtoms(const std::string& path, std::vector<RmsfAtom>& atoms,
                   std::string& error)
{
  atoms.clear();
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot open " + path; return false; }
  std::string line;
  while (std::getline(in, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
    std::istringstream ls(line);
    RmsfAtom a;
    if (!(ls >> a.molecule >> a.residue >> a.mass >> a.fit >> a.out)) {
      error = path + ": cannot read the line " + line;
      return false;
    }
    atoms.push_back(a);
  }
  if (atoms.empty()) { error = path + " lists no atoms"; return false; }
  return true;
}
