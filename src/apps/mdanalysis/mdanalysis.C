// Speed distributions and mean-square displacements of a GROMACS run, from
// its topology and .trr/.xtc, of an ecce-md run, from its input and .gro, or of a
// run its code describes (MdSystem.H), such as LAMMPS'.  Writes the ecce-parse-md.txt the job parser
// turns into the Builder's Speed Distribution and Displacement panels.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "util/MdAnalysis.H"
#include "util/MdEnergy.H"
#include "util/MdHbond.H"
#include "util/MdRdf.H"
#include "util/MdConductivity.H"
#include "util/MdViscosity.H"
#include "util/MdResidence.H"
#include "util/MdRmsf.H"
#include "util/MdWhole.H"
#include "util/MdSystem.H"
#include "util/MdTrajectory.H"

namespace {
//  The shared functions count speeds in m/s and temperatures in K. This is the
//  temperature at which k_B T / (1 u) is 1 (nm/ps)^2, so with it reduced numbers
//  (k_B = 1) go through them, and speeds come out as 1000 times sigma/tau.
const double kReducedT = 1e6 * 1.66053906660e-27 / 1.380649e-23;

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
    "       mdanalysis --system run.mdsystem --traj file [--fit-from ps --fit-to ps]\n"
    "         [--out ecce-parse-md.txt]\n"
    "both, for a run described in a file (ecce-mdsystem 1); in reduced units the\n"
    "results are too, and go to standard output only.  With --rdf and --profile\n"
    "--system gives the units of the trajectory.\n"
    "       mdanalysis --frames --traj file\n"
    "         the number and time of every frame with positions\n"
    "       mdanalysis --edr ener.edr [--terms N,N...] [--from ps] [--to ps]\n"
    "         the terms of a GROMACS energy file; those chosen by number (from 1):\n"
    "         average, error estimate (- if none), RMSD, drift, points and 1 if they come\n"
    "         from the sums over all energy steps; then the time and values of every frame\n"
    "       mdanalysis --gro names.txt --traj file N:FILE.gro ...\n"
    "         writes those frames; names.txt has RESIDUE RESNAME NAME per atom\n"
    "       mdanalysis --whole atoms.txt --traj file [--system run.mdsystem] --out out.trr [--first]\n"
    "         the atoms chosen, their molecules whole and followed through the box\n"
    "       mdanalysis --gyrate atoms.txt --traj file [--system run.mdsystem] [--from ps] [--to ps]\n"
    "         atoms.txt: natoms N, atom INDEX MOLECULE MASS, bond I J,\n"
    "         pull GROUP INDEX MOLECULE MASS (the two groups a pull holds apart)\n"
    "       mdanalysis --chains atoms.txt --traj file [--system run.mdsystem] [--from ps] [--to ps]\n"
    "         each molecule of atoms.txt a chain: \"chains N SINGLE\", then per frame \"size ps\"\n"
    "         and over the chains mean Rg, mean end-to-end, mean Rg^2, mean end-to-end^2;\n"
    "         without bond lines a chain is followed from one listed atom to the next\n"
    "       mdanalysis --rdf groups.txt --traj file [--bin nm] [--rmax nm]\n"
    "       mdanalysis --profile groups.txt --traj file [--axis x|y|z] [--slices N]\n"
    "         [--from ps] [--to ps]\n"
    "g(r) and coordination number, density along an axis.  groups.txt: \"atoms N\",\n"
    "\"ref atom...\" and \"sel atom...\", or \"weight atom w\"; atoms from 0.\n"
    "       mdanalysis --heights atoms.txt --traj file [--from ps] [--to ps] [--max-frames N]\n"
    "z (nm) of the atoms listed (numbers from 0), a line per frame after \"frame ps Lx Ly Lz\".\n"
    "       mdanalysis --residence groups.txt --traj file [--cutoff nm] [--tstar ps]\n"
    "         [--from ps] [--to ps]\n"
    "residence time of the molecules of sel (one atom each) in the shell of ref.\n"
    "       mdanalysis --conductivity groups.txt --traj file --temperature K\n"
    "         [--charge-ref e] [--charge-sel e] [--ions file] [--from ps] [--to ps]\n"
    "ionic conductivity (S/m): ref = cations, sel = anions, single atoms unless --ions\n"
    "lists the ions, one per line: ref|sel charge atom mass [atom mass ...]\n"
    "       mdanalysis --viscosity pressures.txt [--plateau-from ps] [--plateau-to ps]\n"
    "         [--from ps] [--to ps]\n"
    "shear viscosity (mPa s) by Green-Kubo; a line per time: ps nm^3 K and the pressures\n"
    "xx yy zz xy xz yz in bar.  A first line \"reduced\" is for Lennard-Jones units.\n"
    "       mdanalysis --thermal fluxes.txt [--plateau-from ps] [--plateau-to ps]\n"
    "         [--from ps] [--to ps]\n"
    "thermal conductivity (W/(m K)) by Green-Kubo; a line per time: ps nm^3 K and the heat\n"
    "flux of the whole box, x y z in kJ/mol nm/ps, not divided by the volume.\n"
    "       mdanalysis --rmsf atoms.txt --ref start.trr --traj file.trr|file.xtc\n"
    "         [--from ps] [--to ps]\n"
    "fluctuations (nm) after a fit on start.trr; molecules must be whole.\n"
    "atoms.txt has a line per atom: molecule residue mass fit(0|1) out(0|1).\n"
    "       mdanalysis --rmsd atoms.txt --ref start.trr --traj file.trr|file.xtc\n"
    "         [--ref-frame ps | --ref-average] [--from ps] [--to ps]\n"
    "RMSD (nm) per frame after a fit on the reference: the first frame of start.trr,\n"
    "the first frame at or after a time of the trajectory, or the average structure.\n"
    "       mdanalysis --hbonds sites.txt --traj file [--system run.mdsystem]\n"
    "         [--distance nm] [--angle degrees] [--pairs N] [--no-pbc]\n"
    "         [--from ps] [--to ps]\n"
    "hydrogen bonds: number per frame, correlation and lifetime, and the N most\n"
    "frequent pairs.  sites.txt: \"atoms N\", \"donor side atom hydrogen...\" and\n"
    "\"acceptor side atom\"; atoms from 0, side 1 or 2 for a group, 3 for both.\n");
}

