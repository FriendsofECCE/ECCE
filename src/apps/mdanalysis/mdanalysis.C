// Speed distributions and mean-square displacements of a GROMACS run, from
// its topology and .trr/.xtc, or of an ecce-md run, from its input and .gro.  Writes the ecce-parse-md.txt the job parser
// turns into the Builder's Speed Distribution and Displacement panels.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "util/MdAnalysis.H"
#include "util/MdHbond.H"
#include "util/MdRdf.H"
#include "util/MdRmsf.H"
#include "util/MdTrajectory.H"

namespace {
void usage()
{
  fprintf(stderr,
    "usage: mdanalysis --top run.top (--mdp run.mdp | --tref K)\n"
    "         [--vel file.trr] [--traj file.trr|file.xtc] [--lags N]\n"
    "         [--fit-from ps --fit-to ps] [--out ecce-parse-md.txt]\n"
    "--vel gives the speed distributions, --traj the displacements;\n"
    "a summary goes to standard output.\n"
    "       mdanalysis --eccemd run.mdin --traj eccemd.gro [--out ecce-parse-md.txt]\n"
    "both, for a run of ecce-md; the speeds are those of whole molecules.\n"
    "       mdanalysis --rdf groups.txt --traj file [--bin nm] [--rmax nm]\n"
    "       mdanalysis --profile groups.txt --traj file [--axis x|y|z] [--slices N]\n"
    "         [--from ps] [--to ps]\n"
    "g(r) and coordination number, density along an axis.  groups.txt: \"atoms N\",\n"
    "\"ref atom...\" and \"sel atom...\", or \"weight atom w\"; atoms from 0.\n"
    "       mdanalysis --rmsf atoms.txt --ref start.trr --traj file.trr|file.xtc\n"
    "         [--from ps] [--to ps]\n"
    "fluctuations (nm) after a fit on start.trr; molecules must be whole.\n"
    "atoms.txt has a line per atom: molecule residue mass fit(0|1) out(0|1).\n"
    "       mdanalysis --hbonds sites.txt --traj file.trr|file.xtc\n"
    "         [--distance nm] [--angle degrees] [--pairs N] [--no-pbc]\n"
    "         [--from ps] [--to ps]\n"
    "hydrogen bonds: number per frame, correlation and lifetime, and the N most\n"
    "frequent pairs.  sites.txt: \"atoms N\", \"donor side atom hydrogen...\" and\n"
    "\"acceptor side atom\"; atoms from 0, side 1 or 2 for a group, 3 for both.\n");
}

int runHbonds(const std::string& list, const std::string& traj, const HbondOptions& opt)
{
  HbondSites sites;
  HbondResult r;
  std::string err;
  if (!readHbondSites(list, sites, err) || !hydrogenBonds(traj, sites, opt, r, err)) {
    fprintf(stderr, "mdanalysis: %s\n", err.c_str());
    return 1;
  }
  for (size_t i = 0; i < r.time.size(); i++) printf("frame %.10g %d\n", r.time[i], r.count[i]);
  const char *state[] = { "none", "value", "shorter", "longer" };
  printf("lifetime %s %.6g\neven %d\nstride %d\n", state[r.state], r.lifetime,
         r.evenFrames ? 1 : 0, r.stride);
  for (size_t i = 0; i < r.lag.size(); i++) printf("lag %.10g %.6g\n", r.lag[i], r.correlation[i]);
  printf("total %lld\n", r.totalPairs);
  for (const HbondPair& p : r.pairs)
    printf("pair %d %d %d %d %.6g %.6g\n", p.donor, p.hydrogen, p.acceptor, p.frames,
           p.distance, p.angle);
  return 0;
}

int fail(const std::string& why)
{
  fprintf(stderr, "mdanalysis: %s\n", why.c_str());
  return 1;
}

int runRdf(const std::string& list, const std::string& traj, double bin, double rmax,
           double from, double to)
{
  MdGroups g;
  RdfResult r;
  std::string err;
  if (!readMdGroups(list, g, err) || !radialDistribution(traj, g, bin, rmax, from, to, r, err))
    return fail(err);
  printf("frames %d %.10g %.10g\nstride %d\nrmax %.10g\n", r.frames, r.from, r.to, r.stride, r.rmax);
  for (size_t i = 0; i < r.r.size(); i++) printf("rdf %.10g %.9g %.9g\n", r.r[i], r.g[i], r.cn[i]);
  return 0;
}

int runProfile(const std::string& list, const std::string& traj, int axis, int slices,
               double from, double to)
{
  MdGroups g;
  ProfileResult r;
  std::string err;
  if (!readMdGroups(list, g, err) || !densityProfile(traj, g, axis, slices, from, to, r, err))
    return fail(err);
  printf("frames %d %.10g %.10g\nlength %.10g\nvolume %.10g\n", r.frames, r.from, r.to, r.length, r.boxVolume);
  for (double d : r.density) printf("slice %.9g\n", d);
  return 0;
}

int runRmsf(const std::string& list, const std::string& ref, const std::string& traj,
            double from, double to)
{
  std::vector<RmsfAtom> atoms;
  RmsfResult r;
  std::string err;
  if (!readRmsfAtoms(list, atoms, err) || !rmsf(ref, traj, atoms, from, to, r, err)) {
    fprintf(stderr, "mdanalysis: %s\n", err.c_str());
    return 1;
  }
  printf("frames %d %.10g %.10g\njumps %d\n", r.frames, r.from, r.to, r.jumps);
  for (double v : r.atom) printf("atom %.9g\n", v);
  for (double v : r.residue) printf("residue %.9g\n", v);
  return 0;
}
}

