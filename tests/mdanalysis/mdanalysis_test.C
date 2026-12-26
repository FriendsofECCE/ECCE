// The speed distribution and MSD analyses against what they must give for
// synthetic data with a known answer: Maxwell-Boltzmann velocities (He and
// Ar of one run) and random walkers of known D, positions wrapped into the
// box and a dimer split across it.  The file reader is exercised on the
// .trr written here; tests/mdanalysis/gmx_oracle.py reads real .xtc files.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "util/MdAnalysis.H"
#include "util/MdConductivity.H"
#include "util/MdHbond.H"
#include "util/MdRmsf.H"
#include "util/MdTrajectory.H"

static int failures = 0;
static void check(bool ok, const char *what)
{
  printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static void putInt(FILE *f, int32_t v)
{
  const unsigned char b[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                              (unsigned char)(v >> 8), (unsigned char)v};
  fwrite(b, 1, 4, f);
}
static void putFloat(FILE *f, float v)
{
  uint32_t u;
  memcpy(&u, &v, 4);
  putInt(f, (int32_t)u);
}

static void writeTrrFrame(FILE *f, int natoms, int step, float t, const float box[3][3],
                          const std::vector<float>& x, const std::vector<float>& v)
{
  putInt(f, 1993); putInt(f, 13); putInt(f, 12);
  fwrite("GMX_trn_file", 1, 12, f);
  const int n3 = natoms * 3 * 4;
  const int sizes[10] = {0, 0, 36, 0, 0, 0, 0, x.empty() ? 0 : n3, v.empty() ? 0 : n3, 0};
  for (int i = 0; i < 10; i++) putInt(f, sizes[i]);
  putInt(f, natoms); putInt(f, step); putInt(f, 0);
  putFloat(f, t); putFloat(f, 0);
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) putFloat(f, box[i][j]);
  for (float c : x) putFloat(f, c);
  for (float c : v) putFloat(f, c);
}

static void writeTrrFrame(FILE *f, int natoms, int step, float t, float edge,
                          const std::vector<float>& x, const std::vector<float>& v)
{
  const float box[3][3] = {{edge, 0, 0}, {0, edge, 0}, {0, 0, edge}};
  writeTrrFrame(f, natoms, step, t, box, x, v);
}

static std::string writeFile(const std::string& name, const std::string& text)
{
  std::ofstream(name.c_str()) << text;
  return name;
}

