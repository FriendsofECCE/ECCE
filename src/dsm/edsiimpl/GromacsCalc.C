#include <array>
#include <cstdio>
#include <sstream>
#include <memory>
#include <vector>

#include "dsm/GromacsCalc.H"
#include "dsm/ChemistryTask.H"
#include "dsm/EDSI.H"
#include "dsm/EDSIFactory.H"
#include "dsm/JCode.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "tdat/ClusterCut.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"

using std::string;
using std::vector;

namespace {

bool readUrl(const EcceURL& url, string& text)
{
  EDSI* edsi = EDSIFactory::getEDSI(url);
  if (!edsi) return false;
  std::ostringstream os;
  bool ok = edsi->getDataSet(os);
  delete edsi;
  text = os.str();
  return ok && !text.empty();
}

// Stored as the Inputs tab stores an attached file: same name replaces.
bool putInput(TaskJob* run, const string& name, const string& text)
{
  std::istringstream in(text);
  run->putInputFile(name, 0);
  return run->putInputFile(name, &in);
}

bool isOutput(const EcceURL& u)
{
  return u.toString().find("/Outputs/") != string::npos;
}

// The latest .gro of the run among its inputs or among its outputs.
EcceURL latestGro(TaskJob* run, bool outputs)
{
  vector<EcceURL> all = run->getDataFiles(JCode::RESTART_OUTPUT), pick;
  for (size_t i = 0; i < all.size(); i++)
    if (isOutput(all[i]) == outputs) pick.push_back(all[i]);
  return pick.empty() ? EcceURL() : run->getLatestDataFile(pick);
}

Fragment* groFragment(const string& text)
{
  if (text.empty()) return 0;
  std::istringstream in(text);
  Fragment* f = new Fragment;
  if (f->restoreGRO(in, true) && f->numAtoms() > 0) return f;
  delete f;
  return 0;
}

}  // namespace