int runHbonds(const std::string& list, const MdSource& traj, const HbondOptions& opt)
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

int runRdf(const std::string& list, const MdSource& traj, double bin, double rmax,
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

int runResidence(const std::string& list, const MdSource& traj, const ResidenceOptions& opt)
{
  MdGroups g;
  ResidenceResult r;
  std::string err;
  if (!readMdGroups(list, g, err) || !residenceTime(traj, g, opt, r, err)) return fail(err);
  printf("frames %d %.10g %.10g\ninterval %.10g\nmolecules %d\nshell %.6g\n", r.frames, r.from,
         r.to, r.dt, r.molecules, r.inShell);
  for (size_t i = 0; i < r.lag.size(); i++) printf("lag %.10g %.6g\n", r.lag[i], r.correlation[i]);
  if (r.state == ResidenceResult::Value)
    printf("residence value %.6g\nfit %.10g %.10g\ncoarse %d\nshort %d\n", r.residence, r.fitFrom,
           r.fitTo, r.coarse ? 1 : 0, r.shortRun ? 1 : 0);
  else printf("residence none 0\n");
  return 0;
}

bool readIons(const std::string& path, std::vector<ConductivityOptions::Ion>& ions, std::string& error)
{
  std::ifstream in(path.c_str());
  std::string line;
  if (!in) { error = "cannot read " + path; return false; }
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string key;
    ConductivityOptions::Ion io;
    int atom;
    double mass;
    if (!(ls >> key)) continue;
    if ((key != "ref" && key != "sel") || !(ls >> io.charge)) { error = path + ": cannot read the line \"" + line + "\""; return false; }
    io.kind = key == "sel";
    while (ls >> atom >> mass) { io.atoms.push_back(atom); io.mass.push_back(mass); }
    if (io.atoms.empty()) { error = path + ": an ion without atoms"; return false; }
    ions.push_back(io);
  }
  return true;
}

int runConductivity(const std::string& list, const MdSource& traj, const ConductivityOptions& opt)
{
  MdGroups g;
  ConductivityResult r;
  std::string err;
  if (!readMdGroups(list, g, err) || !ionConductivity(traj, g, opt, r, err)) return fail(err);
  printf("frames %d %.10g %.10g\ninterval %.10g\nvolume %.10g\nions %d %d\n", r.frames, r.from, r.to,
         r.dt, r.volume, r.ions[0], r.ions[1]);
  printf("diffusion %.9g %.9g\ntransference %.9g %.9g\nfit %.10g %.10g\n", r.diffusion[0], r.diffusion[1],
         r.transference[0], r.transference[1], r.fitFrom, r.fitTo);
  printf("nernst-einstein %.9g %.9g\ncollective %.9g %.9g\n", r.nernstEinstein, r.nernstEinsteinError,
         r.collective, r.collectiveError);
  for (size_t i = 0; i < r.lag.size(); i++)
    printf("msd %.10g %.9g %.9g %.9g\n", r.lag[i], r.msdIon[0][i], r.msdIon[1][i], r.msdCharge[i]);
  for (const std::string& w : r.warnings) printf("warning %s\n", w.c_str());
  return 0;
}

