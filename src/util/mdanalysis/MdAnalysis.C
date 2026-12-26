#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

#include "util/MdAnalysis.H"
#include "util/MdTrajectory.H"

namespace {
const double kPi = 3.14159265358979323846;
const double kBoltzmann = 1.380649e-23;   // J/K
const double kAmu = 1.66053906660e-27;    // kg
}

double mbDensity(double v, double massU, double T)
{
  const double a = massU * kAmu / (2 * kBoltzmann * T);
  return 4 * kPi * std::pow(a / kPi, 1.5) * v * v * std::exp(-a * v * v);
}

double mbMostProbable(double massU, double T)
{
  return std::sqrt(2 * kBoltzmann * T / (massU * kAmu));
}

double mbMean(double massU, double T)
{
  return std::sqrt(8 * kBoltzmann * T / (kPi * massU * kAmu));
}

double mbRms(double massU, double T)
{
  return std::sqrt(3 * kBoltzmann * T / (massU * kAmu));
}

DiffusionFit fitDiffusion(const std::vector<double>& time,
                          const std::vector<double>& msd, double from, double to)
{
  DiffusionFit r;
  if (time.size() < 2 || time.size() != msd.size()) return r;
  const double span = time.back();
  if (!(from < to)) { from = 0.25 * span; to = span; }
  double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, lo = 1e300, hi = -1e300;
  for (size_t i = 0; i < time.size(); i++) {
    if (time[i] < from || time[i] > to) continue;
    n++;
    sx += time[i]; sy += msd[i];
    sxx += time[i] * time[i]; sxy += time[i] * msd[i];
    lo = std::min(lo, time[i]); hi = std::max(hi, time[i]);
  }
  const double den = n * sxx - sx * sx;
  if (n < 2 || den <= 0) return r;
  r.slope = (n * sxy - sx * sy) / den;
  r.intercept = (sy - r.slope * sx) / n;
  r.D = r.slope / 6;
  r.from = lo; r.to = hi; r.points = (int)n;
  r.ok = true;
  return r;
}

//  v of the atoms becomes that of the molecules' centres of mass.
static void centreVelocities(std::vector<float>& v, const std::vector<double>& mass,
                             const std::vector<int>& first)
{
  for (size_t m = 0; m + 1 < first.size(); m++)
    for (int k = 0; k < 3; k++) {
      double p = 0, w = 0;
      for (int a = first[m]; a < first[m + 1]; a++) {
        p += mass[a] * v[3 * a + k];
        w += mass[a];
      }
      v[3 * m + k] = (float)(p / w);   // 3m+k <= 3 first[m]+k: not read again
    }
}

double translationTemperature(const MdSource& traj, const MdTopology& top,
                              std::string& error)
{
  std::vector<double> mass;
  std::vector<int> mol, ti, first;
  top.expand(mass, mol, ti);
  std::vector<double> total;
  for (size_t i = 0; i < mass.size(); i++) {
    if (i == 0 || mol[i] != mol[i - 1]) { first.push_back((int)i); total.push_back(0); }
    total.back() += mass[i];
  }
  first.push_back((int)mass.size());
  MdTrajectoryReader rd;
  MdFrame fr;
  if (!rd.open(traj, error)) return 0;
  double sum = 0;
  int frames = 0;
  while (rd.next(fr, error)) {
    if (fr.v.empty()) { error = traj.path + " has no velocities"; return 0; }
    if (fr.natoms != (int)mass.size()) {
      error = "the topology has a different number of atoms than the trajectory";
      return 0;
    }
    centreVelocities(fr.v, mass, first);
    for (size_t m = 0; m < total.size(); m++)
      for (int k = 0; k < 3; k++) sum += total[m] * fr.v[3 * m + k] * fr.v[3 * m + k];
    frames++;
  }
  if (!error.empty()) return 0;
  if (!frames || total.size() < 2) { error = traj.path + " has too few frames or molecules"; return 0; }
  //  u nm^2/ps^2 is 1e6 u m^2/s^2; the centre of mass of the box does not move.
  return sum / frames * 1e6 * kAmu / kBoltzmann / (3.0 * (total.size() - 1));
}