namespace GromacsCalc {

bool isRun(const Resource* r)
{
  return r && r->getContentType() == ResourceDescriptor::CT_MDRUN;
}

EcceURL startGro(TaskJob* run)
{
  return run ? latestGro(run, false) : EcceURL();
}

vector<EcceURL> startFile(TaskJob* t, JCode::CodeFileType type, bool ownTask,
                          const string& resultName)
{
  vector<EcceURL> all = t->getDataFiles(type);
  vector<EcceURL> inputs, results, named;
  for (size_t i = 0; i < all.size(); i++) {
    if (!isOutput(all[i])) {
      inputs.push_back(all[i]);
    } else {
      results.push_back(all[i]);
      if (!resultName.empty() && all[i].getFilePathTail() == resultName)
        named.push_back(all[i]);
    }
  }
  vector<EcceURL> pool = ownTask ? inputs
                       : !named.empty() ? named
                       : !inputs.empty() ? inputs : results;
  vector<EcceURL> pick;
  // getLatestDataFile picks by trailing digits, so only within one kind.
  if (!pool.empty()) pick.push_back(t->getLatestDataFile(pool));
  return pick;
}

EcceURL finalGroUrl(TaskJob* run)
{
  return run ? latestGro(run, true) : EcceURL();
}

string finalGro(TaskJob* run)
{
  string text;
  if (!run) return text;
  EcceURL u = latestGro(run, true);
  if (u.toString().empty() || !readUrl(u, text)) text.clear();
  return text;
}

Fragment* finalFragment(TaskJob* run)
{
  if (!run) return 0;
  if (Fragment* f = groFragment(finalGro(run))) return f;
  string text;
  EcceURL u = startGro(run);
  if (!u.toString().empty() && readUrl(u, text))
    if (Fragment* f = groFragment(text)) return f;
  ChemistryTask* ct = dynamic_cast<ChemistryTask*>(run);
  return ct ? ct->fragment() : 0;
}

Fragment* clusterFragment(const Fragment& frag, int centre, double radius,
                          string& why)
{
  Fragment& f = const_cast<Fragment&>(frag);
  if (centre < 1 || centre > (int)f.numAtoms()) {
    why = "atom " + std::to_string(centre) + " is not in the structure, which "
          "has " + std::to_string(f.numAtoms()) + " atoms";
    return 0;
  }
  if (radius <= 0) {
    why = "the radius of the cluster must be larger than 0";
    return 0;
  }
  LatticeDef* lattice = f.getLattice();
  if (!lattice) {
    why = "the structure has no box to cut a cluster from";
    return 0;
  }
  std::array<std::array<double,3>,3> cell;
  vector<MPoint>* vec = lattice->toVectors();
  for (int k = 0; k < 3; ++k) {
    cell[k][0] = (*vec)[k].x();
    cell[k][1] = (*vec)[k].y();
    cell[k][2] = (*vec)[k].z();
  }
  delete vec;
  vector<string> symbols;
  vector<std::array<double,3> > xyz;
  for (size_t i = 0; i < f.numAtoms(); ++i) {
    TAtm* a = f.atomRef(i);
    const double* p = a->coordinates();
    symbols.push_back(a->atomicSymbol());
    xyz.push_back(std::array<double,3>{{p[0], p[1], p[2]}});
  }
  ClusterOptions opt;
  opt.radius = radius;
  opt.whole = ClusterOptions::WholeMolecules;
  opt.cap = ClusterOptions::CapNone;
  vector<ClusterAtom> cut = cutCluster(symbols, xyz, cell, xyz[centre - 1], opt);
  if (cut.empty()) {
    why = "the cluster holds no atoms";
    return 0;
  }
  Fragment* out = new Fragment;
  for (size_t i = 0; i < cut.size(); ++i)
    out->addAtom(cut[i].symbol, cut[i].xyz);
  out->addCovalentBonds();
  return out;
}

bool replaceCoordinates(const string& gro, const Fragment& frag, string& out,
                        string& why)
{
  Fragment* old = groFragment(gro);
  if (!old) {
    why = "the run's .gro file cannot be read";
    return false;
  }
  const int n = old->numAtoms();
  Fragment& f = const_cast<Fragment&>(frag);
  if ((int)f.numAtoms() != n) {
    why = "the structure has " + std::to_string(f.numAtoms()) +
          " atoms and the run's .gro " + std::to_string(n) +
          "; the coordinates can only replace those of the same atoms in "
          "the same order";
    delete old;
    return false;
  }
  for (int i = 0; i < n; i++) {
    const string a = old->atomRef(i)->atomicSymbol();
    const string b = f.atomRef(i)->atomicSymbol();
    // "X": a .gro atom name the element rules do not know; trust the order.
    if (a != "X" && a != b) {
      why = "atom " + std::to_string(i + 1) + " is " + a +
            " in the run's .gro and " + b + " in the structure; the atoms "
            "must be the same and in the same order";
      delete old;
      return false;
    }
  }
  delete old;

  std::istringstream in(gro);
  std::ostringstream os;
  string line;
  std::getline(in, line);
  os << line << "\n";
  std::getline(in, line);
  os << line << "\n";
  for (int i = 0; i < n; i++) {
    std::getline(in, line);
    // Same field width and precision as the file (restoreGRO's rule).
    size_t d1 = line.find('.', 20);
    size_t d2 = line.find('.', d1 + 1);
    const int w = (int)(d2 - d1);
    const int prec = w > 5 ? w - 5 : 3;
    const double* xyz = f.atomRef(i)->coordinates();
    char buf[64];
    os << line.substr(0, 20);
    for (int k = 0; k < 3; k++) {
      snprintf(buf, sizeof buf, "%*.*f", w, prec, xyz[k] / 10.0);
      os << buf;
    }
    os << "\n";
  }
  if (std::getline(in, line)) os << line << "\n";
  out = os.str();
  return true;
}

bool setStructure(TaskJob* run, const Fragment& frag, string& why)
{
  EcceURL u = startGro(run);
  string gro, made;
  if (u.toString().empty() || !readUrl(u, gro)) {
    why = "the GROMACS calculation has no .gro file to take the coordinates "
          "(a run made from a ready .tpr cannot take a new structure)";
    return false;
  }
  if (!replaceCoordinates(gro, frag, made, why)) return false;
  if (!putInput(run, u.getFilePathTail(), made)) {
    why = "the new .gro could not be stored";
    return false;
  }
  if (ChemistryTask* ct = dynamic_cast<ChemistryTask*>(run))
    if (Fragment* f = groFragment(made)) {
      ct->fragment(f);
      delete f;
    }
  return true;
}

bool continueFromFinal(TaskJob* run, TaskJob* source, string& why)
{
  EcceURL u = startGro(run);
  if (u.toString().empty()) {
    why = "a run made from a ready .tpr has no .gro to take the final "
          "frame";
    return false;
  }
  const string last = finalGro(source);
  std::unique_ptr<Fragment> f(groFragment(last));
  if (!f) {
    why = "the run wrote no final frame";
    return false;
  }
  string own, unused;
  if (!readUrl(u, own)) {
    why = "the .gro file to replace could not be read";
    return false;
  }
  // Only for its check that the atoms are the same.
  if (!replaceCoordinates(own, *f, unused, why)) return false;
  if (!putInput(run, u.getFilePathTail(), last)) {
    why = "the final frame could not be stored";
    return false;
  }
  if (ChemistryTask* ct = dynamic_cast<ChemistryTask*>(run)) ct->fragment(f.get());
  return true;
}

}  // namespace GromacsCalc
