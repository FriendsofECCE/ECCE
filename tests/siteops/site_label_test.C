// The site labels of a CIF stay with the atoms through a saved structure
// (#699): site operations choose by them after the calculation is reopened.
#include "tdat/CifIO.H"
#include "tdat/SiteOps.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "util/STLUtil.H"

#include <cstdio>
#include <sstream>

static const char* CIF =
  "data_test\n_cell_length_a 4.0\n_cell_length_b 5.0\n_cell_length_c 6.0\n"
  "_cell_angle_alpha 90\n_cell_angle_beta 90\n_cell_angle_gamma 90\n"
  "_symmetry_space_group_name_H-M 'P 1'\nloop_\n_atom_site_label\n"
  "_atom_site_type_symbol\n_atom_site_fract_x\n_atom_site_fract_y\n"
  "_atom_site_fract_z\nAl1 Al 0.1 0.1 0.1\nAl2 Al 0.5 0.5 0.1\nO12 O 0.5 0.1 0.6\n";

static std::string labels(Fragment& f)
{
  std::string s;
  for (size_t i = 0; i < f.numAtoms(); i++)
    s += STLUtil::trim(f.atomRef((int)i)->atomName()) + " ";
  return s;
}

int main()
{
  int bad = 0;
  auto check = [&](bool ok, const char* what) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) bad++;
  };
  Fragment f;
  std::istringstream in(CIF);
  check(CifIO::read(f, in, false), "the CIF is read");
  const std::string first = labels(f);
  check(first.find("Al1 ") != std::string::npos && first.find("O12 ") != std::string::npos,
        "the atoms have their site labels");
  std::ostringstream out;
  f.dumpMVM(out);
  Fragment g;
  std::istringstream back(out.str());
  check(g.restoreMVM(back, 1.0, false) && g.numAtoms() == f.numAtoms(), "saved and read again");
  check(labels(g) == first, "with the same labels");
  Fragment plain;
  const double x[3] = {0, 0, 0};
  plain.addAtom("O", x);
  std::ostringstream none;
  plain.dumpMVM(none);
  check(none.str().find("site_label_list") == std::string::npos, "a molecule writes none");

  // Labels longer than the 4 characters of an atom name stay apart.
  static const char* LONG =
    "data_t\n_cell_length_a 10\n_cell_length_b 10\n_cell_length_c 10\n"
    "_cell_angle_alpha 90\n_cell_angle_beta 90\n_cell_angle_gamma 90\n"
    "_symmetry_space_group_name_H-M 'P 1'\nloop_\n_atom_site_label\n"
    "_atom_site_type_symbol\n_atom_site_fract_x\n_atom_site_fract_y\n"
    "_atom_site_fract_z\nOW101 O 0.1 0.1 0.1\nOW102 O 0.6 0.6 0.6\n";
  Fragment w;
  std::istringstream win(LONG);
  check(CifIO::read(w, win, false), "the long-label CIF is read");
  check(w.atomRef(0)->siteLabel() == "OW101" && w.atomRef(1)->siteLabel() == "OW102",
        "the whole labels are kept");
  TAtm copy(*w.atomRef(1));
  check(copy.siteLabel() == "OW102", "a copied atom keeps its label");
  std::ostringstream wout;
  w.dumpMVM(wout);
  Fragment w2;
  std::istringstream wback(wout.str());
  check(w2.restoreMVM(wback, 1.0, false) && w2.numAtoms() == 2 &&
        w2.atomRef(0)->siteLabel() == "OW101" && w2.atomRef(1)->siteLabel() == "OW102",
        "saved and read again with whole labels");
  std::vector<siteops::Atom> atoms(2);
  for (int i = 0; i < 2; i++) {
    atoms[i].symbol = "O";
    atoms[i].label = w2.atomRef(i)->siteLabel();
    for (int k = 0; k < 3; k++) atoms[i].xyz[k] = w2.atomRef(i)->coordinates()[k];
  }
  check(siteops::matches(atoms[0], "OW101") && !siteops::matches(atoms[1], "OW101") &&
        siteops::matches(atoms[1], "ow102"), "OW101 and OW102 are chosen apart");

  // The site history goes with the structure.
  w.addSiteHistory("Replaced 1 of 2 OW101 by S, spread, seed 1 => pbc sites replace sites=OW101 new=S n=1 spread=on seed=1");
  std::ostringstream hout;
  w.dumpMVM(hout);
  Fragment h;
  std::istringstream hin(hout.str());
  check(h.restoreMVM(hin, 1.0, false) && h.siteHistory().size() == 1 &&
        h.siteHistory()[0] == w.siteHistory()[0], "the history is saved and read again");
  Fragment h2;
  h2 = h;
  check(h2.siteHistory().size() == 1, "and copied with the structure");
  return bad ? 1 : 0;
}
