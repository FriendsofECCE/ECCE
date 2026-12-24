// Solvent placement (#1118): counts, no clash below the cut-off, water
// density near 1 g/cm3.  Usage: solvate_test <ECCE source dir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "tdat/Solvate.H"
#include "tdat/TPerTab.H"

using namespace solvate;
using std::string;
using std::vector;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; \
  fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
  fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)

static void cube(Cell c, double a) {
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) c[i][j] = i == j ? a : 0.0;
}

// Smallest d/(r1+r2) by minimum image between atoms of different molecules
// (solvent-solvent) and between solvent and solute.
static void closest(const vector<string>& us, const vector<Vec>& ux,
                    const Result& res, int molSize, const Cell cell,
                    double& solv, double& solu) {
  TPerTab tpt;
  solv = solu = 1.0e9;
  auto r = [&](const string& s) { return tpt.vwr(tpt.atomicNumber(s)); };
  auto mic = [&](const Vec& a, const Vec& b) {
    // orthorhombic cells only in this test
    double s = 0;
    for (int k = 0; k < 3; ++k) {
      double d = a[k] - b[k];
      d -= cell[k][k] * std::round(d / cell[k][k]);
      s += d * d;
    }
    return std::sqrt(s);
  };
  for (size_t i = 0; i < res.xyz.size(); ++i) {
    for (size_t j = i + 1; j < res.xyz.size(); ++j) {
      if ((int)(i / molSize) == (int)(j / molSize)) continue;
      double q = mic(res.xyz[i], res.xyz[j]) / (r(res.symbols[i]) + r(res.symbols[j]));
      if (q < solv) solv = q;
    }
    for (size_t j = 0; j < ux.size(); ++j) {
      double q = mic(res.xyz[i], ux[j]) / (r(res.symbols[i]) + r(us[j]));
      if (q < solu) solu = q;
    }
  }
}

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: solvate_test SRCDIR\n"); return 2; }
  const string dir = string(argv[1]) + "/data/client/solvents";
  vector<string> names = solventNames(dir);
  CHECK(names.size() >= 2, "solvent boxes found: %d", (int)names.size());

  SolventBox w;
  string err;
  CHECK(readSolventBox(dir + "/water216.xyz", w, &err), "%s", err.c_str());
  CHECK(w.molSize == 3 && w.molecules() == 216 && isWater(w),
        "water216: %d molecules of %d", w.molecules(), w.molSize);
  Options opt;

  // 1. Two template edges per side: every copy fits, 8 x 216 molecules.
  {
    Cell c;
    cube(c, 2.0 * w.edge[0]);
    Result res;
    CHECK(fill({}, {}, c, w, opt, res, &err), "%s", err.c_str());
    CHECK(res.molecules == 8 * 216, "whole multiple: %d molecules", res.molecules);
    double rho = density(res.symbols, c);
    printf("whole multiple: %d molecules, density %.4f g/cm3\n", res.molecules, rho);
    CHECK(std::fabs(rho - 1.0) < 0.03, "density %.4f", rho);
  }

  // 2. A box that is no multiple of the template: the seam is cleaned.
  {
    Cell c;
    cube(c, 25.0);
    Result res;
    CHECK(fill({}, {}, c, w, opt, res, &err), "%s", err.c_str());
    double rho = density(res.symbols, c), solv, solu;
    closest({}, {}, res, 3, c, solv, solu);
    printf("25 A cube: %d molecules, density %.4f g/cm3, closest solvent pair %.3f x (r1+r2)\n",
           res.molecules, rho, solv);
    CHECK(rho > 0.90 && rho < 1.05, "density %.4f", rho);
    CHECK(solv >= opt.solventScale - 1.0e-9, "solvent clash %.3f", solv);
  }

  // 3. Around a solute with a margin: no solvent inside the cut-off.
  {
    vector<string> us = {"C", "H", "H", "H", "Cl"};
    vector<Vec> ux = {{{0, 0, 0}}, {{0.63, 0.63, 0.63}}, {{-0.63, -0.63, 0.63}},
                      {{-0.63, 0.63, -0.63}}, {{1.03, -1.03, -1.03}}};
    Cell c;
    Vec shift;
    marginCell(ux, 8.0, c, shift);
    for (Vec& p : ux)
      for (int k = 0; k < 3; ++k) p[k] += shift[k];
    Result res;
    CHECK(fill(us, ux, c, w, opt, res, &err), "%s", err.c_str());
    double solv, solu;
    closest(us, ux, res, 3, c, solv, solu);
    vector<string> all = us;
    all.insert(all.end(), res.symbols.begin(), res.symbols.end());
    printf("CH3Cl, 8 A margin: cell %.2f %.2f %.2f, %d molecules, closest to solute %.3f x (r1+r2), density %.4f\n",
           c[0][0], c[1][1], c[2][2], res.molecules, solu, density(all, c));
    CHECK(res.molecules > 50, "molecules %d", res.molecules);
    CHECK(solu >= opt.scale - 1.0e-9, "solute clash %.3f", solu);
    CHECK((int)res.xyz.size() == 3 * res.molecules, "atoms %d", (int)res.xyz.size());
  }

  // 4. Limits are refused, not filled.
  {
    Cell c;
    cube(c, 60.0);
    Options small = opt;
    small.maxAtoms = 1000;
    Result res;
    CHECK(!fill({}, {}, c, w, small, res, &err), "maxAtoms not enforced");
    Cell flat;
    cube(flat, 10.0);
    flat[2][2] = 0.0;
    CHECK(!fill({}, {}, flat, w, opt, res, &err), "flat cell accepted");
  }

  // 5. A solvent box of the user's own, read from any path.
  {
    const string f = "solvate_custom_test.xyz";
    FILE *o = fopen(f.c_str(), "w");
    fprintf(o, "27 1\n12.0 12.0 12.0\n");
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k)
      fprintf(o, "Ar %.2f %.2f %.2f\n", 2.0 + 4.0*i, 2.0 + 4.0*j, 2.0 + 4.0*k);
    fclose(o);
    SolventBox a;
    CHECK(readSolventBox(f, a, &err) && a.name == "solvate_custom_test" &&
          a.molecules() == 27 && a.symbols[0] == "Ar", "custom box: %s", err.c_str());
    Cell c;
    cube(c, 24.0);
    Result res;
    CHECK(fill({}, {}, c, a, opt, res, &err) && res.molecules == 8 * 27,
          "custom box fills %d molecules", res.molecules);
    remove(f.c_str());
    CHECK(!readSolventBox("/nonexistent/none.xyz", a, &err) && !err.empty(),
          "a missing file is not reported");
  }

  // 6. 4- and 5-site water: sites at the model's distances, never atoms.
  for (int sites = 1; sites <= 2; ++sites) {
    SolventBox t;
    const string f = dir + (sites == 1 ? "/tip4p216.xyz" : "/tip5p216.xyz");
    CHECK(readSolventBox(f, t, &err), "%s", err.c_str());
    CHECK(t.molSize == 3 + sites && t.realAtoms() == 3 && isWater(t) &&
          t.molecules() == 216, "site box: %d per molecule", t.molSize);
    double worst = 0.0;
    for (int m = 0; m < t.molecules(); ++m) {
      const Vec& o = t.xyz[m * t.molSize];
      for (int s = 3; s < t.molSize; ++s) {
        const Vec& p = t.xyz[m * t.molSize + s];
        const double d = std::sqrt((p[0]-o[0])*(p[0]-o[0]) + (p[1]-o[1])*(p[1]-o[1]) +
                                   (p[2]-o[2])*(p[2]-o[2]));
        worst = std::max(worst, std::fabs(d - (sites == 1 ? 0.15 : 0.70)));
      }
    }
    CHECK(worst < 1.0e-4, "site distance off by %.5f", worst);
    Cell c;
    cube(c, 2 * t.edge[0]);
    Result res;
    CHECK(fill({}, {}, c, t, opt, res, &err) && res.molecules == 8 * 216, "%s", err.c_str());
    int real = 0;
    for (size_t i = 0; i < res.xyz.size(); ++i) {
      CHECK(res.virt[i] == (res.types[i] == "MW" || res.types[i] == "LP"), "flag %zu", i);
      if (!res.virt[i]) { ++real; CHECK(res.symbols[i] != "X", "site as element"); }
    }
    CHECK(real == 3 * res.molecules, "real atoms %d", real);
    const double rho = density(res.symbols, c);
    CHECK(std::fabs(rho - 1.0) < 0.03, "density with sites %.4f", rho);
  }

  // A thin, skewed cell: the nearest image is not the one that rounded
  // fractional differences give.  Every distance against 125 images.
  {
    const Cell c = {{10, 0, 0}, {9, 3, 0}, {0, 0, 10}};
    TPerTab tpt;
    SolventBox one;                     // a carbon atom, for the insertion
    one.symbols = {"C"}; one.types = {"C"}; one.virt = {false};
    one.xyz = {{{0, 0, 0}}};
    one.molSize = 1;
    one.edge[0] = one.edge[1] = one.edge[2] = 5;
    Options full = opt;
    full.scale = full.solventScale = 1.0;
    const vector<string> us = {"C"};
    const vector<Vec> ux = {{{0.0588135*10 + 0.1028446*9, 0.1028446*3, 7.151894}}};
    auto overlap = [&](const Result& r, const Vec& u, int size) {
      double worst = 1.0e9;
      auto look = [&](const Vec& a, const string& sa, const Vec& b, const string& sb) {
        for (int i = -2; i <= 2; ++i) for (int j = -2; j <= 2; ++j) for (int l = -2; l <= 2; ++l) {
          double s = 0;
          for (int k = 0; k < 3; ++k) {
            const double d = a[k] - b[k] + i*c[0][k] + j*c[1][k] + l*c[2][k];
            s += d * d;
          }
          worst = std::min(worst, std::sqrt(s) / (tpt.vwr(tpt.atomicNumber(sa)) + tpt.vwr(tpt.atomicNumber(sb))));
        }
      };
      for (size_t i = 0; i < r.xyz.size(); ++i) {
        look(r.xyz[i], r.symbols[i], u, us[0]);
        for (size_t j = 0; j < i; ++j)
          if (i / size != j / size) look(r.xyz[i], r.symbols[i], r.xyz[j], r.symbols[j]);
      }
      return worst;
    };
    double worst = 1.0e9;
    int placed = 0;
    for (unsigned seed = 0; seed < 20; ++seed) {
      Result r;
      int fitted = 0;
      CHECK(insert(us, ux, &c, 3, one, full, seed, r, fitted, &err), "%s", err.c_str());
      placed += fitted;
      worst = std::min(worst, overlap(r, ux[0], 1));
    }
    CHECK(placed > 0 && worst >= 1.0 - 1e-9, "insertion in a skewed cell: %d atoms, nearest %.3f of the radii", placed, worst);
    Options packed = opt;
    packed.scale = packed.solventScale = 1.0;
    double near = 1.0e9;
    int filled = 0;
    for (int i = 0; i < 1500; ++i) {
      const double f = 0.0371 * i, g = 0.0577 * i;
      const vector<Vec> at = {{{f*10 + g*9, g*3, 0.013*i}}};
      Result r;
      CHECK(fill(us, at, c, w, packed, r, &err), "%s", err.c_str());
      filled += r.molecules;
      near = std::min(near, overlap(r, at[0], w.molSize));
    }
    CHECK(filled > 0 && near >= 1.0 - 1e-9, "filling a skewed cell: %d molecules, nearest %.3f of the radii", filled, near);
  }

  // 7. A shell: whole molecules, nearest atom within the thickness, no overlap.
  {
    vector<string> us = {"C", "H", "H", "H", "Cl"};
    vector<Vec> ux = {{{0, 0, 0}}, {{0.63, 0.63, 0.63}}, {{-0.63, -0.63, 0.63}},
                      {{-0.63, 0.63, -0.63}}, {{1.03, -1.03, -1.03}}};
    TPerTab tpt;
    double nearest[2] = {0, 0};
    int counts[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
      const double thick = i == 0 ? 3.0 : 6.0;
      Result res;
      CHECK(shell(us, ux, thick, w, opt, res, &err), "%s", err.c_str());
      counts[i] = res.molecules;
      CHECK(res.molecules > 0 && res.xyz.size() == (size_t)res.molecules * 3,
            "shell %.0f A: %d molecules", thick, res.molecules);
      double worst = 0.0, minq = 1.0e9;
      for (int m = 0; m < res.molecules; ++m) {
        double near = 1.0e9;
        for (int a = 0; a < 3; ++a)
          for (size_t j = 0; j < ux.size(); ++j) {
            const Vec& p = res.xyz[m * 3 + a];
            double d = std::sqrt((p[0]-ux[j][0])*(p[0]-ux[j][0]) + (p[1]-ux[j][1])*(p[1]-ux[j][1]) +
                                 (p[2]-ux[j][2])*(p[2]-ux[j][2]));
            near = std::min(near, d);
            minq = std::min(minq, d / (tpt.vwr(tpt.atomicNumber(res.symbols[m*3+a])) +
                                       tpt.vwr(tpt.atomicNumber(us[j]))));
          }
        worst = std::max(worst, near);
        // water stays whole: O-H about 0.96 A
        const Vec &o = res.xyz[m*3], &h = res.xyz[m*3+1];
        const double oh = std::sqrt((o[0]-h[0])*(o[0]-h[0]) + (o[1]-h[1])*(o[1]-h[1]) + (o[2]-h[2])*(o[2]-h[2]));
        CHECK(oh > 0.8 && oh < 1.2, "molecule %d not whole: O-H %.2f", m, oh);
      }
      nearest[i] = worst;
      printf("shell %.0f A: %d molecules, farthest nearest-atom %.2f A\n", thick, res.molecules, worst);
      CHECK(worst <= thick + 1.0e-9, "a molecule %.2f A from the solute, shell %.1f", worst, thick);
      CHECK(minq >= opt.scale - 1.0e-9, "overlap %.3f", minq);
    }
    CHECK(counts[1] > counts[0], "a thicker shell holds more: %d vs %d", counts[1], counts[0]);
    Result e;
    CHECK(!shell({}, {}, 3.0, w, opt, e, &err) && !err.empty(), "shell without a solute");
    CHECK(!shell(us, ux, 0.0, w, opt, e, &err), "shell of zero thickness");
  }

  // 8. Inserting a number of molecules: exact count, no overlap, same seed same
  // result, a full cell reports the number that fitted.
  {
    Cell c;
    cube(c, 20.0);
    vector<string> us = {"C", "H", "H", "H", "Cl"};
    vector<Vec> ux = {{{10, 10, 10}}, {{10.63, 10.63, 10.63}}, {{9.37, 9.37, 10.63}},
                      {{9.37, 10.63, 9.37}}, {{11.03, 8.97, 8.97}}};
    Result a, b, d;
    int fa = 0, fb = 0, fd = 0;
    CHECK(insert(us, ux, &c, 40, w, opt, 7, a, fa, &err), "%s", err.c_str());
    CHECK(insert(us, ux, &c, 40, w, opt, 7, b, fb, &err), "%s", err.c_str());
    CHECK(insert(us, ux, &c, 40, w, opt, 8, d, fd, &err), "%s", err.c_str());
    CHECK(fa == 40 && a.molecules == 40 && a.xyz.size() == 120, "inserted %d", fa);
    CHECK(a.xyz == b.xyz && fa == fb, "the same seed gave another result");
    CHECK(a.xyz != d.xyz, "another seed gave the same result");
    double solv, solu;
    closest(us, ux, a, 3, c, solv, solu);
    CHECK(solv >= opt.solventScale - 1.0e-9 && solu >= opt.scale - 1.0e-9,
          "overlap after insert: %.3f %.3f", solv, solu);
    Result full;
    int ff = 0;
    CHECK(insert(us, ux, &c, 5000, w, opt, 1, full, ff, &err), "%s", err.c_str());
    printf("insert 5000 into 20 A cube: %d fitted\n", ff);
    CHECK(ff > 100 && ff < 5000 && full.molecules == ff, "full cell: %d fitted", ff);

    // no cell: evenly round the solute, within the margin, no overlap
    Options o2 = opt;
    o2.margin = 5.0;
    Result r;
    int fr = 0;
    CHECK(insert(us, ux, 0, 20, w, o2, 3, r, fr, &err), "%s", err.c_str());
    CHECK(fr == 20 && r.molecules == 20, "round the solute: %d", fr);
    TPerTab tpt;
    double far = 0.0, minq = 1.0e9;
    for (int m = 0; m < r.molecules; ++m) {
      Vec cen = {{0, 0, 0}};
      for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) cen[k] += r.xyz[m*3+i][k] / 3.0;
      double near = 1.0e9;
      for (const Vec& p : ux)
        near = std::min(near, std::sqrt((cen[0]-p[0])*(cen[0]-p[0]) + (cen[1]-p[1])*(cen[1]-p[1]) + (cen[2]-p[2])*(cen[2]-p[2])));
      far = std::max(far, near);
      for (int i = 0; i < 3; ++i)
        for (size_t j = 0; j < ux.size(); ++j) {
          const Vec& p = r.xyz[m*3+i];
          minq = std::min(minq, std::sqrt((p[0]-ux[j][0])*(p[0]-ux[j][0]) + (p[1]-ux[j][1])*(p[1]-ux[j][1]) + (p[2]-ux[j][2])*(p[2]-ux[j][2])) /
                  (tpt.vwr(tpt.atomicNumber(r.symbols[m*3+i])) + tpt.vwr(tpt.atomicNumber(us[j]))));
        }
    }
    CHECK(far <= o2.margin + 1.0e-9, "a centroid %.2f A from the solute", far);
    CHECK(minq >= opt.scale - 1.0e-9, "overlap %.3f", minq);
    Result none;
    int fn = 0;
    CHECK(!insert({}, {}, 0, 5, w, opt, 1, none, fn, &err), "no cell and no solute");
    // 4-site water: sites ride along, count is of molecules
    SolventBox t4;
    CHECK(readSolventBox(dir + "/tip4p216.xyz", t4, &err), "%s", err.c_str());
    Result s4;
    int f4 = 0;
    CHECK(insert(us, ux, &c, 10, t4, opt, 2, s4, f4, &err) && f4 == 10 && s4.xyz.size() == 40,
          "4-site insert: %d", f4);
  }

  printf(failures ? "solvate_test: %d failure(s)\n" : "solvate_test: all passed\n", failures);
  return failures ? 1 : 0;
}
