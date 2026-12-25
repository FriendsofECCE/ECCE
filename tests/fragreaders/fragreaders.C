// Loads structure files through FragUtil::load with the Builder's
// Add Structure from File arguments and checks atoms, residues and bonds.
// Usage: fragreaders <dir>   (dir holds the sample files)
#include <clocale>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "tdat/FragUtil.H"
#include "tdat/BeadFile.H"
#include "tdat/BeadTypes.H"
#include "tdat/LatticeDef.H"
#include "util/Transformations.H"
#include "tdat/Fragment.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "tdat/TBond.H"
#include "util/STLUtil.H"

using namespace std;

static int failures = 0;

static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << endl;
  if (!ok) failures++;
}

// The Builder: genBondOrders true, model 1, altLoc " ", chain " " unless
// the PDB options window picked something else.
static Fragment *load(const string& path, const string& type,
                      const string& alt = " ", const string& chain = " ",
                      int model = 1)
{
  ifstream is(path.c_str());
  if (!is.good()) { check(false, "open " + path); return 0; }
  Fragment *frag = new Fragment;
  FragUtil util(frag);
  bool ok = util.load(is, type, 1.0, true, model, alt, chain);
  check(ok, "load " + path);
  return frag;
}

// Every atom must carry a residue from the fragment's own list.
static void checkResidues(Fragment *frag, const string& tag, size_t nres)
{
  vector<Residue*> res = frag->residues();
  check(res.size() == nres, tag + ": " + to_string(nres) + " residues (got "
        + to_string(res.size()) + ")");
  set<Residue*> known(res.begin(), res.end());
  bool allOwned = true;
  for (int i = 0; i < frag->numAtoms(); i++) {
    if (known.count(frag->atomRef(i)->getResidue()) == 0) allOwned = false;
  }
  check(allOwned, tag + ": every atom points at one of its residues");
}