//  A tumbling, drifting complex of two molecules in a 5 nm box: five heavy
//  rigid atoms to fit on, and three atoms with prescribed displacements, so
//  each RMSF is known exactly.  Molecule 2 is put back into the box when its
//  centre leaves it, as a trajectory of whole molecules has it.
static void testRmsf(const std::string& dir)
{
  const double L = 5.0;
  const double base[8][3] = {{0, 0, 0}, {0.4, 0, 0}, {0, 0.5, 0}, {0, 0, 0.3}, {0.3, 0.3, 0.2},
                             {0.6, 0.1, 0}, {0.7, 0.2, 0.1}, {0.8, 0.5, 0.4}};
  const double amp[3] = {0.05, 0.02, 0.11};
  std::vector<RmsfAtom> atoms(8);
  for (int i = 0; i < 8; i++) {
    atoms[i].molecule = i < 6 ? 0 : 1;
    atoms[i].residue = i < 5 ? 0 : i < 7 ? 1 : 2;
    atoms[i].mass = i == 5 ? 12.0 : i == 6 ? 1.0 : 16.0;
    atoms[i].fit = i < 5;
    atoms[i].out = i >= 5;
  }
  const std::string ref = dir + "/rmsf-ref.trr", trj = dir + "/rmsf.trr";
  int wrapped = 0;
  const int F = 120;
  for (int pass = 0; pass < 2; pass++) {
    FILE *f = fopen((pass ? trj : ref).c_str(), "wb");
    for (int fr = 0; fr < (pass ? F : 1); fr++) {
      //  Atom 5 moves +-a along x, 6 +-a along y, 7 on a circle of radius a.
      double p[8][3];
      memcpy(p, base, sizeof p);
      if (pass) {
        p[5][0] += fr % 2 ? amp[0] : -amp[0];
        p[6][1] += (fr / 2) % 2 ? amp[1] : -amp[1];
        p[7][0] += amp[2] * std::cos(2 * M_PI * fr / 6);
        p[7][2] += amp[2] * std::sin(2 * M_PI * fr / 6);
      }
      const double a = 0.13 * fr, b = 0.07 * fr;
      std::vector<double> q;
      for (int i = 0; i < 8; i++) {
        const double x = std::cos(a) * p[i][0] - std::sin(a) * p[i][1];
        const double y = std::sin(a) * p[i][0] + std::cos(a) * p[i][1];
        const double z = p[i][2];
        q.push_back(x + 2.5 + 0.09 * fr);
        q.push_back(std::cos(b) * y - std::sin(b) * z + 2.5 - 0.05 * fr);
        q.push_back(std::sin(b) * y + std::cos(b) * z + 2.5);
      }
      for (int m = 0; m < 2; m++) {
        const int from = m ? 6 : 0, to = m ? 8 : 6;
        for (int k = 0; k < 3; k++) {
          double c = 0;
          for (int i = from; i < to; i++) c += q[3 * i + k] / (to - from);
          const double n = std::floor(c / L);
          if (m && n != 0) wrapped++;
          for (int i = from; i < to; i++) q[3 * i + k] -= n * L;
        }
      }
      writeTrrFrame(f, 8, fr, (float)fr, (float)L, std::vector<float>(q.begin(), q.end()),
                    std::vector<float>());
    }
    fclose(f);
  }
  RmsfResult r;
  std::string err;
  const bool ok = rmsf(ref, trj, atoms, 1, -1, r, err);
  check(ok && r.frames == F && r.atom.size() == 3 && r.residue.size() == 2, "RMSF runs on 120 frames");
  if (!ok || r.atom.size() != 3 || r.residue.size() != 2) { printf("%s\n", err.c_str()); return; }
  check(wrapped > 0 && r.jumps > 0, "molecule 2 crossed the box edge and was followed");
  for (int i = 0; i < 3; i++) {
    const std::string what = "RMSF of atom " + std::to_string(i + 6) + ": " +
        std::to_string(r.atom[i]) + ", prescribed " + std::to_string(amp[i]) + " nm";
    check(std::fabs(r.atom[i] - amp[i]) < 2e-6, what.c_str());
  }
  const double res = std::sqrt((12 * amp[0] * amp[0] + 1 * amp[1] * amp[1]) / 13);
  check(std::fabs(r.residue[0] - res) < 2e-6 && std::fabs(r.residue[1] - amp[2]) < 2e-6,
        "RMSF per residue is the mass-weighted root mean square of its atoms");

  RmsfResult part;
  check(rmsf(ref, trj, atoms, 60, 119, part, err) && part.frames == 60 && part.from == 60 &&
        part.to == 119 && std::fabs(part.atom[0] - amp[0]) < 2e-6,
        "a time window that starts after the molecules crossed the box");
  for (int i = 2; i < 5; i++) atoms[i].fit = false;
  check(!rmsf(ref, trj, atoms, 1, -1, part, err) && err.find("three atoms") != std::string::npos,
        "a fit on two atoms is refused");
}

