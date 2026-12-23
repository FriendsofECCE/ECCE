// The site labels of a CIF stay with the atoms through a saved structure
// (#699): site operations choose by them after the calculation is reopened.
#include "tdat/CifIO.H"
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
  return bad ? 1 : 0;
}
