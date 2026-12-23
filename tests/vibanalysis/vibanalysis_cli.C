// Command-line front end of VibAnalysis (#367): reads a modes file, prints
// one line per mode.  tests/vibanalysis/run_tests.py writes the file from
// real code output and checks the lines against textbook assignments.
//
//   N                          atoms
//   <element> x y z            N lines, Angstrom
//   bonds B                    optional bond list: 0-based a b order
//   modes M
//   <freq>                     then N lines "dx dy dz", per mode
//   masses                     optional, N numbers, amu
//   hessian K                  optional, K numbers, hartree/bohr^2: 3N x 3N, or
//                              the upper triangle row by row
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "tdat/VibAnalysis.H"
#include "tdat/VibPed.H"

int main(int argc, char **argv)
{
   if (argc < 2) { std::cerr << "usage: vibanalysis_cli <modes-file>\n"; return 2; }
   std::ifstream f(argv[1]);
   VibInput in;
   size_t n = 0;
   f >> n;
   for (size_t i = 0; i < n; i++) {
      std::string el; double x, y, z;
      f >> el >> x >> y >> z;
      in.elements.push_back(el);
      in.coords.push_back(x); in.coords.push_back(y); in.coords.push_back(z);
   }
   std::string word;
   std::vector<double> masses, hessian;
   while (f >> word) {
      if (word == "bonds") {
         size_t nb; f >> nb;
         for (size_t i = 0; i < nb; i++) {
            VibBond b; f >> b.a >> b.b >> b.order;
            in.bonds.push_back(b);
         }
      } else if (word == "masses" || word == "hessian") {
         std::vector<double>& v = word == "masses" ? masses : hessian;
         size_t k = n;
         if (word == "hessian") f >> k;
         v.resize(k <= 9*n*n ? k : 0);
         for (size_t i = 0; i < v.size(); i++) f >> v[i];
      } else if (word == "modes") {
         size_t nm; f >> nm;
         for (size_t m = 0; m < nm; m++) {
            double fr; f >> fr;
            in.freqs.push_back(fr);
            std::vector<double> d(3*n);
            for (size_t k = 0; k < 3*n; k++) f >> d[k];
            in.modes.push_back(d);
         }
      }
   }
   if (!f.eof() && f.fail() && in.modes.empty() && hessian.empty()) { std::cerr << "bad modes file\n"; return 2; }

   //  "ped": potential energy distribution (#486) from the Hessian; without
   //  one the reason, then the composition that needs no Hessian.
   if (argc > 2 && std::string(argv[2]) == "ped") {
      VibPedResult r;
      if (VibPed::compute(in, masses, hessian, r)) {
         std::printf("ncoords\t%d\ncoords", r.ncoords);
         for (size_t i = 0; i < r.names.size(); i++) std::printf("\t%s", r.names[i].c_str());
         std::printf("\nmembers");
         for (size_t i = 0; i < r.members.size(); i++) std::printf("\t%d", r.members[i]);
         std::printf("\n");
         //  mode, cm-1, kind, cross terms, then one share per coordinate
         for (size_t m = 0; m < r.modes.size(); m++) {
            const VibPedMode& v = r.modes[m];
            std::printf("%zu\t%.3f\t%s\t%.2f", m + 1, v.freq,
                        v.rigid ? "rigid" : v.imaginary ? "imaginary" : "real", v.cross);
            for (size_t i = 0; i < v.percent.size(); i++) std::printf("\t%.2f", v.percent[i]);
            std::printf("\n");
         }
         return 0;
      }
      std::printf("message\t%s\n", r.message.c_str());
      if (in.modes.empty()) return 1;
      argc = 3;
   }

   //  "comp [a-b[-c[-d]] ...]" (1-based atoms): mode composition (#486) over
   //  those coordinates, or the automatic set.
   if (argc > 2 && (std::string(argv[2]) == "comp" || std::string(argv[2]) == "ped")) {
      std::vector<VibCoordSpec> chosen;
      for (int i = 3; i < argc; i++) {
         VibCoordSpec c = { 0, { -1, -1, -1, -1 } };
         std::istringstream is(argv[i]);
         int a; char dash;
         while (c.n < 4 && is >> a) { c.at[c.n++] = a - 1; is >> dash; }
         chosen.push_back(c);
      }
      VibComposition comp;
      //  ECCE_COMP_PANEL=1: the Composition window's set (with torsions);
      //  ECCE_COMP_CH=1 also the bends that move a hydrogen on carbon.
      if (!VibAnalysis::composition(in, chosen, std::vector<int>(), comp,
                                    getenv("ECCE_COMP_PANEL") != 0, getenv("ECCE_COMP_CH") != 0)) {
         std::cerr << "no composition\n"; return 1;
      }
      std::printf("coords");
      for (size_t i = 0; i < comp.names.size(); i++) std::printf("\t%s", comp.names[i].c_str());
      std::printf("\n");
      for (size_t m = 0; m < comp.percent.size(); m++) {
         std::printf("%zu\t%.2f", m + 1, in.freqs[m]);
         for (size_t i = 0; i < comp.percent[m].size(); i++)
            std::printf("\t%.2f", comp.percent[m][i]);
         std::printf("\n");
      }
      return 0;
   }

   //  "sel a b c ...": share of each mode in that part of the molecule (#486).
   if (argc > 2 && std::string(argv[2]) == "sel") {
      std::vector<int> atoms;
      for (int i = 3; i < argc; i++) atoms.push_back(atoi(argv[i]) - 1);
      std::vector<double> share;
      std::string label;
      if (!VibAnalysis::selectionShare(in, atoms, share, label)) {
         std::cerr << "no selection share\n"; return 1;
      }
      std::printf("label\t%s\n", label.c_str());
      for (size_t m = 0; m < share.size(); m++)
         std::printf("%zu\t%.2f\t%.2f\n", m + 1, in.freqs[m], share[m]);
      return 0;
   }

   VibResult r;
   if (!VibAnalysis::analyse(in, r)) { std::cerr << "analysis failed\n"; return 1; }
   std::printf("group %s\n", r.group.empty() ? "-" : r.group.c_str());
   if (!r.note.empty()) std::printf("note %s\n", r.note.c_str());
   for (size_t m = 0; m < r.modes.size(); m++) {
      const VibModeInfo& v = r.modes[m];
      std::printf("%zu\t%.2f\t%s\t%s\t%s\t%s\t%s\n", m + 1, in.freqs[m],
                  v.irrep.empty() ? "-" : v.irrep.c_str(),
                  v.activityKnown ? (v.ir ? "IR" : "-") : "?",
                  v.activityKnown ? (v.raman ? "Raman" : "-") : "?",
                  v.label.empty() ? "-" : v.label.c_str(),
                  v.detail.c_str());
   }
   return 0;
}
