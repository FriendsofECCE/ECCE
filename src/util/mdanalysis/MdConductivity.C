#include <algorithm>
#include <cmath>
#include <cstdio>

#include "util/MdAnalysis.H"
#include "util/MdConductivity.H"

namespace {

const double kElementary = 1.602176634e-19, kBoltzmann = 1.380649e-23;

struct Curves
{
   std::vector<double> lag, ion[2], charge;
   std::vector<double> squared[2];   ///< ion[], each ion weighted by its charge squared
};

//  pos[f][3*i]: unwrapped paths of the ions, ion i has charge q[i] (e).
Curves meanSquares(const std::vector<std::vector<float>>& pos, int f0, int f1, double dt,
                   const std::vector<int>& kind, const std::vector<double>& q)
{
   Curves c;
   const int n = f1 - f0, nion = (int)kind.size(), maxLag = n / 2;
   double q2 = 0, w[2] = {0, 0};
   int cnt[2] = {0, 0};
   for (int i = 0; i < nion; i++) { q2 += q[i] * q[i]; w[kind[i]] += q[i] * q[i]; cnt[kind[i]]++; }
   const int stride = std::max(1, maxLag / 100);
   for (int lag = stride; lag <= maxLag; lag += stride) {
      const int norg = n - lag, ostep = std::max(1, norg / 2000);
      double acc[2] = {0, 0}, accQ[2] = {0, 0}, col = 0;
      long used = 0;
      for (int o = 0; o < norg; o += ostep, used++) {
         const float *a = &pos[f0 + o][0], *b = &pos[f0 + o + lag][0];
         double j[3] = {0, 0, 0};
         for (int i = 0; i < nion; i++) {
            double s = 0;
            for (int k = 0; k < 3; k++) {
               const double d = b[3 * i + k] - a[3 * i + k];
               s += d * d;
               j[k] += q[i] * d;
            }
            acc[kind[i]] += s;
            accQ[kind[i]] += q[i] * q[i] * s;
         }
         col += j[0] * j[0] + j[1] * j[1] + j[2] * j[2];
      }
      c.lag.push_back(lag * dt);
      for (int s = 0; s < 2; s++) {
         c.ion[s].push_back(cnt[s] ? acc[s] / (used * cnt[s]) : 0);
         c.squared[s].push_back(w[s] > 0 ? accQ[s] / (used * w[s]) : 0);
      }
      c.charge.push_back(col / (used * q2));
   }
   return c;
}

struct Fits
{
   double d[2] = {0, 0}, ne = 0, coll = 0;  ///< nm^2/ps, S/m
   double tNe[2] = {0, 0};
   DiffusionFit fitCharge;
   bool ok = false;
};

Fits conductivities(const Curves& c, const std::vector<int>& kind, const std::vector<double>& q,
                    double volume, double T)
{
   Fits r;
   double w[2] = {0, 0}, q2 = 0;
   for (size_t i = 0; i < kind.size(); i++) { w[kind[i]] += q[i] * q[i]; q2 += q[i] * q[i]; }
   if (c.lag.size() < 3) return r;
   //  nm^2/ps to m^2/s is 1e-6, nm^3 to m^3 is 1e-27.
   const double factor = kElementary * kElementary * 1e-6 / (volume * 1e-27 * kBoltzmann * T);
   //  Nernst-Einstein sums q^2 D over the ions: Na+ and Ca2+ are both cations,
   //  and their mean D times their summed q^2 would be another number.
   double part[2] = {0, 0}, sumD = 0;
   for (int s = 0; s < 2; s++) {
      DiffusionFit f = fitDiffusion(c.lag, c.ion[s], 0, 0);
      if (!f.ok) return r;
      r.d[s] = f.D;
      if (w[s] > 0) {
         f = fitDiffusion(c.lag, c.squared[s], 0, 0);
         if (!f.ok) return r;
      }
      part[s] = w[s] * f.D;
      sumD += part[s];
   }
   r.fitCharge = fitDiffusion(c.lag, c.charge, 0, 0);
   if (!r.fitCharge.ok) return r;
   r.ne = factor * sumD;
   r.coll = factor * q2 * r.fitCharge.D;
   for (int s = 0; s < 2; s++) r.tNe[s] = sumD > 0 ? part[s] / sumD : 0;
   r.ok = true;
   return r;
}

}  // namespace