bool speedDistribution(const MdSource& trr, const MdTopology& top,
                       double refT, int nbins, std::vector<SpeedCurve>& out,
                       std::string& error, bool molecules)
{
  out.clear();
  if (refT <= 0 || nbins < 4) { error = "needs a reference temperature and bins"; return false; }
  std::vector<double> mass;
  std::vector<int> mol, ti;
  top.expand(mass, mol, ti);
  const std::vector<double> atomMass = mass;
  std::vector<int> firstAtom;   // of each molecule, and the end
  if (molecules) {
    mass.clear();
    for (size_t i = 0; i < atomMass.size(); i++) {
      if (i == 0 || mol[i] != mol[i - 1]) { firstAtom.push_back((int)i); mass.push_back(0); }
      mass.back() += atomMass[i];
    }
    firstAtom.push_back((int)atomMass.size());
  }
  // One curve per distinct mass: atoms of one mass have one distribution.
  std::map<long, int> curveOf;
  std::vector<int> curve(mass.size());
  std::vector<std::string> typeName;
  std::vector<double> curveMass;
  for (size_t i = 0; i < mass.size(); i++) {
    // Virtual sites (the TIP4P charge site) carry no mass and no speed.
    if (mass[i] <= 0) { curve[i] = -1; continue; }
    const long key = molecules ? ti[firstAtom[i]] : (long)std::floor(mass[i] * 1000 + 0.5);
    if (!curveOf.count(key)) {
      curveOf[key] = (int)curveMass.size();
      curveMass.push_back(mass[i]);
      if (molecules) {
        typeName.push_back(top.types[ti[firstAtom[i]]].name);
        curve[i] = curveOf[key];
        continue;
      }
      // the atom's own type name, for a mass no element has
      size_t start = i;
      while (start > 0 && mol[start - 1] == mol[i]) start--;
      typeName.push_back(top.types[ti[i]].atoms[i - start].type);
    }
    curve[i] = curveOf[key];
  }
  double lightest = curveMass[0];
  for (double m : curveMass) lightest = std::min(lightest, m);
  const double vmax = 4.5 * mbMostProbable(lightest, refT);

  std::vector<std::vector<double> > hist(curveMass.size(), std::vector<double>(nbins, 0.0));
  std::vector<double> sum(curveMass.size(), 0), sum2(curveMass.size(), 0), count(curveMass.size(), 0);
  MdTrajectoryReader rd;
  if (!rd.open(trr, error)) return false;
  MdFrame fr;
  int frames = 0;
  while (rd.next(fr, error)) {
    if (fr.v.empty()) { error = trr.path + " has no velocities"; return false; }
    if (fr.natoms != (int)atomMass.size()) {
      error = "the topology has a different number of atoms than the trajectory";
      return false;
    }
    if (molecules) centreVelocities(fr.v, atomMass, firstAtom);
    for (int i = 0; i < (int)mass.size(); i++) {
      const double vx = fr.v[3 * i], vy = fr.v[3 * i + 1], vz = fr.v[3 * i + 2];
      const double s = 1000.0 * std::sqrt(vx * vx + vy * vy + vz * vz);  // nm/ps -> m/s
      const int c = curve[i];
      if (c < 0) continue;
      sum[c] += s; sum2[c] += s * s; count[c]++;
      const int b = (int)(s / vmax * nbins);
      if (b < nbins) hist[c][b]++;
    }
    frames++;
  }
  if (!error.empty()) return false;
  if (!frames) { error = trr.path + " has no frames"; return false; }
  const double width = vmax / nbins;
  for (size_t c = 0; c < curveMass.size(); c++) {
    SpeedCurve s;
    s.label = molecules ? "" : elementForMass(curveMass[c]);
    if (s.label.empty()) s.label = typeName[c];
    s.mass = curveMass[c];
    s.refT = refT;
    s.vmax = vmax;
    s.samples = count[c];
    s.mean = sum[c] / count[c];
    s.rms = std::sqrt(sum2[c] / count[c]);
    s.density.resize(nbins);
    for (int b = 0; b < nbins; b++) s.density[b] = hist[c][b] / (count[c] * width);
    out.push_back(s);
  }
  return true;
}

