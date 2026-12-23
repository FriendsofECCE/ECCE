// ecce-density-field: ELF, LOL, the reduced density gradient (NCI) and
// sign(lambda2)rho from a calculation's stored orbitals, written as a Gaussian
// cube file over a box around the molecule (#798, #799, #800).
//
//   ecce-density-field CALC --field elf|lol|rdg|signl2rho|density|deformation
//        [--spacing A] [--margin A] [--threads N] -o out.cube
//   ecce-density-field CALC --at X,Y,Z [--at ...]     all fields at points (A);
//        with --field deformation: it, the density and that of the free atoms
//   Fukui functions (#802): --field fplus-lumo|fminus-homo|fplus|fminus|dual and
//        --condensed, with --added CALC and --removed CALC
//
// deformation is the density minus that of the free atoms (#801).
// CALC is a calculation folder in local data mode.  Cube lengths are bohr, as
// the format has it; --spacing and --margin are Angstrom.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <unistd.h>
#else
#include <direct.h>
#define getcwd _getcwd
#endif

#include "util/EcceURL.H"
#include "tdat/DensityFields.H"
#include "tdat/Fukui.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"

using namespace std;
using DensityPlane::FieldPoint;

static void usage()
{
  cerr << "usage: ecce-density-field CALC --field elf|lol|rdg|signl2rho|density|deformation\n"
          "          [--spacing A] [--margin A] [--threads N] -o out.cube\n"
          "       ecce-density-field CALC --at X,Y,Z [--at X,Y,Z ...] [--field deformation]   (Angstrom)\n"
          "  Fukui functions (where an electron is taken up, f+, or given away, f-):\n"
          "       --field fplus-lumo|fminus-homo           from CALC's own orbitals\n"
          "       --field fplus|fminus|dual [--added CALC] [--removed CALC]\n"
          "       ecce-density-field CALC --condensed [--added CALC] [--removed CALC]\n"
          "  --added, --removed: the same molecule with one electron more, one fewer\n";
}

static string absolute(const string& path)
{
  if (!path.empty() && (path[0] == '/' || (path.size() > 1 && path[1] == ':'))) return path;
  char buf[4096];
  if (!getcwd(buf, sizeof buf)) return path;
  return string(buf) + "/" + path;
}

static const char *SYMBOLS[] = {
  "X","H","He","Li","Be","B","C","N","O","F","Ne","Na","Mg","Al","Si","P","S","Cl","Ar",
  "K","Ca","Sc","Ti","V","Cr","Mn","Fe","Co","Ni","Cu","Zn","Ga","Ge","As","Se","Br","Kr",
  "Rb","Sr","Y","Zr","Nb","Mo","Tc","Ru","Rh","Pd","Ag","Cd","In","Sn","Sb","Te","I","Xe",
  "Cs","Ba","La","Ce","Pr","Nd","Pm","Sm","Eu","Gd","Tb","Dy","Ho","Er","Tm","Yb","Lu",
  "Hf","Ta","W","Re","Os","Ir","Pt","Au","Hg","Tl","Pb","Bi","Po","At","Rn" };

static int atomicNumber(const string& sym)
{
  for (size_t z = 1; z < sizeof SYMBOLS/sizeof *SYMBOLS; z++)
    if (sym == SYMBOLS[z]) return (int)z;
  return 0;
}

static IPropCalculation *openCalc(const string& target)
{
  const string url = target.find("://") != string::npos
                         ? target : "file://" + absolute(target);
  IPropCalculation *calc =
      dynamic_cast<IPropCalculation*>(EDSIFactory::getResource(EcceURL(url)));
  if (!calc) cerr << "ecce-density-field: " << target << " is not a calculation\n";
  return calc;
}

static double fieldValue(const string& field, const FieldPoint& p)
{
  if (field == "elf") return DensityFields::elf(p);
  if (field == "lol") return DensityFields::lol(p);
  if (field == "rdg") return DensityFields::rdg(p);
  if (field == "signl2rho") return DensityFields::signL2Rho(p);
  return p.rhoTotal;
}