//  Three donors at the corner, edge and face of a triclinic box, every atom at
//  a random periodic image: bonds in all, 3 of 5 and 1 of 4 frames, with
//  prescribed distances and angles.
static void testHbondTable(const std::string& dir)
{
  const float box[3][3] = {{3.0f, 0, 0}, {1.0f, 2.8f, 0}, {-0.9f, 1.1f, 2.6f}};
  const double at[3][3] = {{0, 0, 0}, {1.5, 0, 0}, {0.5, 1.4, 0}};
  const int F = 40;
  HbondSites sites;
  sites.natoms = 9;
  for (int i = 0; i < 3; i++) {
    sites.donors.push_back({ 3 * i, HBOND_FIRST, { 3 * i + 1 } });
    sites.acceptors.push_back({ 3 * i + 2, HBOND_SECOND });
  }
  const std::string trj = dir + "/hbond-table.trr";
  std::mt19937 rng(11);
  FILE *f = fopen(trj.c_str(), "wb");
  for (int fr = 0; fr < F; fr++) {
    //  Pair 1 breaks by its distance, pair 2 by its angle.
    const double dist[3] = {0.30, fr % 5 < 3 ? 0.28 : 0.36, 0.33};
    const double angle[3] = {fr % 2 ? 10.0 : 20.0, 5, fr % 4 == 0 ? 25.0 : 31.0};
    std::vector<float> x;
    for (int i = 0; i < 3; i++) {
      const double a = angle[i] * M_PI / 180, t = 0.7 * fr;   // the bond turns in xy
      const double p[3][3] = {{0, 0, 0}, {0.1 * std::cos(t), 0.1 * std::sin(t), 0},
          {dist[i] * std::cos(a) * std::cos(t), dist[i] * std::cos(a) * std::sin(t),
           dist[i] * std::sin(a)}};
      for (int k = 0; k < 3; k++) {
        const int n[3] = {(int)(rng() % 3) - 1, (int)(rng() % 3) - 1, (int)(rng() % 3) - 1};
        for (int c = 0; c < 3; c++)
          x.push_back((float)(at[i][c] + p[k][c] + n[0] * box[0][c] + n[1] * box[1][c] +
                              n[2] * box[2][c]));
      }
    }
    writeTrrFrame(f, 9, fr, 2.0f * fr, box, x, std::vector<float>());
  }
  fclose(f);

  HbondOptions opt;
  HbondResult r;
  std::string err;
  bool ok = hydrogenBonds(trj, sites, opt, r, err);
  check(ok && r.pairs.size() == 3 && r.totalPairs == 3 && r.count.size() == (size_t)F,
        "hydrogen bonds in a triclinic box: three pairs");
  if (!ok || r.pairs.size() != 3) { printf("%s\n", err.c_str()); return; }
  bool counts = true;
  for (int fr = 0; fr < F; fr++) counts = counts && r.count[fr] == 1 + (fr % 5 < 3) + (fr % 4 == 0);
  check(counts, "the number of bonds in every frame");
  const int frames[3] = {40, 24, 10};
  const double dist[3] = {0.30, 0.28, 0.33}, angle[3] = {15, 5, 25};
  for (int i = 0; i < 3; i++) {
    const HbondPair& p = r.pairs[i];
    const std::string what = "pair " + std::to_string(i + 1) + ": " + std::to_string(p.frames) +
        " frames, " + std::to_string(p.distance) + " nm, " + std::to_string(p.angle) + " degrees";
    check(p.donor == 3 * i && p.hydrogen == 3 * i + 1 && p.acceptor == 3 * i + 2 &&
          p.frames == frames[i] && std::fabs(p.distance - dist[i]) < 1e-5 &&
          std::fabs(p.angle - angle[i]) < 1e-2, what.c_str());
  }

  opt.distance = 0.37;
  opt.angle = 32;
  ok = hydrogenBonds(trj, sites, opt, r, err);
  check(ok && r.pairs.size() == 3 && r.pairs[2].frames == F, "wider limits: every bond always there");
  check(ok && r.state == HbondResult::LONGER && std::fabs(r.lifetime - 40) < 1e-6 &&
        r.correlation.back() == 1, "a bond that never breaks: C = 1, longer than half the run");
  opt = HbondOptions();
  opt.from = 10;
  opt.to = 28;
  check(hydrogenBonds(trj, sites, opt, r, err) && r.count.size() == 10 && r.time[0] == 10 &&
        r.pairs[0].frames == 10, "a time window");
  opt = HbondOptions();
  opt.top = 1;
  check(hydrogenBonds(trj, sites, opt, r, err) && r.pairs.size() == 1 && r.totalPairs == 3 &&
        r.pairs[0].frames == F, "a table of one row gives the first and the total");
  opt = HbondOptions();
  opt.distance = 1.4;
  check(!hydrogenBonds(trj, sites, opt, r, err) && err.find("half the periodic box") != std::string::npos,
        "a distance over half the box is refused");

  //  Present in frames 0-2, absent in 3-4, and so on: broken bonds that form
  //  again count (intermittent), so C is 1 again after five frames.
  HbondSites one = sites;
  one.donors.assign(1, sites.donors[1]);
  opt = HbondOptions();
  check(hydrogenBonds(trj, one, opt, r, err) && r.correlation.size() == 21 &&
        std::fabs(r.correlation[1] - 2.0 / 3) < 1e-12 && r.correlation[5] == 1,
        "the correlation is the intermittent one");
  for (HbondAcceptor& a : one.acceptors) a.side = HBOND_FIRST;
  check(hydrogenBonds(trj, one, opt, r, err) && r.totalPairs == 0 && r.state == HbondResult::NONE,
        "no bonds within a group when two are asked for");
}