std::string diffusionWarning(const std::vector<double>& time, const std::vector<double>& msd,
                             const DiffusionFit& fit, bool reduced)
{
  if (!fit.ok) return "";
  char b[200];
  double x = 0, y = 0, xx = 0, xy = 0, end = 0;
  int n = 0;
  for (size_t i = 0; i < time.size() && i < msd.size(); i++) {
    if (time[i] < fit.from * (1 - 1e-9) || time[i] > fit.to * (1 + 1e-9) || time[i] <= 0 || msd[i] <= 0) continue;
    const double lx = std::log(time[i]), ly = std::log(msd[i]);
    x += lx; y += ly; xx += lx * lx; xy += lx * ly; n++;
    end = msd[i];
  }
  //  0.3 nm is about the distance to a neighbour in a simple liquid.
  if (n && reduced && end < 1) {
    snprintf(b, sizeof b, "not a diffusion coefficient: the molecules have moved only %.2f sigma, less than the "
             "distance to a neighbour; the run is too short, or this is a solid", std::sqrt(end));
    return b;
  }
  if (n && !reduced && end < 0.09) {
    snprintf(b, sizeof b, "not a diffusion coefficient: the molecules have moved only %.2f nm, less than the "
             "distance to a neighbour (0.3 nm); the run is too short, or this is a solid", std::sqrt(end));
    return b;
  }
  const double det = n * xx - x * x;
  if (n < 3 || det <= 0) return "";
  const double power = (n * xy - x * y) / det;
  if (power > 0.8 && power < 1.2) return "";
  snprintf(b, sizeof b, "not a diffusion coefficient yet: the displacement grows as t^%.1f in this range, "
           "not as t; run longer or fit later times", power);
  return b;
}

std::string diffusionWarning(const MsdCurve& c, const DiffusionFit& fit, bool reduced)
{
  if (!fit.ok || !c.folded) return diffusionWarning(c.time, c.msd, fit, reduced);
  const char *length = reduced ? "sigma" : "nm", *time = reduced ? "tau" : "ps";
  char b[500], fly[120] = "";
  if (c.flight > 0)
    snprintf(fly, sizeof fly, "; at their speed they fly up to about %.2g %s in that time", c.flight, length);
  snprintf(b, sizeof b, "the diffusion coefficient is probably too small: between two frames (%.3g %s) the molecules "
           "move about half the box edge (%.3g %s) or more, and their path cannot be followed (%.2g %% of the steps are "
           "above 0.4 of the edge%s); write frames more often, or use a larger box",
           c.interval, time, c.edge, length, 100 * c.longSteps, fly);
  return b;
}

void mdMinimumImage(double d[3], const float box[3][3])
{
  for (int k = 2; k >= 0; k--) {
    if (box[k][k] <= 0) continue;
    const double n = std::floor(d[k] / box[k][k] + 0.5);
    for (int j = 0; j <= k; j++) d[j] -= n * box[k][j];
  }
}

