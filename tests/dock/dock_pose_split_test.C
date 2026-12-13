// The Poses panel must pick the ligand ai.vina docked (#1337).  The pose
// geometry carries elements and coordinates only; the stored input carries the
// residues.  Real 1iep has crystal waters, a Cl- ion and the inhibitor STI, so
// the element-and-size fallback and the residue-aware split can differ.
// 1iep alone happens to agree (the fallback drops waters and the ion by size),
// so a glycerol additive, a smaller non-polymer, is appended: the fallback
// takes the smallest molecule, the job's rule takes the largest (#962).
#include "dock/DockSplit.H"

#include <iostream>

int main(int argc, char** argv)
{
  std::string pdb = std::string(argc > 1 ? argv[1] : ".") + "/tests/dock/fixtures/1iep.pdb";
  std::vector<DockSplitAtom> input;
  std::string err;
  // The fixture is in the repository, so a missing one is a broken checkout,
  // not an environment this test cannot run in.  Skipping here would report
  // success for a test that never ran.
  if (!DockSplit::readPdb(pdb, input, err)) {
    std::cout << "FAIL: " << pdb << ": " << err << "\n";
    return 1;
  }

  const double gol[6][3] = {{0,0,0},{1.5,0,0},{3,0,0},{-.7,1.2,0},{1.5,1.4,0},{3.7,1.2,0}};
  const char* golEl[6] = {"C", "C", "C", "O", "O", "O"};
  for (int i = 0; i < 6; i++) {
    DockSplitAtom a;
    a.element = golEl[i];
    a.x = gol[i][0] + 60; a.y = gol[i][1] + 60; a.z = gol[i][2] + 60;
    a.resName = "GOL"; a.resNum = "900"; a.chain = "A";
    input.push_back(a);
  }

  // What ai.vina / ecce-docksplit split out of the stored input.
  DockSplitResult job = DockSplit::split(input, "");
  if (!job.ok) { std::cout << "FAIL job split: " << job.error << "\n"; return 1; }
  std::cout << "job ligand: " << DockSplit::ranges(job.ligand) << " (" << job.ligand.size() << " atoms)\n";

  std::vector<DockSplitAtom> pose = input;   // what a pose Geometry carries
  for (DockSplitAtom& a : pose) a.resName = a.resNum = a.chain = "";

  int bad = 0;
  DockSplitResult old = DockSplit::split(pose, "");
  std::cout << "no residues: " << (old.ok ? DockSplit::ranges(old.ligand) : old.error) << "\n";
  if (old.ok && old.ligand == job.ligand) {
    std::cout << "FAIL: the fixture does not expose the disagreement\n";
    bad++;
  }

  std::vector<DockSplitAtom> panel = pose;
  if (!DockSplit::applyResidues(panel, input)) { std::cout << "FAIL: residues not applied\n"; bad++; }
  DockSplitResult got = DockSplit::split(panel, "");
  std::cout << "with residues: " << (got.ok ? DockSplit::ranges(got.ligand) : got.error) << "\n";
  if (!got.ok || got.ligand != job.ligand) { std::cout << "FAIL: panel ligand differs from the job's\n"; bad++; }

  // A fragment that is not these atoms (added protons) must be refused.
  std::vector<DockSplitAtom> shorter(input.begin(), input.end() - 1), other = pose;
  if (DockSplit::applyResidues(other, shorter) || other[0].resName != "") {
    std::cout << "FAIL: a different atom count was accepted\n"; bad++;
  }
  // Poses with added protons (an extra H after atom 1) are not the input's
  // atoms: refused, and the reason is reported rather than silent.
  std::vector<DockSplitAtom> proto = pose, before = pose;
  DockSplitAtom h; h.element = "H";
  proto.insert(proto.begin() + 1, h);
  std::string why;
  if (DockSplit::applyResidues(proto, input, &why) || why.find("atom count") == std::string::npos) {
    std::cout << "FAIL: protonated poses not refused with a reason: '" << why << "'\n"; bad++;
  } else std::cout << "refused: " << why << "\n";
  std::vector<DockSplitAtom> swapped = pose;
  swapped[3].element = swapped[3].element == "C" ? "N" : "C";
  why.clear();
  if (DockSplit::applyResidues(swapped, input, &why) || why.find("atom 4") == std::string::npos) {
    std::cout << "FAIL: an element mismatch is not reported: '" << why << "'\n"; bad++;
  }
  // A stored Ligand atoms range still wins over the inference.
  DockSplitResult stored = DockSplit::split(panel, "1-5");
  if (!stored.ok || DockSplit::ranges(stored.ligand) != "1-5") { std::cout << "FAIL: stored range lost\n"; bad++; }

  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
