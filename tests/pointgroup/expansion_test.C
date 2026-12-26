//  Fragment::generateFullMolecule(): the symmetry-unique part of a molecule
//  becomes the whole molecule; a whole molecule gets no atoms, wherever it
//  lies, and one that lost its stored group is C1 with a warning (#1541).
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "dsm/DeckWriter.H"
#include "tdat/Fragment.H"
#include "tdat/SymmetryOps.H"
#include "tdat/TAtm.H"

static int failures = 0;

struct At { const char* symbol; double x, y, z; };
typedef std::vector<At> Mol;

static void fill(Fragment& f, const Mol& mol, const std::string& group)
{
  for (const At& a : mol) {
    const double xyz[3] = {a.x, a.y, a.z};
    f.addAtom(a.symbol, xyz);
  }
  f.pointGroup(group);
  f.useSymmetry(true);
}

//  Expands and compares the atom count, the group and whether it warned.
static void expand(const std::string& what, Fragment& f, size_t atoms,
                   const std::string& group)
{
  const std::string stored = f.pointGroup();
  const size_t before = f.numAtoms();
  const Fragment drawn(f);
  double* old = f.coordinates();
  std::string warning;
  const bool ran = f.generateFullMolecule(&warning);
  bool ok = ran && f.numAtoms() == atoms && f.pointGroup() == group &&
            warning.empty() == (stored == group);
  double* now = f.coordinates();
  // The input is written from the drawn atoms: only a whole molecule gets one.
  ok = ok && DeckWriter::refusesReduced(0, &drawn, &f).empty() == (before == atoms);
  // The atoms given stay first and where they were.
  for (size_t i = 0; ok && i < 3*before; i++)
    ok = std::fabs(old[i] - now[i]) < 1e-9;
  delete [] old;
  delete [] now;
  if (!ok) failures++;
  std::cout << (ok ? "ok    " : "FAIL  ") << what << ": " << before << " -> "
            << f.numAtoms() << " atoms (" << atoms << "), " << f.pointGroup()
            << " (" << group << ")" << (warning.empty() ? "" : ", warned")
            << "\n";
}

static void whole(const std::string& what, const Mol& mol,
                  const std::string& group, const std::string& after)
{
  Fragment f;
  fill(f, mol, group);
  expand(what, f, mol.size(), after);
}

static void part(const std::string& what, const Mol& mol,
                 const std::string& group, size_t unique)
{
  Fragment f;
  fill(f, mol, group);
  SymmetryOps::findIrreducible(f, 0.01, group);
  if (f.numAtoms() != unique) {
    failures++;
    std::cout << "FAIL  " << what << ": " << f.numAtoms() << " unique atoms, "
              << unique << " expected\n";
  }
  expand("part of " + what, f, mol.size(), group);
}

static Mol moved(Mol mol, double x, double y, double z)
{
  for (At& a : mol) { a.x += x; a.y += y; a.z += z; }
  return mol;
}

//  About z, then about x, in degrees.
static Mol turned(Mol mol, double aboutZ, double aboutX)
{
  const double r = std::acos(-1.0)/180, c = std::cos(aboutZ*r),
               s = std::sin(aboutZ*r), d = std::cos(aboutX*r),
               t = std::sin(aboutX*r);
  for (At& a : mol) {
    const double x = c*a.x - s*a.y, y = s*a.x + c*a.y;
    const double z = t*y + d*a.z;
    a.x = x; a.y = d*y - t*a.z; a.z = z;
  }
  return mol;
}

static Mol ring(const char* symbol, double radius, int n, double z,
                double first, Mol mol)
{
  for (int i = 0; i < n; i++) {
    const double angle = (first + 360.0*i/n)*std::acos(-1.0)/180;
    mol.push_back({symbol, radius*std::cos(angle), radius*std::sin(angle), z});
  }
  return mol;
}

//  The molecule in the standard position, as Symmetry > Find leaves it.
static Mol standard(Mol mol)
{
  Fragment f;
  fill(f, mol, "C1");
  SymmetryOps::find(f, 0.01);
  double* xyz = f.coordinates();
  for (size_t i = 0; i < mol.size(); i++) {
    mol[i].x = xyz[3*i]; mol[i].y = xyz[3*i+1]; mol[i].z = xyz[3*i+2];
  }
  delete [] xyz;
  return mol;
}