int main(int argc, char **argv)
{
  string dir = argc > 1 ? argv[1] : ".";

  // The startup every ECCE program runs; under LC_ALL=de_DE.utf8 it must
  // still read and print numbers with a '.'.
  if (getenv("LC_ALL") && !setlocale(LC_ALL, "")) return 77;  // not installed
  Ecce::initialize();
  char num[32];
  snprintf(num, sizeof num, "%.1f", 2.5);
  check(string(num) == "2.5", string("printf of 2.5 gives ") + num);

  //  A GROMACS structure attached to a task is stored as PDB and read back
  //  the way MdTask::getFragment reads it (#262): atoms, elements, bonds.
  {
    ifstream gin(dir + "/../../gromacs_md/fixtures/conf.gro");
    Fragment gro;
    if (gin && gro.restoreGRO(gin, true)) {
      ostringstream pdb;
      gro.dumpPDB(pdb, false);
      istringstream pin(pdb.str());
      Fragment back;
      back.restorePDB(pin, 1.0, true, 1, " ", true, false, " ");
      int h0 = 0, h1 = 0;
      for (int i = 0; i < (int)gro.numAtoms(); i++)
        if (gro.atomRef(i)->atomicSymbol() == "H") h0++;
      for (int i = 0; i < (int)back.numAtoms(); i++)
        if (back.atomRef(i)->atomicSymbol() == "H") h1++;
      cout << "gro: atoms " << gro.numAtoms() << " H " << h0 << " bonds "
           << gro.numBonds() << "; stored and read back: atoms "
           << back.numAtoms() << " H " << h1 << " bonds " << back.numBonds()
           << endl;
      check(back.numAtoms() == gro.numAtoms() && h1 == h0 && h0 > 0,
            "attached .gro: every atom and hydrogen survives the task's PDB");
      check(back.numBonds() == gro.numBonds() && gro.numBonds() > 0,
            "attached .gro: the bonds survive the task's PDB");
    } else {
      check(false, "conf.gro fixture read");
    }
  }

  for (const char *f : {"glycine.pdb", "glycine.ent"}) {
    Fragment *frag = load(dir + "/" + f, "PDB");
    if (!frag) continue;
    string tag = f;
    check(frag->numAtoms() == 10, tag + ": 10 atoms");
    if (frag->numAtoms() > 1) {
      const double *c = frag->atomRef(1)->coordinates();
      check(c[0] == 2.457 && c[2] == 0.099, tag + ": atom 2 at 2.457 -0.120 0.099");
    }
    check(frag->numBonds() == 9, tag + ": 9 bonds (got "
          + to_string(frag->numBonds()) + ")");
    checkResidues(frag, tag, 1);
    delete frag;
  }

  {
    // HETATM, TER, two chains, no CONECT.
    string tag = "chains.pdb";
    Fragment *frag = load(dir + "/chains.pdb", "PDB");
    if (frag) {
      check(frag->numAtoms() == 11, tag + ": 11 atoms");
      checkResidues(frag, tag, 5);
      delete frag;
    }
    frag = load(dir + "/chains.pdb", "PDB", " ", "B");
    if (frag) {
      check(frag->numAtoms() == 4, tag + " chain B: 4 atoms");
      checkResidues(frag, tag + " chain B", 1);
      delete frag;
    }
  }

  {
    // Crystal structure with a HETATM ligand (benzene) and waters (#1244).
    string tag = "181L.pdb";
    Fragment *frag = load(dir + "/181L.pdb", "PDB");
    if (frag) {
      int bnz = 0, hoh = 0;
      for (Residue *r : frag->residues()) {
        if (r->name().substr(0, 3) == "BNZ") bnz++;
        if (r->name().substr(0, 3) == "HOH") hoh++;
      }
      int bnzAtoms = 0;
      for (int i = 0; i < frag->numAtoms(); i++) {
        Residue *r = frag->atomRef(i)->getResidue();
        if (r && r->name().substr(0, 3) == "BNZ") bnzAtoms++;
      }
      check(bnz == 1 && bnzAtoms == 6, tag + ": BNZ with 6 carbons (got "
            + to_string(bnzAtoms) + ")");
      check(hoh > 100, tag + ": waters kept (" + to_string(hoh) + ")");
      cout << "181L atoms " << frag->numAtoms() << endl;
      delete frag;
    }
  }

  {
    string tag = "altloc.pdb";
    Fragment *frag = load(dir + "/altloc.pdb", "PDB", "A");
    if (frag) {
      check(frag->numAtoms() == 5, tag + " A: 5 atoms");
      checkResidues(frag, tag + " A", 1);
      delete frag;
    }
    frag = load(dir + "/altloc.pdb", "PDB", "B");
    if (frag) {
      check(frag->numAtoms() == 5, tag + " B: 5 atoms");
      delete frag;
    }
  }

  {
    string tag = "models.pdb";
    Fragment *frag = load(dir + "/models.pdb", "PDB", " ", " ", 2);
    if (frag) {
      check(frag->numAtoms() == 3, tag + " model 2: 3 atoms");
      check(frag->numAtoms() > 0 && frag->atomRef(0)->coordinates()[0] > 9.0,
            tag + " model 2: model 2 coordinates");
      checkResidues(frag, tag + " model 2", 1);
      delete frag;
    }
  }

  {
    string tag = "short.pdb";
    Fragment *frag = load(dir + "/short.pdb", "PDB");
    if (frag) {
      check(frag->numAtoms() == 3, tag + ": 3 atoms");
      checkResidues(frag, tag, 1);
      delete frag;
    }
  }

  {
    string tag = "benzene.xyz";
    Fragment *frag = load(dir + "/benzene.xyz", "XYZ");
    if (frag) {
      check(frag->numAtoms() == 12, tag + ": 12 atoms");
      check(frag->numBonds() == 12, tag + ": 12 bonds (got "
            + to_string(frag->numBonds()) + ")");
      delete frag;
    }
  }

  {
    string tag = "benzene.car";
    Fragment *frag = load(dir + "/benzene.car", "CAR");
    if (frag) {
      check(frag->numAtoms() == 12, tag + ": 12 atoms (got "
            + to_string(frag->numAtoms()) + ")");
      check(frag->numBonds() == 12, tag + ": 12 bonds (got "
            + to_string(frag->numBonds()) + ")");
      check(frag->getLattice() == 0, tag + ": no lattice");
      delete frag;
    }
  }

  {
    string tag = "nacl_periodic.car";
    Fragment *frag = load(dir + "/nacl_periodic.car", "CAR");
    if (frag) {
      check(frag->numAtoms() == 8, tag + ": 8 atoms (got "
            + to_string(frag->numAtoms()) + ")");
      check(frag->getLattice() != 0, tag + ": lattice");
      delete frag;
    }
  }

  {
    string tag = "blank.car";
    Fragment *frag = load(dir + "/blank.car", "CAR");
    if (frag) {
      check(frag->numAtoms() == 3, tag + ": 3 atoms (got "
            + to_string(frag->numAtoms()) + ")");
      delete frag;
    }
  }

  // GROMACS .gro: nm in the file, Angstrom out; the element comes from the
  // atom name (MINFF names are mixed case, ions repeat the residue name,
  // a protein CA is carbon); the last line is the cell.
  for (const char *f : {"minff_ortho.gro", "minff_triclinic.gro"}) {
    string tag = f;
    Fragment *frag = load(dir + "/" + f, "GRO");
    if (!frag) continue;
    check(frag->numAtoms() == 13, tag + ": 13 atoms (got "
          + to_string(frag->numAtoms()) + ")");
    const char *want[] = {"Al","Si","Mg","Fe","O","H","O","H","H",
                          "Na","Cl","C","Cu"};
    for (int i = 0; i < frag->numAtoms() && i < 13; i++) {
      check(frag->atomRef(i)->atomicSymbol() == want[i],
            tag + ": atom " + to_string(i+1) + " is " + want[i]
            + " (got " + frag->atomRef(i)->atomicSymbol() + ")");
    }
    if (frag->numAtoms() > 1) {
      const double *c = frag->atomRef(1)->coordinates();
      check(fabs(c[0] - 5.0) < 1e-6 && fabs(c[1] - 2.0) < 1e-6
            && fabs(c[2] - 3.0) < 1e-6, tag + ": atom 2 at 5.0 2.0 3.0 A");
    }
    checkResidues(frag, tag, 6);
    LatticeDef *lat = frag->getLattice();
    check(lat != 0, tag + ": lattice");
    if (lat) {
      vector<MPoint> *v = lat->toVectors();
      double want3[3][3];
      if (tag == "minff_ortho.gro") {
        double w[3][3] = {{20,0,0},{0,20,0},{0,0,30}};
        memcpy(want3, w, sizeof w);
      } else {
        double w[3][3] = {{40,0,0},{10,50,0},{5,2.5,60}};
        memcpy(want3, w, sizeof w);
      }
      bool ok = v->size() == 3;
      for (int k = 0; ok && k < 3; k++) {
        ok = fabs((*v)[k].x() - want3[k][0]) < 1e-6 &&
             fabs((*v)[k].y() - want3[k][1]) < 1e-6 &&
             fabs((*v)[k].z() - want3[k][2]) < 1e-6;
      }
      check(ok, tag + ": cell vectors in Angstrom");
      delete v;
    }
    // dumpGRO then restoreGRO gives the same atoms and cell back.
    if (tag == "minff_triclinic.gro") {
      stringstream ss;
      check(frag->dumpGRO(ss), "dumpGRO writes");
      Fragment back;
      check(back.restoreGRO(ss, false) && back.numAtoms() == 13
            && back.getLattice() != 0, tag + ": dumpGRO output reads back");
      if (back.numAtoms() == 13 && back.getLattice()) {
        vector<MPoint> *v = back.getLattice()->toVectors();
        check(fabs((*v)[2].x() - 5.0) < 1e-3 && fabs((*v)[2].y() - 2.5) < 1e-3,
              tag + ": cell survives dumpGRO");
        delete v;
      }
    }
    delete frag;
  }

  // File > Export Structure (#1140): a layer with water and ions written as
  // .gro and .pdb reads back with the same atoms, residues and cell.
  if (Fragment *frag = load(dir + "/layer_water_ions.gro", "GRO")) {
    const string tag = "export";
    auto same = [&](Fragment& b, const string& how, bool cellExact) {
      bool atoms = b.numAtoms() == frag->numAtoms(), res = atoms;
      for (int i = 0; atoms && i < frag->numAtoms(); i++) {
        TAtm *x = frag->atomRef(i), *y = b.atomRef(i);
        for (int k = 0; k < 3; k++)
          atoms = atoms && fabs(x->coordinates()[k] - y->coordinates()[k]) < 2e-3;
        atoms = atoms && x->atomicSymbol() == y->atomicSymbol();
        Residue *rx = x->getResidue(), *ry = y->getResidue();
        res = res && rx && ry && STLUtil::trim(rx->name()) == STLUtil::trim(ry->name())
              && rx->number() == ry->number();
      }
      check(atoms, tag + " " + how + ": same atoms and positions");
      check(res, tag + " " + how + ": same residue names and numbers");
      bool cell = b.getLattice() != 0;
      if (cell) {
        vector<MPoint> *u = frag->getLattice()->toVectors(), *v = b.getLattice()->toVectors();
        for (int k = 0; k < 3; k++) {
          const double tol = cellExact ? 1e-3 : 2e-2;
          cell = cell && fabs((*u)[k].x() - (*v)[k].x()) < tol &&
                 fabs((*u)[k].y() - (*v)[k].y()) < tol && fabs((*u)[k].z() - (*v)[k].z()) < tol;
        }
        delete u;
        delete v;
      }
      check(cell, tag + " " + how + ": same cell");
    };
    stringstream gs;
    check(frag->dumpGRO(gs), tag + ": dumpGRO writes");
    const string text = gs.str();
    check(text.find("    2HOH     OW") != string::npos && text.find("    3NA      Na") != string::npos,
          tag + ": water and ion residues are written as they are");
    Fragment g;
    check(g.restoreGRO(gs, false), tag + ": the .gro reads back");
    same(g, ".gro", true);
    stringstream ps;
    check(frag->dumpPDB(ps, false) && ps.str().find("CRYST1") != string::npos,
          tag + ": dumpPDB writes CRYST1");
    Fragment p;
    FragUtil pu(&p);
    check(pu.load(ps, "PDB", 1.0, true, 1, " ", " "), tag + ": the .pdb reads back");
    same(p, ".pdb", false);
    delete frag;
  }
  // Atoms without residues (a structure from .xyz): water becomes HOH with
  // GROMACS's atom names, a lone ion its own residue, the rest UNK.
  if (Fragment *frag = load(dir + "/water_ions_nores.xyz", "XYZ")) {
    stringstream gs;
    frag->dumpGRO(gs);
    const string t = gs.str();
    check(t.find("    1UNK     Si") != string::npos && t.find("    1UNK      O") != string::npos,
          "no residues: the bonded pair stays UNK 1");
    check(t.find("HOH     OW") != string::npos && t.find("HOH    HW1") != string::npos &&
          t.find("HOH    HW2") != string::npos, "no residues: the water is HOH OW HW1 HW2");
    check(t.find("NA      Na") != string::npos, "no residues: the lone Na is residue NA");
    delete frag;
  }

  {
    // Elements 110-118 carry IUPAC symbols; the old placeholders written
    // by earlier releases are read as the same elements.
    const char *iupac[] = {"Ds","Rg","Cn","Nh","Fl","Mc","Lv","Ts","Og"};
    const char *old[] = {"Uun","Uuu","Uub","Uut","Uuq","Uup","Uuh","Uus","Uuo"};
    TPerTab pt;
    for (int i = 0; i < 9; i++) {
      string t = string(iupac[i]) + "/" + old[i];
      check(pt.atomicSymbol(110 + i) == iupac[i], t + ": table symbol");
      check(pt.atomicNumber(iupac[i]) == 110 + i, t + ": Z from IUPAC symbol");
      check(pt.atomicNumber(old[i]) == 110 + i, t + ": Z from old symbol");
      check(TPerTab::mixedCase(string("UU") + (char)toupper(old[i][2]))
            == iupac[i], t + ": mixedCase maps old symbol");
    }
    Fragment *frag = load(dir + "/old_symbols.xyz", "XYZ");
    if (frag) {
      check(frag->numAtoms() == 3, "old_symbols.xyz: 3 atoms");
      if (frag->numAtoms() == 3) {
        check(frag->atomRef(0)->atomicNumber() == 110
              && frag->atomRef(1)->atomicNumber() == 118
              && frag->atomRef(2)->atomicNumber() == 117,
              "old_symbols.xyz: Z 110, 118, 117");
        check(string(frag->atomRef(0)->atomicSymbol()) == "Ds"
              && string(frag->atomRef(1)->atomicSymbol()) == "Og",
              "old_symbols.xyz: symbols come out IUPAC");
      }
      delete frag;
    }
  }

  {
    // Atoms added without a parent or an edited residue to a structure
    // with residues must not be dropped (#1258): the copies below are what
    // symmetry generation and Fragment::absorbAtoms hand to addAtom.
    string tag = "181L addAtom";
    Fragment *frag = load(dir + "/181L.pdb", "PDB");
    if (frag) {
      int n0 = frag->numAtoms();
      size_t r0 = frag->numResidues();
      vector<TAtm*> src;
      for (int i = 0; i < n0; i++) src.push_back(frag->atomRef(i));
      for (TAtm *a : src) frag->addAtom(new TAtm(*a), (TAtm*)0);
      check(frag->numAtoms() == 2 * n0, tag + ": atoms doubled ("
            + to_string(frag->numAtoms()) + " of " + to_string(2 * n0) + ")");
      check(frag->numResidues() == 2 * r0, tag + ": one new residue per "
            "copied residue (" + to_string(frag->numResidues()) + " of "
            + to_string(2 * r0) + ")");
      vector<Residue*> res = frag->residues();
      set<Residue*> known(res.begin(), res.end());
      bool owned = true;
      for (int i = 0; i < frag->numAtoms(); i++)
        if (known.count(frag->atomRef(i)->getResidue()) == 0) owned = false;
      check(owned, tag + ": every atom has a residue of the fragment");
      bool names = frag->numAtoms() == 2 * n0;
      for (int i = 0; names && i < n0; i++)
        if (frag->atomRef(i)->getResidue()->name()
            != frag->atomRef(n0 + i)->getResidue()->name()) names = false;
      check(names, tag + ": copies keep the residue names");
      delete frag;
    }
  }

  // Coarse-grained files (#1202): beads by the topology beside the file, by
  // names without one, and the plain atomistic file as before.
  {
    const string m = dir + "/martini";
    for (const char* ext : {"gro", "pdb"}) {
      const string t = string("martini ") + ext;
      for (int withTop = 1; withTop >= 0; withTop--) {
        const string path = m + (withTop ? "" : "/notop") + "/popc." + ext;
        Fragment *frag = load(path, ext[1] == 'r' ? "GRO" : "PDB");
        if (!frag) continue;
        const string tag = t + (withTop ? " with topology" : " by names");
        const string said = BeadFile::apply(*frag, path);
        check(!said.empty() && said.find("not elements") != string::npos, tag + ": says what it decided");
        check(frag->numAtoms() == 14 && frag->numBeads() == 14, tag + ": 14 beads");
        check(frag->atomRef(4)->atomicNumber() == 0 && STLUtil::trim(frag->atomRef(4)->atomName()) == "C1A",
              tag + ": C1A is a bead and keeps its name");
        check(frag->atomRef(13)->isBead() && STLUtil::trim(frag->atomRef(13)->atomName()) == "W", tag + ": W is a bead");
        check(withTop ? frag->numBonds() == 11 : frag->numBonds() == 0,
              tag + ": bonds " + to_string(frag->numBonds()));
        const BeadType& q = BeadTypes::get(frag->atomRef(0)->bead());
        check(q.radius > 2 && q.color == "#ff8000", tag + ": choline bead size and colour");
        if (withTop) check(BeadTypes::get(frag->atomRef(4)->bead()).name == "C1", tag + ": type from the topology");
        if (ext[1] == 'r') {
          ostringstream out;
          frag->dumpGRO(out);
          istringstream in(out.str());
          Fragment back;
          check(back.restoreGRO(in, false), tag + ": written .gro reads back");
          bool same = back.numAtoms() == 14;
          ifstream orig(path.c_str());
          string a, b;
          getline(orig, a); getline(orig, a);
          istringstream inAgain(out.str());
          getline(inAgain, b); getline(inAgain, b);
          for (int i = 0; same && i < 14; i++) {
            getline(orig, a); getline(inAgain, b);
            same = a.substr(5, 10) == b.substr(5, 10);
          }
          check(same, tag + ": .gro round trip keeps residue and atom names");
        } else {
          ostringstream out;
          frag->dumpPDB(out, false);
          check(out.str().find(" NC3  POPC") != string::npos && out.str().find(" C1A  POPC") != string::npos,
                tag + ": written .pdb keeps the names");
        }
        delete frag;
      }
    }
    // The topology in files it includes, with comments and "[atoms]" without spaces.
    if (Fragment *frag = load(m + "/included/popc.gro", "GRO")) {
      const string said = BeadFile::apply(*frag, m + "/included/popc.gro");
      check(said.find("taken from topol.top") != string::npos, "martini includes: the topology is used: " + said);
      check(frag->numBeads() == 14 && frag->numBonds() == 11, "martini includes: 14 beads, 11 bonds");
      const BeadType& q = BeadTypes::get(frag->atomRef(0)->bead());
      check(q.name == "Q1" && q.color == "#3050f8", "martini includes: choline has the colour of its type");
      delete frag;
    }
    // A LAMMPS data file: types become beads, bonds come from the file.
    {
      ifstream in((m + "/melt.data").c_str());
      Fragment frag;
      check(BeadFile::readLammpsData(in, frag), "melt.data reads");
      check(frag.numAtoms() == 4 && frag.numBeads() == 4 && frag.numBonds() == 3, "melt.data: 4 beads, 3 bonds");
      check(frag.atomRef(0)->bead() != frag.atomRef(1)->bead() && frag.atomRef(0)->bead() == frag.atomRef(3)->bead(),
            "melt.data: two bead types");
      const BeadType& t = BeadTypes::get(frag.atomRef(1)->bead());
      check(t.name == "bead" && fabs(t.radius - 0.485) < 0.01, "melt.data: name and half a bond as radius");
      Fragment notData;
      istringstream junk("title\nnothing here\n");
      check(!BeadFile::readLammpsData(junk, notData), "a file that is no data file is refused");
      for (const char* type : {"-8", "0", "2"}) {
        Fragment none;
        istringstream bad(string("title\n1 atoms\n1 atom types\n\nAtoms # atomic\n\n1 ") + type + " 0 0 0\n");
        check(!BeadFile::readLammpsData(bad, none) && none.numAtoms() == 0,
              string("an atom of type ") + type + " where the file counts one type is refused");
      }
    }
    // An atomistic water, a protein and a stored gro: nothing changes.
    for (const string& f : {m + "/popc_plain_water.gro", dir + "/layer_water_ions.gro"}) {
      if (Fragment *frag = load(f, "GRO")) {
        BeadFile::apply(*frag, f);
        check(frag->numBeads() == 0 && frag->numAtoms() > 0, "atomistic " + f.substr(f.rfind('/') + 1) + " stays atoms");
        delete frag;
      }
    }
    if (Fragment *frag = load(dir + "/glycine.pdb", "PDB")) {
      const string before = frag->atomRef(0)->atomicSymbol();
      BeadFile::apply(*frag, dir + "/glycine.pdb");
      check(frag->numBeads() == 0 && frag->atomRef(0)->atomicSymbol() == before, "glycine.pdb stays atoms");
      delete frag;
    }
  }

  cout << (failures ? "FAILED" : "PASSED") << " (" << failures
       << " failures)" << endl;
  return failures ? 1 : 0;
}