//  64 donors, each with five acceptors that take turns: a bond ends in any
//  frame with the same probability, so C(t) = exp(-t/tau).  The same acceptor
//  is back only after four others, which changes C(tau) by under 1 %.
static void testHbondLifetime(const std::string& dir)
{
  const double tau = 8, dt = 0.5;   // frames, ps
  const int F = 3000, SITES = 64;
  HbondSites sites;
  sites.natoms = 7 * SITES;
  for (int i = 0; i < SITES; i++) {
    sites.donors.push_back({ 7 * i, 3, { 7 * i + 1 } });
    for (int k = 0; k < 5; k++) sites.acceptors.push_back({ 7 * i + 2 + k, 3 });
  }
  const std::string trj = dir + "/hbond-life.trr";
  std::mt19937 rng(23);
  std::uniform_real_distribution<double> uniform(0, 1);
  std::vector<int> bound(SITES, 0);
  FILE *f = fopen(trj.c_str(), "wb");
  for (int fr = 0; fr < F; fr++) {
    std::vector<float> x;
    for (int i = 0; i < SITES; i++) {
      if (uniform(rng) > std::exp(-1 / tau)) bound[i] = (bound[i] + 1) % 5;
      for (int k = 0; k < 7; k++) {
        const double off = k == 0 ? 0 : k == 1 ? 0.1 : k - 2 == bound[i] ? 0.3 : -0.7;
        x.push_back((float)(1.5 * (i % 4) + off));
        x.push_back((float)(1.5 * (i / 4 % 4)));
        x.push_back((float)(1.5 * (i / 16)));
      }
    }
    writeTrrFrame(f, 7 * SITES, fr, (float)(fr * dt), 6.0f, x, std::vector<float>());
  }
  fclose(f);

  HbondOptions opt;
  opt.top = 10;
  HbondResult r, small;
  std::string err;
  const bool ok = hydrogenBonds(trj, sites, opt, r, err);
  std::string what = "lifetime " + std::to_string(r.lifetime) + " ps, prescribed " +
                     std::to_string(tau * dt) + " (5 %)";
  check(ok && r.state == HbondResult::VALUE && std::fabs(r.lifetime / (tau * dt) - 1) < 0.05,
        what.c_str());
  bool full = ok && r.count.size() == (size_t)F;
  for (int n : r.count) full = full && n == SITES;
  check(full && r.totalPairs == 5 * SITES && r.passes == 1, "one bond per donor, 320 pairs");

  //  Small limits: several passes and a share of the hydrogens.
  opt.maxPairs = 50;
  opt.maxSamples = 60000;
  bool same = hydrogenBonds(trj, sites, opt, small, err) && small.pairs.size() == r.pairs.size() &&
              small.totalPairs == r.totalPairs && small.count == r.count;
  for (size_t i = 0; same && i < r.pairs.size(); i++)
    same = small.pairs[i].donor == r.pairs[i].donor && small.pairs[i].acceptor == r.pairs[i].acceptor &&
           small.pairs[i].frames == r.pairs[i].frames && small.pairs[i].distance == r.pairs[i].distance;
  what = "limited memory, " + std::to_string(small.passes) + " passes: the same table";
  check(same && small.passes > 1, what.c_str());
  what = "lifetime over one in " + std::to_string(small.stride) + " hydrogens: " +
         std::to_string(small.lifetime) + " ps (12 %)";
  check(small.stride > 1 && std::fabs(small.lifetime / (tau * dt) - 1) < 0.12, what.c_str());
}