int runGreenKubo(const std::string& list, bool heat, const ViscosityOptions& opt)
{
  ViscosityResult r;
  std::string err;
  if (heat) {
    HeatFluxSeries s;
    if (!readHeatFluxSeries(list, s, err) || !thermalConductivity(s, opt, r, err)) return fail(err);
  } else {
    PressureSeries s;
    if (!readPressureSeries(list, s, err) || !shearViscosity(s, opt, r, err)) return fail(err);
  }
  printf("values %d %.10g %.10g\ninterval %.10g\nvolume %.10g\ntemperature %.10g\n", r.values, r.from, r.to,
         r.dt, r.volume, r.temperature);
  printf("green-kubo %.9g %.9g\neinstein %.9g\nplateau %.10g %.10g\ndecay %.9g\n", r.greenKubo, r.error,
         r.einstein, r.plateauFrom, r.plateauTo, r.decay);
  for (size_t i = 0; i < r.lag.size(); i++)
    printf("lag %.10g %.9g %.9g\n", r.lag[i], r.running[i], r.correlation[i]);
  for (const std::string& w : r.warnings) printf("warning %s\n", w.c_str());
  return 0;
}

int runProfile(const std::string& list, const MdSource& traj, int axis, int slices,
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

//  For analyses that code packs bring as scripts: they choose the atoms, this reads the file.
int runHeights(const std::string& list, const MdSource& traj, double from, double to, long most)
{
  std::vector<int> atoms;
  std::ifstream in(list.c_str());
  for (int n; in >> n; ) atoms.push_back(n);
  if (atoms.empty() || !in.eof()) return fail(list + " is not a list of atom numbers");
  MdTrajectoryReader rd;
  MdFrame fr;
  std::string err;
  if (!rd.open(traj, err)) return fail(err);
  long done = 0;
  while ((most <= 0 || done < most) && rd.next(fr, err)) {
    if (fr.time < from - 1e-6 || fr.time > to + 1e-6 || fr.x.empty()) continue;
    printf("frame %.10g %.6g %.6g %.6g\n", fr.time, fr.box[0][0], fr.box[1][1], fr.box[2][2]);
    for (size_t i = 0; i < atoms.size(); i++) {
      if (atoms[i] < 0 || atoms[i] >= fr.natoms)
        return fail("the trajectory has " + std::to_string(fr.natoms) + " atoms, fewer than the topology");
      printf(i ? " %.4f" : "%.4f", fr.x[3 * atoms[i] + 2] - fr.origin[2]);
    }
    printf("\n");
    done++;
  }
  if (!err.empty()) return fail(err);
  return done ? 0 : fail(traj.path + " has no frames in this time");
}

int runRmsd(const std::string& list, const std::string& ref, const std::string& traj,
            const RmsdOptions& opt)
{
  std::vector<RmsfAtom> atoms;
  RmsdResult r;
  std::string err;
  if (!readRmsfAtoms(list, atoms, err) || !rmsd(ref, traj, atoms, opt, r, err)) return fail(err);
  printf("frames %zu\nreference %.10g\njumps %d\n", r.time.size(), r.referenceTime, r.jumps);
  for (size_t i = 0; i < r.time.size(); i++) printf("rmsd %.10g %.9g\n", r.time[i], r.value[i]);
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

static int runWhole(const std::string& list, const MdSource& traj, bool gyrate,
                    bool firstOnly, const std::string& out, double from, double to)
{
  MdWholeAtoms atoms;
  std::string err;
  if (!readWholeAtoms(list, atoms, err)) return fail(err);
  if (!gyrate) {
    int frames = 0;
    if (!writeWhole(traj, atoms, firstOnly, out, frames, err)) return fail(err);
    printf("frames %d\n", frames);
    return 0;
  }
  GyrationResult r;
  if (!gyration(traj, atoms, from, to, r, err)) return fail(err);
  for (size_t i = 0; i < r.time.size(); i++)
    printf("rg %.10g %.7g %.7g %.7g %.7g\n", r.time[i], r.value[4 * i], r.value[4 * i + 1],
           r.value[4 * i + 2], r.value[4 * i + 3]);
  return 0;
}

static int runChains(const std::string& list, const MdSource& traj, double from, double to)
{
  MdWholeAtoms atoms;
  ChainResult r;
  std::string err;
  if (!readWholeAtoms(list, atoms, err) || !chainSizes(traj, atoms, from, to, r, err)) return fail(err);
  printf("chains %d %d\n", r.chains, r.single);
  for (size_t i = 0; i < r.time.size(); i++)
    printf("size %.10g %.7g %.7g %.7g %.7g\n", r.time[i], r.value[4 * i], r.value[4 * i + 1],
           r.value[4 * i + 2], r.value[4 * i + 3]);
  return 0;
}

static int runFrames(const std::string& traj)
{
  std::vector<double> t;
  std::string err;
  if (!frameTimes(traj, t, err)) return fail(err);
  for (size_t i = 0; i < t.size(); i++) printf("frame %zu %.10g\n", i, t[i]);
  return 0;
}

static int runEnergy(const std::string& path, const std::string& terms, double from, double to)
{
  std::vector<size_t> picks;
  std::istringstream in(terms);
  for (std::string t; std::getline(in, t, ','); ) {
    const long n = atol(t.c_str());
    if (n < 1) return fail("--terms needs the numbers of terms, from 1");
    picks.push_back((size_t)n - 1);
  }
  MdEnergies e;
  std::string err;
  if (!readEnergies(path, picks, from, to, e, err)) return fail(err);
  if (picks.empty())
    for (size_t i = 0; i < e.terms.size(); i++) printf("term %zu %s\n", i + 1, e.terms[i].name.c_str());
  for (size_t k = 0; k < picks.size(); k++) {
    const MdEnergyStats s = energyStats(e, k);
    char error[40] = "-";
    if (s.error >= 0) snprintf(error, sizeof error, "%.10g", s.error);
    printf("average %zu %.10g %s %.10g %.10g %lld %d %s\n", picks[k] + 1, s.average, error, s.rmsd,
           s.drift, (long long)s.points, s.exact ? 1 : 0, e.terms[picks[k]].unit.c_str());
  }
  for (const MdEnergyFrame& f : e.frames) {
    printf("e %.10g", f.time);
    for (double v : f.value) printf(" %.10g", v);
    printf("\n");
  }
  if (!e.note.empty()) printf("note: %s\n", e.note.c_str());
  return 0;
}

static int runGro(const std::string& names, const std::string& traj,
                  const std::vector<std::pair<int, std::string> >& picks)
{
  std::vector<GroAtom> atoms;
  std::string err;
  if (!readGroAtoms(names, atoms, err) || !writeGroFrames(traj, atoms, picks, err)) return fail(err);
  return 0;
}

static int run(int argc, char **argv)
{
  std::string wholeList, gyrateList, groNames;
  std::vector<std::pair<int, std::string> > picks;
  bool frames = false, firstOnly = false;
  std::string topPath, mdp, vel, traj, outPath, err;
  std::string rmsfList, ref, hbondList, eccemd, system, rdfList, profileList, heightsList, residenceList, axis = "z";
  std::string chainsList;
  double bin = 0.002, rmax = 0;
  int slices = 50;
  long maxFrames = 0;
  HbondOptions hb;
  ResidenceOptions res;
  RmsdOptions rd;
  std::string rmsdList, conductivityList, ionsPath;
  ConductivityOptions cond;
  std::string viscosityList, heatList, edr, terms;
  ViscosityOptions visc;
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
    else if (a == "--edr" && more) edr = argv[++i];
    else if (a == "--terms" && more) terms = argv[++i];
    else if (a == "--frames") frames = true;
    else if (a == "--first") firstOnly = true;
    else if (a == "--whole" && more) wholeList = argv[++i];
    else if (a == "--gyrate" && more) gyrateList = argv[++i];
    else if (a == "--gro" && more) groNames = argv[++i];
    else if (!groNames.empty() && isdigit((unsigned char)a[0]) && a.find(':') != std::string::npos)
      picks.push_back(std::make_pair(atoi(a.c_str()), a.substr(a.find(':') + 1)));
    else if (a == "--rmsf" && more) rmsfList = argv[++i];
    else if (a == "--rmsd" && more) rmsdList = argv[++i];
    else if (a == "--ref-frame" && more) { rd.reference = RmsdOptions::Frame; rd.frameTime = atof(argv[++i]); }
    else if (a == "--ref-average") rd.reference = RmsdOptions::Average;
    else if (a == "--hbonds" && more) hbondList = argv[++i];
    else if (a == "--eccemd" && more) eccemd = argv[++i];
    else if (a == "--system" && more) system = argv[++i];
    else if (a == "--residence" && more) residenceList = argv[++i];
    else if (a == "--viscosity" && more) viscosityList = argv[++i];
    else if (a == "--thermal" && more) heatList = argv[++i];
    else if (a == "--plateau-from" && more) visc.plateauFrom = atof(argv[++i]);
    else if (a == "--plateau-to" && more) visc.plateauTo = atof(argv[++i]);
    else if (a == "--conductivity" && more) conductivityList = argv[++i];
    else if (a == "--temperature" && more) cond.temperature = atof(argv[++i]);
    else if (a == "--ions" && more) ionsPath = argv[++i];
    else if (a == "--charge-ref" && more) cond.chargeRef = atof(argv[++i]);
    else if (a == "--charge-sel" && more) cond.chargeSel = atof(argv[++i]);
    else if (a == "--cutoff" && more) res.cutoff = atof(argv[++i]);
    else if (a == "--tstar" && more) res.tstar = atof(argv[++i]);
    else if (a == "--rdf" && more) rdfList = argv[++i];
    else if (a == "--profile" && more) profileList = argv[++i];
    else if (a == "--heights" && more) heightsList = argv[++i];
    else if (a == "--chains" && more) chainsList = argv[++i];
    else if (a == "--max-frames" && more) maxFrames = atol(argv[++i]);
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
  if (!edr.empty()) return runEnergy(edr, terms, from, to);
  MdSystem sys;
  const bool described = !system.empty();
  if (described && (traj.empty() || !readMdSystem(system, traj, sys, err)))
    return traj.empty() ? (usage(), 2) : fail(err);
  //  The lists of atoms number them by id; a described run gives its units.
  MdSource byId = described ? sys.source : MdSource(traj);
  byId.order.clear();
  if (frames || !groNames.empty() || !wholeList.empty() || !gyrateList.empty()) {
    if (traj.empty() || (!groNames.empty() && picks.empty()) || (!wholeList.empty() && outPath.empty())) { usage(); return 2; }
    if (frames) return runFrames(traj);
    if (!groNames.empty()) return runGro(groNames, traj, picks);
    const bool gyrate = !gyrateList.empty();
    return runWhole(gyrate ? gyrateList : wholeList, byId, gyrate, firstOnly, outPath, from, to);
  }
  if (!rmsdList.empty()) {
    if (traj.empty() || (ref.empty() && rd.reference != RmsdOptions::Frame)) { usage(); return 2; }
    rd.from = from;
    rd.to = to;
    return runRmsd(rmsdList, ref, traj, rd);
  }
  if (!rmsfList.empty()) {
    if (ref.empty() || traj.empty()) { usage(); return 2; }
    return runRmsf(rmsfList, ref, traj, from, to);
  }
  if (!hbondList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    hb.from = from;
    hb.to = to;
    return runHbonds(hbondList, byId, hb);
  }
  if (!residenceList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    MdSource source = described ? sys.source : MdSource(traj);
    source.order.clear();
    res.from = from;
    res.to = to;
    return runResidence(residenceList, source, res);
  }
  if (!viscosityList.empty() || !heatList.empty()) {
    visc.from = from;
    visc.to = to;
    return heatList.empty() ? runGreenKubo(viscosityList, false, visc) : runGreenKubo(heatList, true, visc);
  }
  if (!conductivityList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    MdSource source = described ? sys.source : MdSource(traj);
    source.order.clear();
    cond.from = from;
    cond.to = to;
    if (!ionsPath.empty() && !readIons(ionsPath, cond.ions, err)) return fail(err);
    return runConductivity(conductivityList, source, cond);
  }
  if (!chainsList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    MdSource source = described ? sys.source : MdSource(traj);
    source.order.clear();
    return runChains(chainsList, source, from, to);
  }
  if (!heightsList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    return runHeights(heightsList, described ? sys.source : MdSource(traj), from, to, maxFrames);
  }
  if (!rdfList.empty() || !profileList.empty()) {
    if (traj.empty()) { usage(); return 2; }
    MdSource source = described ? sys.source : MdSource(traj);
    source.order.clear();  // the groups number the atoms by id
    if (!rdfList.empty()) return runRdf(rdfList, source, bin, rmax, from, to);
    return runProfile(profileList, source, axis.empty() ? -1 : axis[0] - 'x', slices, from, to);
  }
  const bool ecce = !eccemd.empty();
  if (ecce && traj.empty()) { usage(); return 2; }
  if (!ecce && !described && (topPath.empty() || (vel.empty() && traj.empty()))) { usage(); return 2; }
  MdTopology top;
  bool noSpeeds = false;
  MdSource source = described ? sys.source : MdSource(traj);
  if (ecce || described) {
    double t = sys.refT;
    MdTrajectoryReader rd;
    MdFrame one;
    if (described) top = sys.top;
    else if (!readEcceMd(eccemd, traj, top, t, source.since, sys.reduced, err)) return fail(err);
    if (!rd.open(source, err)) return fail(err);
    if (rd.next(one, err) && !one.v.empty()) vel = traj;
    else noSpeeds = true;
    if (sys.reduced) { tref *= kReducedT; t *= kReducedT; }
    if (tref <= 0) tref = t;
    if (tref <= 0 && !noSpeeds) {
      tref = translationTemperature(source, top, err);
      if (!err.empty()) return fail(err);
      if (sys.reduced) printf("constant energy: Maxwell-Boltzmann at the mean temperature of the run, %.4g (reduced)\n", tref / kReducedT);
      else printf("constant energy: Maxwell-Boltzmann at the mean temperature of the run, %.1f K\n", tref);
    }
  } else if (!readTopology(topPath, top, err)) { fprintf(stderr, "mdanalysis: %s\n", err.c_str()); return 1; }
  if (tref <= 0 && !mdp.empty()) tref = mdpReferenceTemperature(mdp);

  std::string out;
  if (!vel.empty()) {
    std::vector<SpeedCurve> sp;
    if (tref <= 0) { fprintf(stderr, "mdanalysis: no reference temperature (--mdp or --tref)\n"); return 1; }
    if (!speedDistribution(described || ecce ? source : MdSource(vel), top, tref, 100, sp, err, ecce)) { fprintf(stderr, "mdanalysis: %s\n", err.c_str()); return 1; }
    for (const SpeedCurve& c : sp) {
      if (sys.reduced) {
        printf("speeds %-4s mass %.4g, T_ref %.4g: most probable %.4f, mean %.4f (MB %.4f), rms %.4f (MB %.4f) sigma/tau (reduced)\n",
               c.label.c_str(), c.mass, c.refT / kReducedT, mbMostProbable(c.mass, c.refT) / 1000, c.mean / 1000,
               mbMean(c.mass, c.refT) / 1000, c.rms / 1000, mbRms(c.mass, c.refT) / 1000);
        continue;
      }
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
  if (!traj.empty() && !displacement(source, top, lags, ms, err)) {
    //  The speeds of a short ecce-md run are worth having without the rest.
    if ((!ecce && !described) || out.empty()) return fail(err);
    printf("no displacements: %s\n", err.c_str());
  } else if (!traj.empty()) {
    for (const MsdCurve& c : ms) {
      DiffusionFit f = fitDiffusion(c.time, c.msd, fitFrom, fitTo);
      if (!f.ok) continue;
      if (sys.reduced) printf("msd %-6s %d molecules: D = %.4g sigma2/tau (reduced), fit %.4g-%.4g tau, %d points\n",
             c.label.c_str(), c.molecules, f.D, f.from, f.to, f.points);
      else printf("msd %-6s %d molecules: D = %.4g x 1e-5 cm2/s (%.4g nm2/ps), fit %.4g-%.4g ps, %d points\n",
             c.label.c_str(), c.molecules, toE5cm2s(f.D), f.D, f.from, f.to, f.points);
      const std::string warning = diffusionWarning(c, f, sys.reduced);
      if (!warning.empty()) printf("warning, %s: %s\n", c.label.c_str(), warning.c_str());
    }
    for (const std::string& r : encodeMsd(ms)) out += "ECCE-MDMSD " + r + "\n";
  }
  if (sys.reduced && !outPath.empty()) {
    //  The panels label their axes in m/s and nm2: reduced numbers have no place there.
    printf("%s not written: the run is in reduced units\n", outPath.c_str());
    return 0;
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

//  The note of a trajectory that ends inside a frame stands once, after the results.
int main(int argc, char **argv)
{
  const int rc = run(argc, argv);
  if (rc == 0 && !trajectoryCutNote().empty()) printf("note: %s\n", trajectoryCutNote().c_str());
  return rc;
}
