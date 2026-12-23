#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include "util/MdSystem.H"

bool readMdSystem(const std::string& path, const std::string& traj, MdSystem& sys,
                  std::string& error)
{
  sys = MdSystem();
  sys.source.path = traj;
  std::ifstream in(path.c_str());
  std::string line, key;
  int version = 0;
  if (!in || !(in >> key >> version) || key != "ecce-mdsystem" || version != 1) {
    error = path + " is not a description of a run (ecce-mdsystem 1)";
    return false;
  }
  std::getline(in, line);

  struct Row { MdTopology::Atom atom; long first; std::string kind; int index; };
  std::vector<Row> rows;
  std::map<long, int> firstOf;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    if (!(ls >> key) || key[0] == '#') continue;
    bool ok = true;
    if (key == "atom") {
      long id, mol;
      std::string element;
      Row r;
      ok = !!(ls >> id >> r.atom.type >> element >> r.atom.mass >> mol >> r.kind) && r.atom.mass >= 0;
      r.atom.name = r.atom.type;
      r.index = (int)rows.size();
      r.first = firstOf.insert({mol, r.index}).first->second;
      rows.push_back(r);
    } else if (key == "units") {
      ok = !!(ls >> key) && (key == "physical" || key == "reduced");
      sys.reduced = key == "reduced";
    } else if (key == "length") ok = !!(ls >> sys.source.length);
    else if (key == "velocity") ok = !!(ls >> sys.source.velocity);
    else if (key == "time") ok = !!(ls >> sys.source.time);
    else if (key == "step") ok = !!(ls >> sys.source.step);
    else if (key == "temperature") ok = !!(ls >> sys.refT);
    else ok = false;
    if (!ok) { error = path + ": cannot read the line " + line; return false; }
  }
  if (rows.empty()) { error = path + " has no atoms"; return false; }

  //  A topology has the atoms of a molecule together, in one order per kind.
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    return a.first != b.first ? a.first < b.first : a.atom.type < b.atom.type;
  });
  bool moved = false;
  for (size_t i = 0; i < rows.size(); i++) moved = moved || rows[i].index != (int)i;
  if (moved) for (const Row& r : rows) sys.source.order.push_back(r.index);

  for (size_t i = 0; i < rows.size(); ) {
    MdTopology::MolType mol;
    mol.name = rows[i].kind;
    double total = 0;
    size_t j = i;
    for (; j < rows.size() && rows[j].first == rows[i].first; j++) {
      mol.atoms.push_back(rows[j].atom);
      total += rows[j].atom.mass;
    }
    i = j;
    if (total <= 0) { error = path + ": no mass for " + mol.name; return false; }
    const MdTopology::MolType *known = sys.top.find(mol.name);
    bool same = !known || known->atoms.size() == mol.atoms.size();
    for (size_t k = 0; known && same && k < mol.atoms.size(); k++)
      same = known->atoms[k].type == mol.atoms[k].type;
    if (!same) { error = path + ": two different molecules are called " + mol.name; return false; }
    if (!known) sys.top.types.push_back(mol);
    if (sys.top.molecules.empty() || sys.top.molecules.back().type != mol.name)
      sys.top.molecules.push_back(MdTopology::Entry{mol.name, 0});
    sys.top.molecules.back().count++;
  }
  return true;
}