//  Files cut inside a frame, as a run killed hard or a full disk leaves them.
static std::vector<char> slurp(const std::string& path)
{
  std::ifstream in(path, std::ios::binary);
  return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static int32_t be32(const std::vector<char>& d, size_t o)
{
  uint32_t u = 0;
  for (int i = 0; i < 4; i++) u = u << 8 | (unsigned char)d[o + i];
  return (int32_t)u;
}

//  Frames read, the error and the note for a file with these bytes.
static int readCut(const std::string& path, const std::vector<char>& d, size_t len,
                   std::string& error, std::string& note, long flip = -1)
{
  std::vector<char> c(d.begin(), d.begin() + len);
  if (flip >= 0) c[flip] ^= 0x55;
  std::ofstream(path, std::ios::binary).write(c.data(), c.size());
  MdTrajectoryReader rd;
  MdFrame fr;
  int n = 0;
  error.clear();
  clearTrajectoryCutNote();
  MdSource src(path);
  if (!rd.open(src, error)) return -1;
  while (rd.next(fr, error)) n++;
  note = trajectoryCutNote();
  return n;
}

static void testCutFiles(const std::string& dir, const std::string& xtcFixture)
{
  const std::string path = dir + "/cut.tmp";
  //  .xtc: the stored file repeated 3 times, so that there are several frames.
  std::vector<char> xtc = slurp(xtcFixture), all;
  std::vector<size_t> xo;  // frame starts
  {
    std::vector<char> one = xtc;
    xtc.clear();
    for (int k = 0; k < 3; k++) xtc.insert(xtc.end(), one.begin(), one.end());
    for (size_t o = 0; o < xtc.size();) {
      xo.push_back(o);
      const int na = be32(xtc, o + 4);
      o += na <= 9 ? 56 + na * 12 : 92 + (size_t)(be32(xtc, o + 88) + 3) / 4 * 4;
    }
    xo.push_back(xtc.size());
  }
  //  .trr
  std::vector<char> trr;
  std::vector<size_t> to;
  {
    const std::string tp = dir + "/cutsrc.trr";
    FILE *f = fopen(tp.c_str(), "wb");
    for (int fr = 0; fr < 4; fr++) {
      std::vector<float> x(30, 1.0f + fr), v(30, 0.5f);
      to.push_back(ftell(f));
      writeTrrFrame(f, 10, fr, (float)fr, 3.0f, x, v);
    }
    to.push_back(ftell(f));
    fclose(f);
    trr = slurp(tp);
    remove(tp.c_str());
  }
  const char *kind[2] = {".xtc", ".trr"};
  for (int t = 0; t < 2; t++) {
    const std::vector<char>& d = t ? trr : xtc;
    const std::vector<size_t>& o = t ? to : xo;
    const size_t nf = o.size() - 1;
    std::string error, note, what;
    int n = readCut(path, d, d.size(), error, note);
    check(n == (int)nf && error.empty() && note.empty(), (std::string(kind[t]) + " whole file: all frames, no note").c_str());
    const size_t last = o[nf - 1], len = d.size() - last;
    //  Inside the last frame: magic, header, the middle and one byte short.
    for (size_t cut : {size_t(2), size_t(10), size_t(30), len / 2, len - 1}) {
      n = readCut(path, d, last + cut, error, note);
      what = std::string(kind[t]) + " cut " + std::to_string(cut) + " bytes into the last frame: " +
             std::to_string(nf - 1) + " frames, no error, a note";
      check(n == (int)nf - 1 && error.empty() &&
            note == "The trajectory ends inside a frame; the " + std::to_string(nf - 1) +
                    " whole frames before it are used.", what.c_str());
    }
    //  A cut exactly between frames is a clean end.
    n = readCut(path, d, last, error, note);
    check(n == (int)nf - 1 && error.empty() && note.empty(), (std::string(kind[t]) + " cut between frames: no note").c_str());
    //  Inside the first frame: an error.
    for (size_t cut : {size_t(2), size_t(30), o[1] / 2, o[1] - 1}) {
      n = readCut(path, d, cut, error, note);
      what = std::string(kind[t]) + " cut " + std::to_string(cut) + " bytes into the first frame: an error";
      check(n <= 0 && !error.empty(), what.c_str());
    }
    //  A wrong byte in the magic number of a middle frame, with data after it.
    n = readCut(path, d, d.size(), error, note, (long)o[1] + 1);
    check(n == 1 && !error.empty(), (std::string(kind[t]) + " wrong magic in the middle: an error").c_str());
  }
  remove(path.c_str());
}

//  Cations of two charges: the Nernst-Einstein sum is of q^2 D over the ions.  A
//  +1 ion and a +2 ion twice as fast (D four times as large) against an anion at
//  rest give 1*1 + 4*4 = 17 times the conductivity of the +1 ion alone.
static void testConductivityCharges(const std::string &dir)
{
  const std::string path = dir + "/mdtest_ions.gro";
  {
    std::ofstream f(path.c_str());
    for (int i = 0; i < 40; i++) {
      char b[200];
      snprintf(b, sizeof b, "ions t= %d.0\n3\n    1NA      NA    1%8.3f%8.3f%8.3f\n    2CA      CA    2%8.3f%8.3f%8.3f\n"
               "    3CL      CL    3%8.3f%8.3f%8.3f\n   5.00000   5.00000   5.00000\n",
               i, 1 + 0.01 * i, 1., 1., 1., 2 + 0.02 * i, 2., 3., 3., 3.);
      f << b;
    }
  }
  MdSource src(path);
  MdGroups g;
  g.natoms = 3;
  g.ref = {0, 1};
  g.sel = {2};
  auto run = [&](std::vector<ConductivityOptions::Ion> ions) {
    ConductivityOptions opt;
    opt.temperature = 300;
    opt.ions = ions;
    opt.ions.push_back({1, -1, {2}, {1}});
    ConductivityResult r;
    std::string err;
    const bool done = ionConductivity(src, g, opt, r, err);
    check(done, ("conductivity of the ions " + err).c_str());
    return r;
  };
  const ConductivityOptions::Ion na = {0, 1, {0}, {1}}, ca = {0, 2, {1}, {1}};
  const double one = run({na}).nernstEinstein, two = run({ca}).nernstEinstein;
  const ConductivityResult both = run({na, ca});
  check(one > 0 && std::fabs(two / one - 16) < 1e-3, "a +2 ion twice as fast conducts 16 times as much");
  check(std::fabs(both.nernstEinstein / one - 17) < 1e-3, "and both together 17 times as much");
  check(std::fabs(both.transference[0] - 1) < 1e-9, "the cations carry it all");
}

//  Chains longer than the box that stretch and shrink about a centre moving at
//  constant speed: MSD(t) = (v t)^2.  A chain folded to the nearest images of
//  its first atom has a centre that jumps.
static void testLongChains(const std::string &dir)
{
  const int chains = 3, atoms = 40, frames = 60;
  const double L = 4.0, v[3] = {0.02, -0.03, 0.01};
  MdTopology top;
  std::string err, text = "[ moleculetype ]\nPOL 3\n[ atoms ]\n";
  for (int a = 1; a <= atoms; a++)
    text += std::to_string(a) + " C 1 POL C " + std::to_string(a) + " 0 14.0\n";
  check(readTopology(writeFile(dir + "/chain.top", text + "[ molecules ]\nPOL 3\n"), top, err),
        "long chains: topology reads");
  const std::string trr = dir + "/chain.trr";
  FILE *f = fopen(trr.c_str(), "wb");
  for (int t = 0; t < frames; t++) {
    std::vector<float> x;
    const double gap = 0.12 + 0.03 * std::sin(0.7 * t);
    for (int c = 0; c < chains; c++)
      for (int a = 0; a < atoms; a++)
        for (int k = 0; k < 3; k++) {
          const double r = 1.1 * c + v[k] * t + (k == c ? gap * (a - 0.5 * (atoms - 1)) : 0);
          x.push_back((float)(r - L * std::floor(r / L)));
        }
    writeTrrFrame(f, chains * atoms, t, (float)t, (float)L, x, std::vector<float>());
  }
  fclose(f);
  std::vector<MsdCurve> ms;
  bool right = displacement(trr, top, 20, ms, err) && ms.size() == 1 && !ms[0].msd.empty();
  const double v2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  for (size_t i = 0; right && i < ms[0].msd.size(); i++)
    right = std::fabs(ms[0].msd[i] - v2 * ms[0].time[i] * ms[0].time[i]) < 1e-4;
  check(right, "long chains: the displacement of a chain longer than the box");

  //  Carbons first, then one hydrogen each: from the last carbon to the first
  //  hydrogen is a chain's length, which only the bonds can bridge.
  const int heavy = 20;
  text = "[ moleculetype ]\nCH 3\n[ atoms ]\n";
  for (int a = 1; a <= 2 * heavy; a++)
    text += std::to_string(a) + (a > heavy ? " H 1 CH H " : " C 1 CH C ") + std::to_string(a) +
            (a > heavy ? " 0 1.0\n" : " 0 12.0\n");
  text += "[ bonds ]\n";
  for (int a = 1; a <= heavy; a++) {
    if (a < heavy) text += std::to_string(a) + " " + std::to_string(a + 1) + " 1\n";
    text += std::to_string(a) + " " + std::to_string(a + heavy) + " 1\n";
  }
  text += "1 " + std::to_string(heavy) + " 6 2.3 100\n";   // a restraint is no bond
  MdTopology ch;
  check(readTopology(writeFile(dir + "/ch.top", text + "[ molecules ]\nCH 3\n"), ch, err) &&
        ch.types.size() == 1 && ch.types[0].bonds.size() == 2 * heavy - 1 &&
        ch.types[0].walk().size() == 2 * heavy - 1, "heavy atoms first: topology reads with its bonds");
  const std::string chTrr = dir + "/ch.trr";
  f = fopen(chTrr.c_str(), "wb");
  for (int t = 0; t < frames; t++) {
    std::vector<float> x;
    //  The chain's length passes half the box and back.
    const double gap = 0.115 + 0.03 * std::sin(0.7 * t);
    for (int c = 0; c < chains; c++)
      for (int a = 0; a < 2 * heavy; a++)
        for (int k = 0; k < 3; k++) {
          const double r = 1.1 * c + v[k] * t + (k == c ? gap * (a % heavy - 0.5 * (heavy - 1)) : 0) +
                           (a >= heavy && k == (c + 1) % 3 ? 0.1 : 0);
          x.push_back((float)(r - L * std::floor(r / L)));
        }
    writeTrrFrame(f, chains * 2 * heavy, t, (float)t, (float)L, x, std::vector<float>());
  }
  fclose(f);
  ms.clear();
  right = displacement(chTrr, ch, 20, ms, err) && ms.size() == 1 && !ms[0].msd.empty();
  for (size_t i = 0; right && i < ms[0].msd.size(); i++)
    right = std::fabs(ms[0].msd[i] - v2 * ms[0].time[i] * ms[0].time[i]) < 1e-4;
  check(right, "long chains: heavy atoms first, hydrogens last");
}

int main(int argc, char **argv)
{
  const std::string dir = argc > 1 ? argv[1] : ".";
  std::mt19937 rng(7);
  std::normal_distribution<double> gauss(0, 1);

  // ---- speeds: 3000 He and 3000 Ar at 300 K, 20 frames
  const double T = 300, kB = 0.0083144626;  // kJ/mol/K; nm/ps with u
  const int nHe = 3000, nAr = 3000, N = nHe + nAr;
  const std::string top = writeFile(dir + "/mb.top",
      "[ atomtypes ]\nHE 2 4.0026 0 A 0.25 0.08\nAR 18 39.948 0 A 0.34 0.99\n"
      "[ moleculetype ]\nHE 1\n[ atoms ]\n1 HE 1 HE HE 1 0 4.0026\n"
      "[ moleculetype ]\nAR 1\n[ atoms ]\n1 AR 1 AR AR 1 0 39.948\n"
      "[ molecules ]\nHE 3000\nAR 3000\n");
  const std::string trr = dir + "/mb.trr";
  {
    FILE *f = fopen(trr.c_str(), "wb");
    for (int fr = 0; fr < 20; fr++) {
      std::vector<float> x(N * 3, 1.0f), v(N * 3);
      for (int i = 0; i < N; i++) {
        const double m = i < nHe ? 4.0026 : 39.948;
        const double s = std::sqrt(kB * T / m);
        for (int k = 0; k < 3; k++) v[3 * i + k] = (float)(s * gauss(rng));
      }
      writeTrrFrame(f, N, fr * 500, (float)fr, 5.0f, x, v);
    }
    fclose(f);
  }
  MdTopology t;
  std::string err;
  check(readTopology(top, t, err), "topology reads");
  check(t.atomCount() == N && t.types.size() == 2, "topology: two types, 6000 atoms");
  std::vector<SpeedCurve> sp;
  check(speedDistribution(trr, t, T, 100, sp, err) && sp.size() == 2, "speed curves for He and Ar");
  if (sp.size() == 2) {
    check(sp[0].label == "He" && sp[1].label == "Ar", "labelled by element");
    double worst = 0, peak = 0;
    for (const SpeedCurve& c : sp) {
      const double w = c.vmax / c.density.size();
      peak = 0;
      for (size_t b = 0; b < c.density.size(); b++)
        peak = std::max(peak, mbDensity((b + 0.5) * w, c.mass, T));
      for (size_t b = 0; b < c.density.size(); b++)
        worst = std::max(worst, std::fabs(c.density[b] - mbDensity((b + 0.5) * w, c.mass, T)) / peak);
    }
    check(worst < 0.08, "histogram follows the Maxwell-Boltzmann curve (max deviation < 8% of the peak)");
    check(std::fabs(sp[0].mean / mbMean(sp[0].mass, T) - 1) < 0.01 &&
          std::fabs(sp[1].rms / mbRms(sp[1].mass, T) - 1) < 0.01, "mean and rms speed within 1% of theory");
    check(std::fabs(sp[0].mean / sp[1].mean / std::sqrt(39.948 / 4.0026) - 1) < 0.015,
          "He/Ar speed ratio is sqrt(m_Ar/m_He)");
    double integral = 0;
    for (double d : sp[1].density) integral += d * sp[1].vmax / sp[1].density.size();
    check(std::fabs(integral - 1) < 0.002, "density is normalised");
  }

  // ---- MSD: walkers with D = 0.005 nm^2/ps, wrapped into a 3 nm box;
  // type A single atoms, type DIM two atoms 0.2 nm apart wrapped separately
  const double D = 0.005, dt = 1.0, L = 3.0;
  const int nA = 300, nD = 300, F = 1200;
  const std::string top2 = writeFile(dir + "/rw.top",
      "[ moleculetype ]\nA 1\n[ atoms ]\n1 X 1 A X 1 0 10.0\n"
      "[ moleculetype ]\nDIM 1\n[ atoms ]\n1 X 1 DIM X1 1 0 10.0\n2 X 1 DIM X2 1 0 10.0\n"
      "[ molecules ]\nA 300\nDIM 300\n");
  MdTopology t2;
  check(readTopology(top2, t2, err), "random-walk topology reads");
  std::vector<double> cx(nA + nD, 0.0), cy(nA + nD, 0.0), cz(nA + nD, 0.0);
  for (int i = 0; i < nA + nD; i++) { cx[i] = L * (rng() % 1000) / 1000.0; cy[i] = L * (rng() % 1000) / 1000.0; cz[i] = L * (rng() % 1000) / 1000.0; }
  const std::string trr2 = dir + "/rw.trr";
  {
    FILE *f = fopen(trr2.c_str(), "wb");
    const double sd = std::sqrt(2 * D * dt);
    for (int fr = 0; fr < F; fr++) {
      std::vector<float> x;
      for (int i = 0; i < nA + nD; i++) {
        cx[i] += sd * gauss(rng); cy[i] += sd * gauss(rng); cz[i] += sd * gauss(rng);
        const int atoms = i < nA ? 1 : 2;
        for (int a = 0; a < atoms; a++) {
          const double off = 0.2 * a;
          x.push_back((float)(cx[i] + off - L * std::floor((cx[i] + off) / L)));
          x.push_back((float)(cy[i] - L * std::floor(cy[i] / L)));
          x.push_back((float)(cz[i] - L * std::floor(cz[i] / L)));
        }
      }
      writeTrrFrame(f, (int)x.size() / 3, fr, (float)(fr * dt), (float)L, x, std::vector<float>());
      if (fr == 0) check(true, "wrote positions");
    }
    fclose(f);
  }
  std::vector<MsdCurve> ms;
  check(displacement(trr2, t2, 40, ms, err) && ms.size() == 2, "msd for both molecule types");
  for (const MsdCurve& c : ms) {
    DiffusionFit fit = fitDiffusion(c.time, c.msd, 0, 0);
    const std::string what = "D of " + c.label + " within 10% of the walkers' D (" +
                             std::to_string(fit.D) + " vs 0.005 nm2/ps)";
    check(fit.ok && std::fabs(fit.D / D - 1) < 0.10, what.c_str());
  }
  if (ms.size() == 2) {
    // short lags: MSD(t) = 6 D t
    check(std::fabs(ms[0].msd[0] / (6 * D * ms[0].time[0]) - 1) < 0.1, "first lag follows 6 D t");
    std::vector<MsdCurve> back;
    check(decodeMsd(encodeMsd(ms), back) && back.size() == 2 &&
          back[0].time.size() == ms[0].time.size() &&
          std::fabs(back[0].msd.back() / ms[0].msd.back() - 1) < 1e-5, "MSD records round-trip");
  }
  std::vector<SpeedCurve> sb;
  check(decodeSpeed(encodeSpeed(sp), sb) && sb.size() == sp.size() &&
        sb[0].density.size() == sp[0].density.size(), "speed records round-trip");
  DiffusionFit line = fitDiffusion({0, 1, 2, 3, 4}, {0, 6, 12, 18, 24}, 0, 4);
  check(line.ok && std::fabs(line.D - 1) < 1e-12, "fit of an exact line: D = slope/6");
  testRmsf(dir);
  testConductivityCharges(dir);
  testLongChains(dir);
  testHbondTable(dir);
  testHbondLifetime(dir);
  testCutFiles(dir, argc > 2 ? argv[2] : "");
  return failures ? 1 : 0;
}
