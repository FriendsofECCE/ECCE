// Driver for tests/dock/interaction_diagram_test.py: prints what a 2-D
// ligand-interaction diagram (#1295) would show, so the runner can assert on
// it.  Two modes:
//   testInteractionDiagram --synthetic         a hand-built hydrogen bond
//   testInteractionDiagram <complex.pdb> <RES> <chain>    a real complex
// The PDB reader here is deliberately minimal: the point of the test is the
// analysis, and pulling Fragment in would need the whole tdat library.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "dock/InteractionDiagram.H"

using namespace std;
using namespace InteractionDiagram;

static int elementNumber(const string& sym)
{
  static const map<string,int> table = {
    {"H",1}, {"C",6}, {"N",7}, {"O",8}, {"F",9}, {"P",15}, {"S",16},
    {"CL",17}, {"BR",35}, {"I",53}, {"NA",11}, {"MG",12}, {"K",19},
    {"CA",20}, {"MN",25}, {"FE",26}, {"ZN",30}, {"SE",34}
  };
  map<string,int>::const_iterator it = table.find(sym);
  return it == table.end() ? 0 : it->second;
}

static string trim(const string& s)
{
  size_t a = s.find_first_not_of(" \t");
  if (a == string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t") - a + 1);
}

static void report(const Diagram& d)
{
  printf("ligand atoms %d\n", (int)d.ligandAtoms.size());
  printf("total %d\n", d.total);
  printf("hydrogens %d\n", d.hasHydrogens ? 1 : 0);
  printf("ligand radius %.3f\n", d.ligandRadius);
  for (size_t i = 0; i < d.residues.size(); i++) {
    const Interaction& in = d.residues[i];
    printf("residue %s %d %c kind=%s contacts=%d closest=%.3f atoms=%d hbatoms=%d "
           "ring=%d x=%.3f y=%.3f\n",
           in.residue.name.c_str(), in.residue.number, in.residue.chain,
           kindName(in.kind), in.contacts, in.closest, (int)in.ligandAtoms.size(),
           (int)in.hbondAtoms.size(), in.ring, in.x, in.y);
  }
  printf("minsep %.3f\n", d.residues.size() > 1 ? minSeparation(d) : -1.0);
}

// A ligand hydroxyl donating to a serine OG, plus a leucine side chain close
// by: the two kinds that are not "plain contact", with an exact answer.
static void synthetic()
{
  vector<int> el;
  vector<double> xyz;
  vector<int> resOf;
  vector<ResidueContacts::Residue> residues;
  vector<int> ligand;
  auto add = [&](int z, double x, double y, double zz, int r) {
    el.push_back(z); xyz.push_back(x); xyz.push_back(y); xyz.push_back(zz); resOf.push_back(r);
  };
  residues.push_back({"SER", 10, 'A'});
  residues.push_back({"LEU", 11, 'A'});

  // Ligand: O-H pointing at the serine oxygen, plus two carbons.
  ligand.push_back(0); add(8, 0.0, 0.0, 0.0, -1);
  ligand.push_back(1); add(1, 0.95, 0.0, 0.0, -1);
  ligand.push_back(2); add(6, -1.4, 0.0, 0.0, -1);
  ligand.push_back(3); add(6, -2.1, 1.3, 0.0, -1);
  // Serine OG 2.8 A along the O-H direction: donor-H-acceptor is linear.
  add(8, 2.80, 0.0, 0.0, 0);
  add(6, 3.5, 1.2, 0.0, 0);
  // Leucine carbons packing against the ligand carbons.
  add(6, -2.0, 1.3, 3.6, 1);
  add(6, -1.0, 2.0, 4.2, 1);
  Diagram d = build(el, xyz, resOf, residues, ligand);
  report(d);
}

static int fromPdb(const string& path, const string& ligName, char ligChain)
{
  ifstream in(path.c_str());
  if (!in) { printf("SKIP: %s not found\n", path.c_str()); return 77; }
  vector<int> el;
  vector<double> xyz;
  vector<int> resOf;
  vector<ResidueContacts::Residue> residues;
  vector<int> ligand;
  map<string,int> seen;
  string line;
  while (getline(in, line)) {
    if (line.compare(0, 4, "ATOM") != 0 && line.compare(0, 6, "HETATM") != 0) continue;
    if (line.size() < 54) continue;
    string sym = line.size() >= 78 ? trim(line.substr(76, 2)) : "";
    if (sym.empty()) sym = trim(line.substr(12, 2));
    for (size_t i = 0; i < sym.size(); i++) sym[i] = toupper(sym[i]);
    const int z = elementNumber(sym);
    if (z == 0) continue;
    const string name = trim(line.substr(17, 3));
    const char chain = line[21];
    const int number = atoi(trim(line.substr(22, 4)).c_str());
    char key[64];
    snprintf(key, sizeof key, "%c|%d|%s", chain, number, name.c_str());
    int r = -1;
    map<string,int>::iterator it = seen.find(key);
    if (it != seen.end()) r = it->second;
    else { r = (int)residues.size(); seen[key] = r; residues.push_back({name, number, chain}); }
    const int idx = (int)el.size();
    if (name == ligName && chain == ligChain) { ligand.push_back(idx); r = -1; }
    el.push_back(z);
    xyz.push_back(atof(trim(line.substr(30, 8)).c_str()));
    xyz.push_back(atof(trim(line.substr(38, 8)).c_str()));
    xyz.push_back(atof(trim(line.substr(46, 8)).c_str()));
    resOf.push_back(r);
  }
  if (ligand.empty()) { fprintf(stderr, "FAIL: no %s in chain %c\n", ligName.c_str(), ligChain); return 1; }
  printf("atoms %d\n", (int)el.size());
  report(build(el, xyz, resOf, residues, ligand));
  return 0;
}

int main(int argc, char **argv)
{
  if (argc > 1 && strcmp(argv[1], "--synthetic") == 0) { synthetic(); return 0; }
  if (argc < 4) { fprintf(stderr, "usage: %s <pdb> <resname> <chain> | --synthetic\n", argv[0]); return 2; }
  return fromPdb(argv[1], argv[2], argv[3][0]);
}
