// SPDX-License-Identifier: ECL-2.0
// ecce-se FILE.sein            an input file (input.hpp), as ECCE writes it
// ecce-se FILE.xyz [--chrg N] [--uhf N] [--etemp K] [--grad] [--opt [normal|tight]] [--hess]
//          [--ecce] [--xyz FILE] [--no-multipoles] [--no-dispersion]
#include "gfn2.hpp"
#include "../qm/cavity.hpp"
#include "input.hpp"
#include "run.hpp"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) try {
  using namespace eccextb;
  std::string file;
  int charge = 0, unpaired = -1;
  Options opt;
  RunOptions run;
  bool report = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const auto value = [&] {
      if (i + 1 >= argc) throw std::runtime_error(a + " needs a value");
      return std::string(argv[++i]);
    };
    if (a == "--chrg") charge = std::stoi(value());
    else if (a == "--uhf") unpaired = std::stoi(value());
    else if (a == "--etemp") opt.temperature = std::stod(value());
    else if (a == "--grad") opt.gradient = true;
    else if (a == "--solvent") {
      opt.solvent = value();
      if (!qm::solvent_epsilon(opt.solvent, opt.epsilon)) throw std::runtime_error("the solvent is " + qm::solvent_names());
    } else if (a == "--epsilon") {
      opt.solvent = "epsilon";
      if (!((opt.epsilon = std::stod(value())) >= 1)) throw std::runtime_error("epsilon is 1 or more");
    } else if (a == "--cavity-points") opt.cavityPoints = std::stoi(value());
    else if (a == "--opt") {
      report = run.optimize = true;
      if (i + 1 < argc && (!std::strcmp(argv[i + 1], "tight") || !std::strcmp(argv[i + 1], "normal")))
        run.convergence = argv[++i];
    } else if (a == "--hess") report = run.frequencies = true;
    else if (a == "--conf") {
      report = run.conformers = true;
      if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) run.search.window = std::stod(argv[++i]);
    } else if (a == "--tautomerize") {
      report = run.tautomerize = true;
      if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) run.tautomerWindow = std::stod(argv[++i]);
    } else if (a == "--protonate") {
      report = run.protonate = true;
      if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) run.protonationWindow = std::stod(argv[++i]);
    } else if (a == "--solvate") {
      report = run.solvate = true;
      if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) run.shellCount = std::stoi(argv[++i]);
    } else if (a == "--shell-solvent") run.shellSolvent = value();
    else if (a == "--starts") run.search.starts = std::stoi(value());
    else if (a == "--ecce") report = true;  // a single point in the form of --opt and --hess
    else if (a == "--xyz") run.xyzFile = value();
    else if (a == "--no-multipoles") opt.multipoles = false;
    else if (a == "--no-dispersion") opt.dispersion = false;
    else if (a[0] != '-' && file.empty()) file = a;
    else throw std::runtime_error("unknown option " + a);
  }
  if (file.empty()) throw std::runtime_error("usage: ecce-se FILE.sein, or ecce-se FILE.xyz [--chrg N] [--uhf N] [--solvent NAME] [--epsilon X] [--grad] [--opt [tight]] [--hess] [--conf [KJ/MOL]] [--protonate [KJ/MOL]] [--tautomerize [KJ/MOL]] [--solvate [N] [--shell-solvent NAME]] [--starts N] [--xyz OUT.xyz]");
  Molecule mol;
  if (isInputFile(file)) {
    if (argc != 2) throw std::runtime_error("an input file takes no other options");
    mol = readInput(file, opt, run);
    report = true;
  } else {
    mol = readXyz(file);
    mol.charge = charge;
    mol.unpaired = unpaired;
  }
  if (report) return runAndReport(mol, opt, run, std::cout);
  const Result r = singlePoint(mol, opt);
  const Energies& e = r.e;
  std::printf("%-22s %18.12f Eh\n", "total energy", e.total());
  std::printf("%-22s %18.12f Eh\n", "SCC energy", e.electronic());
  std::printf("%-22s %18.12f Eh\n", "isotropic ES", e.isotropic);
  std::printf("%-22s %18.12f Eh\n", "anisotropic ES", e.anisotropic);
  std::printf("%-22s %18.12f Eh\n", "anisotropic XC", e.anisotropicXC);
  std::printf("%-22s %18.12f Eh\n", "dispersion", e.dispersion);
  if (opt.epsilon > 0) std::printf("%-22s %18.12f Eh\n", "solvation", e.solvation);
  std::printf("%-22s %18.12f Eh\n", "repulsion energy", e.repulsion);
  std::printf("%-22s %18.12f eV\n", "HOMO-LUMO gap", r.gap * kHartreeInEV);
  std::printf("%-22s %d\n", "iterations", r.iterations);
  std::printf("atomic charges\n");
  for (int i = 0; i < mol.size(); ++i) std::printf("%4d %12.8f\n", mol.z[i], r.charges[i]);
  if (opt.gradient) {
    std::printf("gradient (Eh/bohr)\n");
    for (int i = 0; i < mol.size(); ++i)
      std::printf("%4d %18.12f %18.12f %18.12f\n", mol.z[i], r.gradient(0, i), r.gradient(1, i),
                  r.gradient(2, i));
  }
  if (!r.converged) {
    std::fprintf(stderr, "ecce-se: the charges did not converge\n");
    return 2;
  }
  return 0;
} catch (const std::exception& e) {
  std::fprintf(stderr, "ecce-se: %s\n", e.what());
  return 1;
}