bool displacement(const MdSource& traj, const MdTopology& top, int maxLags,
                  std::vector<MsdCurve>& out, std::string& error)
{
  out.clear();
  std::vector<double> mass;
  std::vector<int> mol, ti;
  top.expand(mass, mol, ti);
  const int nmol = mol.empty() ? 0 : mol.back() + 1;
  // atoms of a molecule are consecutive; first atom and count per molecule
  std::vector<int> first(nmol, -1), cnt(nmol, 0), molType(nmol, 0);
  std::vector<double> molMass(nmol, 0);
  for (size_t i = 0; i < mol.size(); i++) {
    if (first[mol[i]] < 0) first[mol[i]] = (int)i;
    cnt[mol[i]]++;
    molMass[mol[i]] += mass[i];
    molType[mol[i]] = ti[i];
  }
  std::vector<std::vector<std::pair<int, int>>> walks;
  size_t largest = 1;
  for (const MdTopology::MolType& t : top.types) {
    walks.push_back(t.walk());
    largest = std::max(largest, t.atoms.size());
  }
  std::vector<double> off(3 * largest, 0.0);   // from the first atom, which stays at 0
  MdTrajectoryReader rd;
  if (!rd.open(traj, error)) return false;
  MdFrame fr;
  std::vector<std::vector<float> > pos;   // per frame, 3*nmol unwrapped COM
  std::vector<double> times;
  std::vector<double> prev(3 * nmol, 0.0), shift(3 * nmol, 0.0);
  std::vector<int> prevImage;
  //  Per molecule type: steps, long ones along each axis, and the sum of v^2.
  struct Steps { double n = 0, far[3] = {0, 0, 0}, v2 = 0, nv = 0; };
  std::vector<Steps> steps(top.types.size());
  double edge = 0;
  while (rd.next(fr, error)) {
    if (fr.x.empty()) { error = traj.path + " has no positions"; return false; }
    if (fr.natoms != (int)mass.size()) {
      error = "the topology has a different number of atoms than the trajectory";
      return false;
    }
    std::vector<double> com(3 * nmol);
    for (int m = 0; m < nmol; m++) {
      const float *r0 = &fr.x[3 * first[m]];
      double acc[3];
      for (int k = 0; k < 3; k++) acc[k] = mass[first[m]] * r0[k];
      //  Made whole from bond to bond: a chain can be longer than half the box,
      //  and then the nearest image of its first atom is the wrong one.
      for (const std::pair<int, int>& s : walks[molType[m]]) {
        const float *from = r0 + 3 * s.first, *r = r0 + 3 * s.second;
        double step[3] = {r[0] - from[0], r[1] - from[1], r[2] - from[2]};
        if (!fr.unwrapped) mdMinimumImage(step, fr.box);
        const double w = mass[first[m] + s.second];
        for (int k = 0; k < 3; k++) {
          off[3 * s.second + k] = off[3 * s.first + k] + step[k];
          acc[k] += w * (r0[k] + off[3 * s.second + k]);
        }
      }
      for (int k = 0; k < 3; k++) com[3 * m + k] = acc[k] / molMass[m];
    }
    std::vector<float> un(3 * nmol);
    for (int m = 0; m < nmol; m++) {
      double c[3] = {com[3 * m], com[3 * m + 1], com[3 * m + 2]};
      if (!pos.empty() && !fr.unwrapped) {
        // follow the molecule through the box: the step is the nearest-image one
        double d[3] = {c[0] - prev[3 * m], c[1] - prev[3 * m + 1], c[2] - prev[3 * m + 2]};
        if (!fr.image.empty() && !prevImage.empty()) {
          //  The crossings since the last frame, not all so far: the box may change.
          for (int k = 0; k < 3; k++) {
            const int n = fr.image[3 * first[m] + k] - prevImage[3 * first[m] + k];
            for (int j = 0; j <= k; j++) d[j] += n * (double)fr.box[k][j];
          }
        } else {
          mdMinimumImage(d, fr.box);
          Steps& s = steps[molType[m]];
          s.n++;
          double rest[3] = {d[0], d[1], d[2]};
          for (int k = 2; k >= 0; k--) {
            if (fr.box[k][k] <= 0) continue;
            const double part = rest[k] / fr.box[k][k];
            for (int j = 0; j <= k; j++) rest[j] -= part * fr.box[k][j];
            if (std::fabs(part) > 0.4) s.far[k]++;
          }
          if (!fr.v.empty()) {
            double p[3] = {0, 0, 0};
            for (int a = first[m]; a < first[m] + cnt[m]; a++)
              for (int k = 0; k < 3; k++) p[k] += mass[a] * fr.v[3 * a + k];
            s.v2 += (p[0] * p[0] + p[1] * p[1] + p[2] * p[2]) / (molMass[m] * molMass[m]);
            s.nv++;
          }
        }
        for (int k = 0; k < 3; k++) {
          shift[3 * m + k] += d[k] - (c[k] - prev[3 * m + k]);
        }
      }
      for (int k = 0; k < 3; k++) {
        prev[3 * m + k] = c[k];
        un[3 * m + k] = (float)(c[k] + shift[3 * m + k]);
      }
    }
    for (int k = 0; k < 3; k++)
      if (fr.box[k][k] > 0 && (edge <= 0 || fr.box[k][k] < edge)) edge = fr.box[k][k];
    prevImage = fr.image;
    pos.push_back(un);
    times.push_back(fr.time);
  }
  if (!error.empty()) return false;
  //  ecce-md writes its last step whatever the interval: lags need even frames.
  if (times.size() > 2) {
    const size_t n = times.size();
    const double even = times[1] - times[0], last = times[n - 1] - times[n - 2];
    if (std::fabs(last - even) > 0.01 * even) { pos.pop_back(); times.pop_back(); }
  }
  const int F = (int)pos.size();
  if (F < 4) { error = traj.path + " has too few frames"; return false; }
  const double dt = (times.back() - times.front()) / (F - 1);
  const int maxLag = F / 2;
  std::vector<int> lags;
  for (int i = 0; i < std::max(2, maxLags); i++) {
    int l = (int)std::floor(std::pow((double)maxLag, (double)i / (std::max(2, maxLags) - 1)) + 0.5);
    l = std::max(1, std::min(maxLag, l));
    if (lags.empty() || l > lags.back()) lags.push_back(l);
  }
  const int ntypes = (int)top.types.size();
  std::vector<int> typeMols(ntypes, 0);
  for (int m = 0; m < nmol; m++) typeMols[molType[m]]++;
  std::vector<MsdCurve> curves(ntypes);
  for (int t = 0; t < ntypes; t++) {
    curves[t].label = top.types[t].name;
    curves[t].molecules = typeMols[t];
    //  Gaussian steps with 0.5 % above 0.4 of the edge lose about 2 % of D; a path
    //  folded all over has 20 %. Speed alone proves nothing: in a liquid the
    //  molecules collide and stay near. It only makes fewer long steps enough.
    const Steps& s = steps[t];
    if (s.n <= 0) continue;
    MsdCurve& c = curves[t];
    c.longSteps = std::max(s.far[0], std::max(s.far[1], s.far[2])) / s.n;
    c.interval = dt;
    c.edge = edge;
    c.flight = s.nv > 0 ? std::sqrt(s.v2 / s.nv) * dt : 0;
    c.folded = c.longSteps > (c.flight > edge / 2 ? 0.001 : 0.005);
  }
  for (int lag : lags) {
    // at most ~2000 origins per lag, evenly spread
    const int nOrg = F - lag;
    const int step = std::max(1, nOrg / 2000);
    std::vector<double> acc(ntypes, 0.0);
    long used = 0;
    for (int o = 0; o < nOrg; o += step, used++) {
      const float *a = &pos[o][0], *b = &pos[o + lag][0];
      for (int m = 0; m < nmol; m++) {
        const double dx = b[3 * m] - a[3 * m], dy = b[3 * m + 1] - a[3 * m + 1],
                     dz = b[3 * m + 2] - a[3 * m + 2];
        acc[molType[m]] += dx * dx + dy * dy + dz * dz;
      }
    }
    for (int t = 0; t < ntypes; t++) {
      if (!typeMols[t]) continue;
      curves[t].time.push_back(lag * dt);
      curves[t].msd.push_back(acc[t] / ((double)used * typeMols[t]));
    }
  }
  for (int t = 0; t < ntypes; t++)
    if (typeMols[t]) out.push_back(curves[t]);
  return true;
}