int main(int argc, char **argv)
{
  string target, field, out, added, removed;
  bool condensed = false;
  double spacing = 0.1, margin = 3.0;
  int threads = (int)thread::hardware_concurrency();
  vector<double> at;

  for (int i = 1; i < argc; i++) {
    string a = argv[i];
    if (a == "--field" && i+1 < argc) field = argv[++i];
    else if (a == "--spacing" && i+1 < argc) spacing = atof(argv[++i]);
    else if (a == "--margin" && i+1 < argc) margin = atof(argv[++i]);
    else if (a == "--threads" && i+1 < argc) threads = atoi(argv[++i]);
    else if (a == "--added" && i+1 < argc) added = argv[++i];
    else if (a == "--removed" && i+1 < argc) removed = argv[++i];
    else if (a == "--condensed") condensed = true;
    else if (a == "-o" && i+1 < argc) out = argv[++i];
    else if (a == "--at" && i+1 < argc) {
      double x, y, z;
      if (sscanf(argv[++i], "%lf,%lf,%lf", &x, &y, &z) != 3) { usage(); return 2; }
      at.push_back(x); at.push_back(y); at.push_back(z);
    }
    else if (a[0] != '-' && target.empty()) target = a;
    else { usage(); return 2; }
  }
  if (threads < 1) threads = 1;
  const bool grid = at.empty();
  Fukui::Kind kind = Fukui::PLUS_LUMO;
  const bool fukui = grid && Fukui::kindOf(field, kind);
  if (target.empty() || (condensed && added.empty() && removed.empty()) ||
      (grid && !condensed && (field.empty() || out.empty())) || spacing <= 0) {
    usage();
    return 2;
  }
  if (grid && !condensed && !fukui && field != "elf" && field != "lol" && field != "rdg" &&
      field != "signl2rho" && field != "density" && field != "deformation") {
    cerr << "ecce-density-field: unknown field " << field << "\n";
    return 2;
  }

  EDSIServerCentral central;
  IPropCalculation *calc = openCalc(target);
  if (!calc) return 1;
  IPropCalculation *more = 0, *fewer = 0;
  if (!added.empty() && !(more = openCalc(added))) return 1;
  if (!removed.empty() && !(fewer = openCalc(removed))) return 1;
  if (condensed) {
    //  Same checks as for the densities: electron counts and geometry.
    Fukui::Function check;
    if ((more && !check.build(Fukui::PLUS, calc, more, 0)) ||
        (fewer && !check.build(Fukui::MINUS, calc, 0, fewer))) {
      cerr << "ecce-density-field: " << check.complaint << endl;
      return 1;
    }
    const vector<Fukui::Condensed> all = Fukui::condensed(calc, more, fewer);
    if (all.empty()) {
      cerr << "ecce-density-field: the calculations have no atomic charges of the same kind\n";
      return 1;
    }
    for (const auto& c : all)
      cout << "Fukui functions per atom, " << c.charges << " charges\n"
           << Fukui::table(c) << Fukui::summary(c) << "\n\n";
    return 0;
  }
  Fukui::Function fk;
  if (fukui && !fk.build(kind, calc, more, fewer)) {
    cerr << "ecce-density-field: " << fk.complaint << endl;
    return 1;
  }
  DensityPlane::Evaluator ev;
  if (!ev.build(calc)) { cerr << "ecce-density-field: " << ev.complaint << endl; return 1; }

  fprintf(stderr, "ecce-density-field: orbitals from %s\n",
          ev.fromResults ? "results.h5" : "the stored properties");
  const bool deformation = field == "deformation";
  if (deformation) {
    string why;
    if (!ev.subtractFreeAtoms(why)) { cerr << "ecce-density-field: " << why << endl; return 1; }
    cerr << "ecce-density-field: " << DensityPlane::DEFORMATION_ATOMS << endl;
  }
  if (!grid && deformation) {
    printf("# x_A y_A z_A deformation rho rho_free_atoms  (atomic units)\n");
    for (size_t k = 0; k < at.size(); k += 3) {
      const double d = ev.density(at[k], at[k+1], at[k+2]),
                   f = ev.freeAtomDensity(at[k], at[k+1], at[k+2]);
      printf("%.6f %.6f %.6f %.10e %.10e %.10e\n", at[k], at[k+1], at[k+2], d, d + f, f);
    }
    return 0;
  }
  if (!grid) {
    printf("# x_A y_A z_A rho gradx grady gradz rho_alpha rho_beta tau_alpha tau_beta"
           " lambda1 lambda2 lambda3 elf lol rdg signl2rho  (atomic units)\n");
    for (size_t k = 0; k < at.size(); k += 3) {
      FieldPoint p;
      ev.fieldsAt(at[k], at[k+1], at[k+2], p);
      printf("%.6f %.6f %.6f %.10e %.10e %.10e %.10e %.10e %.10e %.10e %.10e"
             " %.10e %.10e %.10e %.10e %.10e %.10e %.10e\n",
             at[k], at[k+1], at[k+2], p.rhoTotal, p.gradTotal[0], p.gradTotal[1],
             p.gradTotal[2], p.rho[0], p.rho[1], p.tau[0], p.tau[1], p.eig[0],
             p.eig[1], p.eig[2], DensityFields::elf(p), DensityFields::lol(p),
             DensityFields::rdg(p), DensityFields::signL2Rho(p));
    }
    return 0;
  }

  const double ang = 0.52917721092;
  const size_t natoms = ev.symbols.size();
  double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
  for (size_t a = 0; a < natoms; a++)
    for (int k = 0; k < 3; k++) {
      lo[k] = min(lo[k], ev.coordsAng[3*a + k]);
      hi[k] = max(hi[k], ev.coordsAng[3*a + k]);
    }
  int n[3];
  for (int k = 0; k < 3; k++) {
    lo[k] -= margin;
    n[k] = (int)ceil((hi[k] + margin - lo[k])/spacing) + 1;
  }
  const size_t total = (size_t)n[0]*n[1]*n[2];
  cerr << "ecce-density-field: " << field << " on " << n[0] << " x " << n[1] << " x "
       << n[2] << " = " << total << " points\n";

  vector<double> values(total);
  // x-slabs are dealt out round-robin; each value is independent.
  auto work = [&](int first) {
    for (int i = first; i < n[0]; i += threads)
      for (int j = 0; j < n[1]; j++)
        for (int k = 0; k < n[2]; k++) {
          const double x = lo[0] + i*spacing, y = lo[1] + j*spacing, z = lo[2] + k*spacing;
          double& v = values[((size_t)i*n[1] + j)*n[2] + k];
          if (fukui) { v = fk.value(x, y, z); continue; }
          if (deformation) { v = ev.density(x, y, z); continue; }
          FieldPoint p;
          ev.fieldsAt(x, y, z, p);
          v = fieldValue(field, p);
        }
  };
  vector<thread> pool;
  for (int t = 1; t < threads; t++) pool.emplace_back(work, t);
  work(0);
  for (auto& t : pool) t.join();
  if (deformation) {
    double sum = 0;
    for (double v : values) sum += v;
    fprintf(stderr, "ecce-density-field: integral over the box %.5f electrons (exact: %d)\n",
            sum*pow(spacing/0.52917721092, 3), -ev.charge);
  }

  if (fukui) {
    double sum = 0;
    for (double v : values) sum += v;
    const string from = fk.orbitalText();
    fprintf(stderr, "ecce-density-field: %s%s; sum over the grid %.4f electrons\n",
            field.c_str(), from.empty() ? "" : (" from " + from).c_str(),
            sum*pow(spacing/ang, 3));
  }

  ofstream f(out.c_str());
  if (!f) { cerr << "ecce-density-field: cannot write " << out << "\n"; return 1; }
  f << "ECCE " << field << " from " << target << "\n"
    << "outer loop x, middle y, inner z; lengths in bohr, values in atomic units\n";
  char buf[200];
  snprintf(buf, sizeof buf, "%5d %12.6f %12.6f %12.6f\n", (int)natoms, lo[0]/ang, lo[1]/ang, lo[2]/ang);
  f << buf;
  for (int k = 0; k < 3; k++) {
    snprintf(buf, sizeof buf, "%5d %12.6f %12.6f %12.6f\n", n[k],
             k == 0 ? spacing/ang : 0.0, k == 1 ? spacing/ang : 0.0, k == 2 ? spacing/ang : 0.0);
    f << buf;
  }
  for (size_t a = 0; a < natoms; a++) {
    const int z = atomicNumber(ev.symbols[a]);
    snprintf(buf, sizeof buf, "%5d %12.6f %12.6f %12.6f %12.6f\n", z, (double)z,
             ev.coordsAng[3*a]/ang, ev.coordsAng[3*a+1]/ang, ev.coordsAng[3*a+2]/ang);
    f << buf;
  }
  for (int i = 0; i < n[0]; i++)
    for (int j = 0; j < n[1]; j++) {
      for (int k = 0; k < n[2]; k++) {
        snprintf(buf, sizeof buf, " %13.5E", values[((size_t)i*n[1] + j)*n[2] + k]);
        f << buf;
        if (k % 6 == 5 || k == n[2] - 1) f << "\n";
      }
    }
  return f.good() ? 0 : 1;
}