int main()
{
  const Mol water = {{"O", 0, 0, 0.1173}, {"H", 0, 0.7572, -0.4692},
                     {"H", 0, -0.7572, -0.4692}};
  const Mol benzene = standard(ring("H", 2.48, 6, 0, 0, ring("C", 1.395, 6, 0, 0, {})));
  const Mol co2 = standard(Mol{{"C", 0, 0, 0}, {"O", 0, 0, 1.16}, {"O", 0, 0, -1.16}});
  const Mol ammonia = standard(ring("H", 0.94, 3, -0.27, 0, {{"N", 0, 0, 0.115}}));
  const Mol sf6 = standard(Mol{{"S", 0, 0, 0}, {"F", 1.56, 0, 0}, {"F", -1.56, 0, 0},
                   {"F", 0, 1.56, 0}, {"F", 0, -1.56, 0}, {"F", 0, 0, 1.56},
                   {"F", 0, 0, -1.56}});
  const Mol formaldehyde = standard(Mol{{"C", 0, 0, -0.53}, {"O", 0, 0, 0.68},
                            {"H", 0, 0.94, -1.11}, {"H", 0, -0.94, -1.11}});
  const Mol n2 = standard(Mol{{"N", 0, 0, 0.55}, {"N", 0, 0, -0.55}});
  // Cs.  The unique part of NH2F, N, F and one H, has
  // a mirror plane of its own; so has all of HOCl.
  const Mol nh2f = standard(Mol{{"N", 0, 0, 0}, {"F", 1.43, 0, 0}, {"H", -0.25, 0.60, 0.81},
                    {"H", -0.25, 0.60, -0.81}});
  const Mol hocl = standard(Mol{{"O", 0, 0, 0}, {"Cl", 1.69, 0, 0}, {"H", -0.21, 0.94, 0}});
  const Mol h2o2 = standard(Mol{{"O", 0, 0.73, -0.05}, {"O", 0, -0.73, -0.05},
                    {"H", 0.79, 0.88, 0.42}, {"H", -0.79, -0.88, 0.42}});

  whole("water", water, "C2v", "C2v");
  whole("water, moved 0.7 along x", moved(water, 0.7, 0, 0), "C2v", "C2v");
  whole("water, moved 0.2 along x", moved(water, 0.2, 0, 0), "C2v", "C2v");
  whole("water, moved far", moved(water, 3, 4, 5), "C2v", "C2v");
  whole("water, turned", turned(water, 35, 50), "C2v", "C2v");
  whole("formaldehyde, turned about its axis", turned(formaldehyde, 45, 0),
        "C2v", "C2v");
  for (double shift : {0.05, 0.2, 0.5}) {
    Mol bent = water;
    bent[1].z += shift;
    whole("water, one H moved", bent, "C2v", "C1");
  }
  Mol outOfPlane = water;
  outOfPlane[1].x += 0.7;
  whole("water, one H moved out of the plane", outOfPlane, "C2v", "C1");
  whole("benzene", benzene, "D6h", "D6h");
  whole("benzene, moved", moved(benzene, 0.7, 0.3, 0.5), "D6h", "D6h");
  whole("benzene, turned", turned(benzene, 11, 70), "D6h", "D6h");
  // Linear molecules are stored under C4v and D4h.
  whole("carbon dioxide", co2, "D4h", "D4h");
  whole("carbon dioxide, moved along its axis", moved(co2, 0, 0, 0.7), "D4h", "D4h");
  whole("carbon dioxide, moved off its axis", moved(co2, 0.7, 0, 0), "D4h", "D4h");
  whole("carbon dioxide, turned", turned(co2, 0, 90), "D4h", "D4h");
  whole("ammonia", ammonia, "C3v", "C3v");
  whole("ammonia, moved", moved(ammonia, 0.7, 0.2, 0), "C3v", "C3v");
  whole("hypochlorous acid", hocl, "Cs", "Cs");
  whole("hypochlorous acid, moved", moved(hocl, 0, 0, 0.7), "Cs", "Cs");
  whole("hypochlorous acid, turned", turned(hocl, 20, 65), "Cs", "Cs");
  whole("water in C1", moved(water, 0.7, 0, 0), "C1", "C1");

  part("water", water, "C2v", 2);
  part("benzene", benzene, "D6h", 2);
  part("sulfur hexafluoride", sf6, "Oh", 2);
  part("ammonia", ammonia, "C3v", 2);
  part("carbon dioxide", co2, "D4h", 2);
  part("nitrogen", n2, "D4h", 1);
  part("formaldehyde", formaldehyde, "C2v", 3);
  part("fluoroamine", nh2f, "Cs", 3);
  part("hydrogen peroxide", h2o2, "C2", 2);

  std::cout << failures << " failures\n";
  return failures != 0;
}