namespace {

std::string number(double v)
{
  char b[40];
  snprintf(b, sizeof b, "%.6g", v);
  return b;
}

std::string list(const std::vector<double>& v)
{
  std::string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + number(v[i]);
  return s;
}

std::vector<std::string> split(const std::string& s, char sep)
{
  std::vector<std::string> r;
  std::string cur;
  for (char c : s) {
    if (c == sep) { r.push_back(cur); cur.clear(); }
    else cur += c;
  }
  r.push_back(cur);
  return r;
}

std::vector<double> numbers(const std::string& s)
{
  std::vector<double> v;
  if (s.empty()) return v;
  for (const std::string& f : split(s, ',')) v.push_back(atof(f.c_str()));
  return v;
}

}  // namespace

std::vector<std::string> encodeSpeed(const std::vector<SpeedCurve>& curves)
{
  std::vector<std::string> r;
  for (const SpeedCurve& c : curves)
    r.push_back(c.label + ";" + number(c.mass) + ";" + number(c.refT) + ";" +
                number(c.vmax) + ";" + number(c.mean) + ";" + number(c.rms) + ";" +
                number(c.samples) + ";" + list(c.density));
  return r;
}

std::vector<std::string> encodeMsd(const std::vector<MsdCurve>& curves)
{
  std::vector<std::string> r;
  for (const MsdCurve& c : curves)
    r.push_back(c.label + ";" + std::to_string(c.molecules) + ";" + list(c.time) +
                ";" + list(c.msd) + (c.folded ? ";" + list({c.longSteps, c.interval, c.edge, c.flight}) : ""));
  return r;
}