int main(int argc, char **argv)
{
  std::string topPath, mdp, vel, traj, outPath, err;
  std::string rmsfList, ref, hbondList, eccemd, rdfList, profileList, axis = "z";
  double bin = 0.002, rmax = 0;
  int slices = 50;
  HbondOptions hb;
  double tref = 0, fitFrom = 0, fitTo = 0, from = -1e30, to = 1e30;
  int lags = 120;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--top" && more) topPath = argv[++i];
    else if (a == "--mdp" && more) mdp = argv[++i];
    else if (a == "--tref" && more) tref = atof(argv[++i]);
    else if (a == "--vel" && more) vel = argv[++i];
    else if (a == "--traj" && more) traj = argv[++i];
    else if (a == "--out" && more) outPath = argv[++i];
    else if (a == "--lags" && more) lags = atoi(argv[++i]);
    else if (a == "--fit-from" && more) fitFrom = atof(argv[++i]);
    else if (a == "--fit-to" && more) fitTo = atof(argv[++i]);
    else if (a == "--rmsf" && more) rmsfList = argv[++i];
    else if (a == "--hbonds" && more) hbondList = argv[++i];
    else if (a == "--eccemd" && more) eccemd = argv[++i];
    else if (a == "--rdf" && more) rdfList = argv[++i];
    else if (a == "--profile" && more) profileList = argv[++i];
    else if (a == "--bin" && more) bin = atof(argv[++i]);
    else if (a == "--rmax" && more) rmax = atof(argv[++i]);
    else if (a == "--axis" && more) axis = argv[++i];
    else if (a == "--slices" && more) slices = atoi(argv[++i]);
    else if (a == "--distance" && more) hb.distance = atof(argv[++i]);
    else if (a == "--angle" && more) hb.angle = atof(argv[++i]);
    else if (a == "--pairs" && more) hb.top = (size_t)strtoul(argv[++i], 0, 10);
    else if (a == "--no-pbc") hb.periodic = false;
    else if (a == "--ref" && more) ref = argv[++i];
    else if (a == "--from" && more) from = atof(argv[++i]);
    else if (a == "--to" && more) to = atof(argv[++i]);
    else { usage(); return 2; }
  }
  if (!rmsfList.empty()) {
    if (ref.empty() || traj.empty()) { usage(); return 2; }
    return runRmsf(rmsfList, ref, traj, from, to);
  }
  if (!hbondList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    hb.from = from;
    hb.to = to;
    return runHbonds(hbondList, traj, hb);
  }
  if (!rdfList.empty() || !profileList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    if (!rdfList.empty()) return runRdf(rdfList, traj, bin, rmax, from, to);
    return runProfile(profileList, traj, axis.empty() ? -1 : axis[0] - 'x', slices, from, to);
  }
  const bool ecce = !eccemd.empty();
  if (ecce && traj.empty()) { usage(); return 2; }
  if (!ecce && (topPath.empty() || (vel.empty() && traj.empty()))) { usage(); return 2; }
  MdTopology top;
  bool noSpeeds = false;
  if (ecce) {
    double t = 0;
    MdTrajectoryReader rd;
    MdFrame one;
    if (!readEcceMd(eccemd, traj, top, t, err) || !rd.open(traj, err)) return fail(err);
    if (rd.next(one, err) && !one.v.empty()) vel = traj;
    else noSpeeds = true;
    if (tref <= 0) tref = t;
    if (tref <= 0 && !noSpeeds) {
      tref = translationTemperature(traj, top, err);
      if (!err.empty()) return fail(err);
      printf("constant energy: Maxwell-Boltzmann at the mean temperature of the run, %.1f K\n", tref);
    }
  } else if (!readTopology(topPath, top, err)) { fprintf(stderr, "mdanalysis: %s\n", err.c_str()); return 1; }
  if (tref <= 0 && !mdp.empty()) tref = mdpReferenceTemperature(mdp);

  std::string out;
  if (!vel.empty()) {
    std::vector<SpeedCurve> sp;
    if (tref <= 0) { fprintf(stderr, "mdanalysis: no reference temperature (--mdp or --tref)\n"); return 1; }
    if (!speedDistribution(vel, top, tref, 100, sp, err, ecce)) { fprintf(stderr, "mdanalysis: %s\n", err.c_str()); return 1; }
    for (const SpeedCurve& c : sp) {
      printf("speeds %-4s mass %.4f u, T_ref %.1f K: most probable %.1f, mean %.1f (MB %.1f), rms %.1f (MB %.1f) m/s\n",
             c.label.c_str(), c.mass, c.refT, mbMostProbable(c.mass, c.refT), c.mean,
             mbMean(c.mass, c.refT), c.rms, mbRms(c.mass, c.refT));
    }
    for (const std::string& r : encodeSpeed(sp)) out += "ECCE-MDSPEED " + r + "\n";
  }
  if (noSpeeds) {
    printf("no speeds: %s has no velocities\n", traj.c_str());
    out += "ECCE-MDSPEED none\n";
  }
  std::vector<MsdCurve> ms;
  if (!traj.empty() && !displacement(traj, top, lags, ms, err)) {
    //  The speeds of a short ecce-md run are worth having without the rest.
    if (!ecce || out.empty()) return fail(err);
    printf("no displacements: %s\n", err.c_str());
  } else if (!traj.empty()) {
    for (const MsdCurve& c : ms) {
      DiffusionFit f = fitDiffusion(c.time, c.msd, fitFrom, fitTo);
      if (!f.ok) continue;
      printf("msd %-6s %d molecules: D = %.4g x 1e-5 cm2/s (%.4g nm2/ps), fit %.4g-%.4g ps, %d points\n",
             c.label.c_str(), c.molecules, toE5cm2s(f.D), f.D, f.from, f.to, f.points);
      const std::string warning = diffusionWarning(c.time, c.msd, f);
      if (!warning.empty()) printf("warning, %s: %s\n", c.label.c_str(), warning.c_str());
    }
    for (const std::string& r : encodeMsd(ms)) out += "ECCE-MDMSD " + r + "\n";
  }
  if (!outPath.empty()) {
    FILE *f = fopen(outPath.c_str(), "wb");
    if (!f || fwrite(out.data(), 1, out.size(), f) != out.size()) {
      fprintf(stderr, "mdanalysis: cannot write %s\n", outPath.c_str());
      return 1;
    }
    fclose(f);
  }
  return 0;
}
