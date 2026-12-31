//  Fragment::generateFullMolecule(): the symmetry-unique part of a molecule
//  becomes the whole molecule; a whole molecule gets no atoms, wherever it
//  lies, and one that lost its stored group is C1 with a warning (#1541).
//  Which of the two it is, is stored with the structure (#1542).
#include <cctype>
#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "dsm/DeckWriter.H"
#include "tdat/Fragment.H"
#include "tdat/LinearPointGroup.H"
#include "tdat/MoFragments.H"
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
                   const std::string& group, bool doubt = false)
{
  const std::string stored = f.pointGroup();
  const size_t before = f.numAtoms();
  const Fragment drawn(f);
  double* old = f.coordinates();
  std::string warning;
  const bool ran = f.generateFullMolecule(&warning);
  bool ok = ran && f.numAtoms() == atoms && f.pointGroup() == group &&
            warning.empty() == (stored == group && !doubt);
  // A sentence about the atoms drawn says how many they are.
  ok = ok && (warning.empty() ||
              warning.find(std::to_string(before) + " atoms") != std::string::npos);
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

static bool check(const std::string& what, bool ok)
{
  if (!ok) failures++;
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n";
  return ok;
}

//  As a file from before the mark: nothing says what the atoms are.
static void old(const std::string& what, const Mol& mol,
                const std::string& group, size_t atoms,
                const std::string& after, bool unique, bool doubt)
{
  Fragment f;
  fill(f, mol, group);
  if (unique) SymmetryOps::findIrreducible(f, 0.01, group);
  f.drawn(Fragment::Drawn::UNKNOWN);
  expand("old file: " + what, f, atoms, after, doubt);
}

//  Written, read back, and read back without the entry.
static void stored(const std::string& what, const Mol& mol,
                   const std::string& group, bool unique)
{
  typedef Fragment::Drawn Drawn;
  Fragment f;
  fill(f, mol, group);
  if (unique) SymmetryOps::findIrreducible(f, 0.01, group);
  const Drawn is = unique ? Drawn::UNIQUE_PART : Drawn::WHOLE;
  Fragment copy(f), assigned;
  assigned = f;
  check(what + ", copied", f.drawn() == is && copy.drawn() == is &&
                           assigned.drawn() == is);
  std::ostringstream out;
  f.dumpMVM(out, true);
  std::string text = out.str();
  std::istringstream in(text);
  Fragment back;
  back.restoreMVM(in, 1.0, false);
  check(what + ", read back", back.drawn() == is &&
        back.pointGroup() == group && back.numAtoms() == f.numAtoms());
  const size_t at = text.find("  drawn_atoms:");
  check(what + ", entry in the file", at != std::string::npos);
  if (at == std::string::npos) return;
  text.erase(at, text.find('\n', at) + 1 - at);
  std::istringstream without(text);
  Fragment before;
  before.restoreMVM(without, 1.0, false);
  check(what + ", without the entry", before.drawn() == Drawn::UNKNOWN);
  std::ostringstream again;
  before.dumpMVM(again, true);
  check(what + ", still unknown when written",
        again.str().find("drawn_atoms") == std::string::npos);
}

//  A subgroup's order divides that of the group, and a subgroup of a subgroup
//  is one: slips in the rules show here.
static void subgroups()
{
  std::vector<std::pair<std::string, int>> all = {{"C1", 1}, {"Cs", 2}, {"Ci", 2},
    {"T", 12}, {"Td", 24}, {"Th", 24}, {"O", 24}, {"Oh", 48}, {"I", 60}, {"Ih", 120}};
  for (int n = 2; n <= 12; n++) {
    const std::string s = std::to_string(n);
    all.push_back({"C" + s, n});
    all.push_back({"C" + s + "v", 2*n});
    all.push_back({"C" + s + "h", 2*n});
    all.push_back({"D" + s, 2*n});
    all.push_back({"D" + s + "h", 4*n});
    all.push_back({"D" + s + "d", 4*n});
    if (n % 2 == 0 && n > 2) all.push_back({"S" + s, n});
  }
  std::string bad;
  for (const auto& a : all)
    for (const auto& b : all) {
      if (!groupContains(a.first, b.first)) continue;
      if (a.second % b.second) bad += " " + a.first + ">" + b.first;
      for (const auto& c : all)
        if (groupContains(b.first, c.first) && !groupContains(a.first, c.first))
          bad += " " + a.first + ">" + b.first + ">" + c.first;
    }
  check("subgroups agree with each other" + bad.substr(0, 200), bad.empty());
  check("subgroups known", groupContains("D6h", "D2h") && groupContains("Td", "C2v") &&
        groupContains("D3h", "C2v") && groupContains("D6h", "D3d") &&
        groupContains("D4h", "D2d") && groupContains("D*h", "D6h") &&
        groupContains("C*v", "C3v") && groupContains("C6h", "S6"));
  check("not subgroups", !groupContains("Cs", "C2v") && !groupContains("C3v", "C2v") &&
        !groupContains("D3h", "Ci") && !groupContains("Td", "D2h") &&
        !groupContains("D3d", "C2v") && !groupContains("C*v", "D2h"));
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

//  About the line through the first two atoms, in degrees.
static Mol aboutBond(Mol mol, double angle)
{
  const At a = mol[0], b = mol[1];
  const double l = std::sqrt((b.x-a.x)*(b.x-a.x) + (b.y-a.y)*(b.y-a.y) + (b.z-a.z)*(b.z-a.z));
  const double ux = (b.x-a.x)/l, uy = (b.y-a.y)/l, uz = (b.z-a.z)/l;
  const double r = angle*std::acos(-1.0)/180, c = std::cos(r), s = std::sin(r);
  for (At& p : mol) {
    const double x = p.x-a.x, y = p.y-a.y, z = p.z-a.z;
    const double k = (ux*x + uy*y + uz*z)*(1 - c);
    p.x = a.x + x*c + (uy*z - uz*y)*s + ux*k;
    p.y = a.y + y*c + (uz*x - ux*z)*s + uy*k;
    p.z = a.z + z*c + (ux*y - uy*x)*s + uz*k;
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


//  Hexaammine on a metal, every NH3 turned differently (no symmetry in the
//  whole molecule); `stretch` lengthens the two M-N bonds along z.
static std::vector<std::string> hexaammine(const char* metal, double stretch,
                                           std::vector<double>& xyz)
{
  std::vector<std::string> el(1, metal);
  xyz.assign(3, 0.0);
  const double dirs[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
  for (int k = 0; k < 6; k++) {
    const double* u = dirs[k];
    const double r = 2.0 + (k >= 4 ? stretch : 0.0);
    double v[3] = {0,0,0}, w[3];
    v[(k/2 + 1) % 3] = 1.0;
    w[0] = u[1]*v[2]-u[2]*v[1]; w[1] = u[2]*v[0]-u[0]*v[2]; w[2] = u[0]*v[1]-u[1]*v[0];
    el.push_back("N");
    for (int x = 0; x < 3; x++) xyz.push_back(r*u[x]);
    for (int j = 0; j < 3; j++) {
      const double phi = (17.0*k + 120.0*j)*std::acos(-1.0)/180;
      el.push_back("H");
      for (int x = 0; x < 3; x++)
        xyz.push_back(r*u[x] + 1.01*(0.334*u[x] + 0.943*(std::cos(phi)*v[x] + std::sin(phi)*w[x])));
    }
  }
  return el;
}

static std::string upper(std::string s)
{
  for (size_t i = 0; i < s.size(); i++) s[i] = (char)std::toupper(s[i]);
  return s;
}

//  #162: the ML6 core decides "octahedral", and a Jahn-Teller core is not Oh.
static void skeletons()
{
  std::vector<double> xyz;
  std::vector<std::string> el = hexaammine("Co", 0.0, xyz);
  std::vector<int> core;
  const bool found = MoFragments::coordinationSkeleton(xyz, el, core);
  check("[Co(NH3)6]3+: the skeleton is Co and six N", found && core.size() == 7);
  const std::string g = found ? MoFragments::skeletonGroup(xyz, el, core) : "";
  check("[Co(NH3)6]3+: the CoN6 core is Oh (" + g + ")", upper(g) == "OH");
  Fragment f;
  {
    Mol mol;
    for (size_t a = 0; a < el.size(); a++)
      mol.push_back({el[a] == "Co" ? "Co" : el[a] == "N" ? "N" : "H", xyz[3*a], xyz[3*a+1], xyz[3*a+2]});
    fill(f, mol, "C1");
  }
  const std::string whole = SymmetryOps::find(f, 0.01);
  check("[Co(NH3)6]3+: the whole molecule is not Oh (" + whole + ")", upper(whole) != "OH");
  const std::string d = MoFragments::skeletonDescription(xyz, el, core, g);
  check("[Co(NH3)6]3+: described as \"CoN6 core: Oh\" (" + d + ")", d == "CoN6 core: Oh");

  for (int sign = 1; sign >= -1; sign -= 2) {
    el = hexaammine("Cu", 0.3*sign, xyz);
    core.clear();
    const bool ok = MoFragments::coordinationSkeleton(xyz, el, core);
    const std::string gj = ok ? MoFragments::skeletonGroup(xyz, el, core) : "";
    const std::string kind = sign > 0 ? "elongated" : "compressed";
    check("Cu(NH3)6 " + kind + " by 0.3 A: the core is D4h, not Oh (" + gj + ")",
          upper(gj) == "D4H");
    const std::string dj = MoFragments::skeletonDescription(xyz, el, core, gj);
    check("Cu(NH3)6 " + kind + ": described as Jahn-Teller " + kind + " (" + dj + ")",
          dj == "CuN6 core: D4h, Jahn\xe2\x80\x93Teller " + kind);
  }
  //  Noise of an unconstrained optimisation stays Oh; the smallest
  //  Jahn-Teller distortion does not.
  const double stretches[3] = {0.003, 0.03, 0.1};
  for (int i = 0; i < 3; i++) {
    el = hexaammine("Co", stretches[i], xyz);
    core.clear();
    MoFragments::coordinationSkeleton(xyz, el, core);
    const std::string gn = MoFragments::skeletonGroup(xyz, el, core);
    const std::string want = stretches[i] < 0.05 ? "OH" : "D4H";
    check("[Co(NH3)6]3+ with two bonds " + std::to_string(stretches[i]).substr(0, 5) +
          " A longer: " + want + " (" + gn + ")", upper(gn) == want);
  }
  //  One NH3 2 degrees off its axis: still Oh.
  el = hexaammine("Co", 0.0, xyz);
  for (int a = 1; a <= 4; a++) xyz[3*a + 1] += 2.0*std::tan(2.0*std::acos(-1.0)/180);
  core.clear();
  MoFragments::coordinationSkeleton(xyz, el, core);
  const std::string gt = MoFragments::skeletonGroup(xyz, el, core);
  check("[Co(NH3)6]3+ with one N 2 degrees off its axis: still Oh (" + gt + ")", upper(gt) == "OH");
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

  // Parts that have the group by themselves.
  const Mol hnonh = standard(Mol{{"O", 0, 0, 0}, {"N", 1.15, 0.80, 0}, {"N", -1.15, 0.80, 0},
                     {"H", 1.10, 1.72, 0.5}, {"H", -1.10, 1.72, 0.5}});
  const Mol honoh = standard(Mol{{"N", 0, 0, 0}, {"O", 1.10, 0.70, 0.2}, {"O", -1.10, 0.70, 0.2},
                     {"H", 1.90, 0.12, 0.2}, {"H", -1.90, 0.12, 0.2}});
  part("dihydroxyamine", honoh, "Cs", 3);
  part("HNONH", hnonh, "Cs", 3);
  Mol dimer = hocl;
  for (const At& a : hocl) dimer.push_back({a.symbol, a.x, a.y, 3.2});
  for (size_t i = 0; i < dimer.size(); i++) dimer[i].z -= 1.6;
  part("two molecules of HOCl", dimer, "Cs", 3);

  // Whole molecules whose images join on.
  const Mol socl2 = standard(Mol{{"S", 0, 0, 0}, {"O", 1.44, 0, 0}, {"Cl", -0.58, 1.55, 1.23},
                     {"Cl", -0.58, 1.55, -1.23}});
  whole("hypochlorous acid, turned about O-Cl", aboutBond(hocl, 90), "Cs", "Cs");
  whole("thionyl chloride, turned about S=O", aboutBond(socl2, 45), "Cs", "Cs");
  whole("benzene as D2h", benzene, "D2h", "D2h");
  whole("benzene as D2h, moved 5", moved(benzene, 5, 0, 0), "D2h", "D2h");
  whole("benzene as D2h, turned a little", turned(benzene, 4, 7), "D2h", "D2h");
  const Mol twisted = {{"O", 0, 0, 0}, {"H", 0.96, 0, 0}, {"Cl", -0.5, 1.6, 0},
                       {"F", -0.4, -0.3, 1.4}};
  whole("C1 molecule as C2v, moved 3", moved(twisted, 3, 0, 0), "C2v", "C1");

  old("formaldehyde, unique part", formaldehyde, "C2v", 4, "C2v", true, false);
  old("benzene, unique part", benzene, "D6h", 12, "D6h", true, false);
  old("water", water, "C2v", 3, "C2v", false, false);
  // O and H alone have C2v as well: in doubt, so whole, and said.
  old("water, unique part", water, "C2v", 2, "C2v", true, true);
  old("hypochlorous acid, turned about O-Cl", aboutBond(hocl, 90), "Cs", 3, "Cs",
      false, true);
  old("benzene as D2h, moved 5", moved(benzene, 5, 0, 0), "D2h", 12, "D2h", false, false);
  old("C1 molecule as C2v, moved 3", moved(twisted, 3, 0, 0), "C2v", 4, "C1", false, false);

  stored("water", water, "C2v", false);
  stored("unique part of water", water, "C2v", true);
  subgroups();
  skeletons();

  std::cout << failures << " failures\n";
  return failures != 0;
}