bool decodeSpeed(const std::vector<std::string>& records, std::vector<SpeedCurve>& out)
{
  out.clear();
  for (const std::string& rec : records) {
    std::vector<std::string> f = split(rec, ';');
    if (f.size() != 8) return false;
    SpeedCurve c;
    c.label = f[0]; c.mass = atof(f[1].c_str()); c.refT = atof(f[2].c_str());
    c.vmax = atof(f[3].c_str()); c.mean = atof(f[4].c_str());
    c.rms = atof(f[5].c_str()); c.samples = atof(f[6].c_str());
    c.density = numbers(f[7]);
    out.push_back(c);
  }
  return true;
}

bool decodeMsd(const std::vector<std::string>& records, std::vector<MsdCurve>& out)
{
  out.clear();
  for (const std::string& rec : records) {
    std::vector<std::string> f = split(rec, ';');
    if (f.size() != 4 && f.size() != 5) return false;
    MsdCurve c;
    if (f.size() == 5) {   // only a path that may be folded has it
      const std::vector<double> s = numbers(f[4]);
      if (s.size() != 4) return false;
      c.folded = true;
      c.longSteps = s[0]; c.interval = s[1]; c.edge = s[2]; c.flight = s[3];
    }
    c.label = f[0]; c.molecules = atoi(f[1].c_str());
    c.time = numbers(f[2]); c.msd = numbers(f[3]);
    if (c.time.size() != c.msd.size()) return false;
    out.push_back(c);
  }
  return true;
}

std::string speedCsv(const std::vector<SpeedCurve>& curves)
{
  std::string out = "# speed distributions; density per m/s, Maxwell-Boltzmann at the run's reference temperature\n";
  for (const SpeedCurve& c : curves) {
    out += "# " + c.label + " mass_u=" + number(c.mass) + " T_ref_K=" + number(c.refT) +
           " mean_m/s=" + number(c.mean) + " rms_m/s=" + number(c.rms) + "\n";
    out += "speed_m/s," + c.label + "_measured," + c.label + "_MB\n";
    const size_t n = c.density.size();
    for (size_t b = 0; b < n; b++) {
      const double v = (b + 0.5) * c.vmax / n;
      out += number(v) + "," + number(c.density[b]) + "," + number(mbDensity(v, c.mass, c.refT)) + "\n";
    }
  }
  return out;
}

std::string msdCsv(const std::vector<MsdCurve>& curves, double fitFrom, double fitTo)
{
  std::string out = "# mean-square displacement of molecule centres of mass\n";
  for (const MsdCurve& c : curves) {
    const DiffusionFit f = fitDiffusion(c.time, c.msd, fitFrom, fitTo);
    out += "# " + c.label + " molecules=" + std::to_string(c.molecules);
    if (f.ok)
      out += " D_1e-5cm2/s=" + number(toE5cm2s(f.D)) + " fit_ps=" + number(f.from) + "-" + number(f.to);
    out += "\ntime_ps," + c.label + "_msd_nm2\n";
    for (size_t i = 0; i < c.time.size(); i++)
      out += number(c.time[i]) + "," + number(c.msd[i]) + "\n";
  }
  return out;
}