bool ionConductivity(const MdSource& traj, const MdGroups& groups, const ConductivityOptions& opt,
                     ConductivityResult& out, std::string& error)
{
   out = ConductivityResult();
   if (groups.ref.empty() || groups.sel.empty()) { error = "needs the cations as ref and the anions as sel"; return false; }
   if (opt.temperature <= 0) { error = "needs the temperature"; return false; }
   //  An ion is one or several atoms; its path is their centre of mass.
   std::vector<ConductivityOptions::Ion> ions = opt.ions;
   if (ions.empty()) {
      for (int i : groups.ref) ions.push_back({0, opt.chargeRef, {i}, {1.0}});
      for (int i : groups.sel) ions.push_back({1, opt.chargeSel, {i}, {1.0}});
   }
   std::vector<int> atom, owner, kind;
   std::vector<double> q;
   out.ions[0] = out.ions[1] = 0;
   for (size_t k = 0; k < ions.size(); k++) {
      const ConductivityOptions::Ion& io = ions[k];
      if (io.atoms.empty() || io.mass.size() != io.atoms.size()) { error = "an ion without atoms or masses"; return false; }
      kind.push_back(io.kind);
      q.push_back(io.charge);
      out.ions[io.kind]++;
      for (int i : io.atoms) {
         if (i < 0 || i >= groups.natoms) { error = "an ion has an atom outside the system"; return false; }
         atom.push_back(i);
         owner.push_back((int)k);
      }
   }
   const int nion = (int)ions.size(), natom = (int)atom.size();

   MdTrajectoryReader rd;
   MdFrame fr;
   std::vector<std::vector<float>> pos;
   std::vector<double> times, prev(3 * natom, 0.0), cur(3 * natom, 0.0);
   std::vector<int> prevImage;
   double steps = 0, far = 0, vol = 0, edge = 0;
   if (!rd.open(traj, error)) return false;
   while (rd.next(fr, error)) {
      if (fr.time < opt.from - 1e-6 || fr.time > opt.to + 1e-6) continue;
      if (fr.x.empty() || fr.natoms != groups.natoms) {
         error = fr.x.empty() ? traj.path + " has no positions"
                              : "the topology has a different number of atoms than the trajectory";
         return false;
      }
      if (fr.box[0][0] <= 0 || fr.box[1][1] <= 0 || fr.box[2][2] <= 0) {
         error = "a conductivity needs the volume of a periodic box, which " + traj.path + " does not have";
         return false;
      }
      std::vector<double> com(3 * nion, 0.0), mass(nion, 0.0);
      std::vector<int> firstOf(nion, -1);
      for (int i = 0; i < natom; i++) {
         const float *r = &fr.x[3 * atom[i]];
         double d[3] = {0, 0, 0};
         if (!pos.empty()) {
            for (int k = 0; k < 3; k++) d[k] = r[k] - prev[3 * i + k];
            if (fr.unwrapped) {}
            else if (!fr.image.empty() && !prevImage.empty()) {
               for (int k = 0; k < 3; k++) {
                  const int n = fr.image[3 * atom[i] + k] - prevImage[3 * atom[i] + k];
                  for (int j = 0; j <= k; j++) d[j] += n * (double)fr.box[k][j];
               }
            } else {
               mdMinimumImage(d, fr.box);
               steps++;
               for (int k = 0; k < 3; k++)
                  if (std::fabs(d[k]) > 0.4 * fr.box[k][k]) { far++; break; }
            }
         }
         for (int k = 0; k < 3; k++) {
            prev[3 * i + k] = r[k];
            cur[3 * i + k] += d[k];
         }
         if (pos.empty()) {
            //  Start with the atoms of one ion together, whatever the box did to them.
            double w[3] = {0, 0, 0};
            if (firstOf[owner[i]] >= 0) {
               for (int k = 0; k < 3; k++) w[k] = r[k] - cur[3 * firstOf[owner[i]] + k];
               mdMinimumImage(w, fr.box);
               for (int k = 0; k < 3; k++) cur[3 * i + k] = cur[3 * firstOf[owner[i]] + k] + w[k];
            } else {
               firstOf[owner[i]] = i;
               for (int k = 0; k < 3; k++) cur[3 * i + k] = r[k];
            }
         }
      }
      for (int i = 0, a = 0; i < nion; i++)
         for (size_t j = 0; j < ions[i].atoms.size(); j++, a++) {
            const double m = ions[i].mass[j];
            mass[i] += m;
            for (int k = 0; k < 3; k++) com[3 * i + k] += m * cur[3 * a + k];
         }
      std::vector<float> un(3 * nion);
      for (int i = 0; i < 3 * nion; i++) un[i] = (float)(com[i] / mass[i / 3]);
      prevImage = fr.image;
      vol += (double)fr.box[0][0] * fr.box[1][1] * fr.box[2][2];
      edge = std::min({(double)fr.box[0][0], (double)fr.box[1][1], (double)fr.box[2][2]});
      pos.push_back(un);
      times.push_back(fr.time);
   }
   if (!error.empty()) return false;
   const int n = (int)pos.size();
   if (n < 8) { error = traj.path + " has too few frames in this time for a conductivity"; return false; }
   out.frames = n;
   out.from = times[0];
   out.to = times[n - 1];
   out.dt = (out.to - out.from) / (n - 1);
   for (int f = 1; f < n; f++)
      if (std::fabs(times[f] - times[f - 1] - out.dt) > 1e-3 * out.dt + 1e-6 + 2.5e-7 * std::fabs(times[f])) {
         error = "the frames are not at equal spacing, which the displacement needs";
         return false;
      }
   out.volume = vol / n;

   const Curves c = meanSquares(pos, 0, n, out.dt, kind, q);
   const Fits all = conductivities(c, kind, q, out.volume, opt.temperature);
   if (!all.ok) { error = "the run is too short to fit the displacement"; return false; }
   out.lag = c.lag;
   for (int s = 0; s < 2; s++) { out.msdIon[s] = c.ion[s]; out.diffusion[s] = all.d[s]; out.transference[s] = all.tNe[s]; }
   out.msdCharge = c.charge;
   out.nernstEinstein = all.ne;
   out.collective = all.coll;
   out.fitFrom = all.fitCharge.from;
   out.fitTo = all.fitCharge.to;

   //  Spread of the blocks: the standard error of their mean.
   const int blocks = 5, len = n / blocks;
   if (len >= 8) {
      double sn = 0, sn2 = 0, sc = 0, sc2 = 0;
      int ok = 0;
      for (int b = 0; b < blocks; b++) {
         const Fits f = conductivities(meanSquares(pos, b * len, (b + 1) * len, out.dt, kind, q), kind, q,
                                       out.volume, opt.temperature);
         if (!f.ok) continue;
         sn += f.ne; sn2 += f.ne * f.ne; sc += f.coll; sc2 += f.coll * f.coll;
         ok++;
      }
      if (ok >= 3) {
         out.nernstEinsteinError = std::sqrt(std::max(0.0, (sn2 - sn * sn / ok) / (ok - 1) / ok));
         out.collectiveError = std::sqrt(std::max(0.0, (sc2 - sc * sc / ok) / (ok - 1) / ok));
      }
   }

   //  Warnings, the worst first.
   char b[300];
   if (steps > 0 && far / steps > 0.005) {
      snprintf(b, sizeof b, "the frames are too far apart: ions move about half the box edge (%.3g nm) or more "
               "between two frames (%.2g %% of the steps are above 0.4 of it), their paths cannot be followed and "
               "both conductivities are too small; write frames more often, or use a larger box",
               edge, 100 * far / steps);
      out.warnings.push_back(b);
   }
   for (int s = 0; s < 2; s++) {
      DiffusionFit f = fitDiffusion(c.lag, c.ion[s], 0, 0);
      const std::string w = diffusionWarning(c.lag, c.ion[s], f);
      if (!w.empty()) { out.warnings.push_back(std::string(s ? "anions: " : "cations: ") + w); }
   }
   const std::string wc = diffusionWarning(c.lag, c.charge, all.fitCharge);
   if (!wc.empty()) out.warnings.push_back("collective: " + wc);
   if (out.ions[0] < 10 || out.ions[1] < 10) {
      snprintf(b, sizeof b, "only %d cations and %d anions: too few for a steady average; "
               "the collective conductivity especially is noise", out.ions[0], out.ions[1]);
      out.warnings.push_back(b);
   }
   if (out.collectiveError < 0)
      out.warnings.push_back("the run is too short to give an error from 5 blocks");
   return true;
}
