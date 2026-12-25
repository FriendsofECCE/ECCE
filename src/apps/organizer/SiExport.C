#include "SiExport.H"

#include <cstdio>
#include <cstdlib>
#include "util/Spawn.H"
#include "util/Filesystem.H"
#include <fstream>

#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/ScanPoint.H"
#include "dsm/TGBSConfig.H"
#include "dsm/VDoc.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "util/Transformations.H"
#include "tdat/PropString.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/PropValue.H"
#include "tdat/PropVector.H"
#include "tdat/SpinMult.H"
#include "tdat/TAtm.H"
#include "util/Ecce.H"

using std::string;
using std::vector;
namespace fs = ecce::fs;

namespace {

const char *NS = "http://www.emsl.pnl.gov/ecce:";

// Same names and file layout as a stored calculation, so the script reads
// scratch folders and real ones alike.
bool writeFolder(PropertyTask *t, const fs::path& dir)
{
  std::error_code ec;
  fs::create_directories(dir / "Props", ec);
  fs::create_directories(dir / "Parameters", ec);
  char buf[64];
  for (const char *name : {"TE", "EGIBBS", "S2", "EZEROPT"}) {
    PropValue *v = dynamic_cast<PropValue*>(t->getProperty(name));
    if (!v) continue;
    snprintf(buf, sizeof buf, "%.15g", v->value());
    std::ofstream(dir / "Props" / name) << "<value name=\"" << name
        << "\" units=\"Hartree\">" << buf << "</value>\n";
  }
  // Orbital energies, occupations, dipole and charges for the QSAR table (#961).
  for (const char *name : {"ORBENG", "ORBOCC", "DIPOLE", "MULLIKEN"}) {
    PropVector *pv = dynamic_cast<PropVector*>(t->getProperty(name));
    if (!pv) continue;
    std::ofstream f(dir / "Props" / name);
    f << "<vector name=\"" << name << "\" rows=\"" << pv->values().size() << "\">";
    for (double d : pv->values()) { snprintf(buf, sizeof buf, "%.12g ", d); f << buf; }
    f << "</vector>\n";
  }
  for (const char *k : {"qsar.smiles", "qsar.measured", "qsar.source"})
    std::ofstream(dir / ".ecce-meta", std::ios::app)
        << ".\t" << NS << k << "\t\t" << t->getProp(VDoc::getEcceNamespace() + ":" + k) << "\n";
  if (PropString *sv = dynamic_cast<PropString*>(t->getProperty("SOLVMODEL")))
    std::ofstream(dir / "Props" / "SOLVMODEL") << "<string name=\"SOLVMODEL\">"
        << sv->value() << "</string>\n";
  PropVector *vf = dynamic_cast<PropVector*>(t->getProperty("VIBFREQ"));
  if (vf) {
    std::ofstream f(dir / "Props" / "VIBFREQ");
    f << "<vector name=\"VIBFREQ\" rows=\"" << vf->values().size() << "\">";
    for (double d : vf->values()) { snprintf(buf, sizeof buf, "%.10g ", d); f << buf; }
    f << "</vector>\n";
  }

  Fragment *frag = t->fragment();
  if (!frag) return false;
  const int n = (int)frag->numAtoms();
  PropTSVecTable *tr = dynamic_cast<PropTSVecTable*>(t->getProperty("GEOMTRACE"));
  const vector<double> *last = 0;
  if (tr && tr->rows() == n && tr->tables() > 0) last = &tr->values(ScanPoint::finalFrame(t, tr));
  if (last && (int)last->size() < 3 * n) last = 0;
  std::ofstream m(dir / "Parameters" / "chemsys.mvm");
  m << "charge: " << frag->charge() << "\nnum_atoms: " << n
    << "\natom_info: symbol cart\natom_list:\n";
  for (int i = 0; i < n; i++) {
    const TAtm *a = frag->atomRef(i);
    const double *c = a->coordinates();
    double x = last ? (*last)[3*i] : c[0], y = last ? (*last)[3*i+1] : c[1],
           z = last ? (*last)[3*i+2] : c[2];
    snprintf(buf, sizeof buf, " %.10f %.10f %.10f", x, y, z);
    m << a->atomicSymbol() << buf << "\n";
  }
  m << "attr_list:\n";
  string mult, theory, basis;
  ICalculation *c = dynamic_cast<ICalculation*>(t);
  if (c) {
    mult = SpinMult::toString(c->spinMultiplicity());
    // The stored "category/name", as the script reads it from a real folder.
    theory = t->getProp(VDoc::getEcceNamespace() + ":theory");
    TGBSConfig *g = c->gbsConfig();
    if (g) { basis = g->name(); delete g; }
  }
  // The cell, for the Rank table's same-cell check (#703).
  if (LatticeDef *lat = frag->getLattice())
    if (vector<MPoint> *v = lat->toVectors()) {
      m.close();
      string text;
      {
        std::ifstream in(dir / "Parameters" / "chemsys.mvm");
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
      }
      string cell = "lattice_vectors:\n";
      for (int k = 0; k < 3 && k < (int)v->size(); k++) {
        snprintf(buf, sizeof buf, "%.6f %.6f %.6f\n", (*v)[k].x(), (*v)[k].y(), (*v)[k].z());
        cell += buf;
      }
      delete v;
      const size_t at = text.find("num_atoms:");
      if (at != string::npos) text.insert(at, cell);
      std::ofstream(dir / "Parameters" / "chemsys.mvm") << text;
    }
  delete frag;
  // ecce-thermo (Rank's --treatment) needs the stored calculation itself.
  std::ofstream(dir / ".ecce-meta", std::ios::app)
      << ".\t" << NS << "sourceurl\t\t" << t->getURL().toString() << "\n";
  // The Checks table reads the state, run type and last progress snapshot
  // (its newlines written as the two characters \n, as the store does).
  string progress = t->getProp(VDoc::getEcceNamespace() + ":progress");
  for (size_t at; (at = progress.find('\n')) != string::npos; )
    progress.replace(at, 1, "\\n");
  std::ofstream(dir / ".ecce-meta", std::ios::app)
      << ".\t" << NS << "state\t\t" << t->getProp(VDoc::getEcceNamespace() + ":state") << "\n"
      << ".\t" << NS << "runtype\t\t" << t->getProp(VDoc::getEcceNamespace() + ":runtype") << "\n"
      << ".\t" << NS << "progress\t\t" << progress << "\n";
  std::ofstream(dir / ".ecce-meta", std::ios::app)
      << ".\t" << NS << "application\t\t"
      << t->getProp(VDoc::getEcceNamespace() + ":application") << "\n"
      << ".\t" << NS << "theory\t\t" << theory << "\n"
      << ".\t" << NS << "spinmultiplicity\t\t" << mult << "\n"
      << ".\t" << NS << "excluded\t\t"
      << t->getProp(VDoc::getEcceNamespace() + ":excluded") << "\n";
  // Booked and used core-hours (#627) come from the launch settings and the
  // job's own start and end.
  for (const char *k : {"launch_totalprocs", "launch_maxwall", "startdate",
                        "completiondate"})
    std::ofstream(dir / ".ecce-meta", std::ios::app)
        << ".\t" << NS << k << "\t\t"
        << t->getProp(VDoc::getEcceNamespace() + ":" + k) << "\n";
  std::ofstream(dir / "Parameters" / ".ecce-meta")
      << "BasisSet.ecce_basisset\t" << NS << "name\t\t" << basis << "\n";
  return true;
}

}  // namespace

// Scratch folders for `calcs`, then the script with `args` appended.
static bool runScript(const vector<EcceURL>& calcs, const vector<string>& tail,
                      string& text, string& why,
                      const GatherProgress& progress = GatherProgress(),
                      const char *tool = "ecce-si-export", string *keyCsv = nullptr)
{
  static int serial = 0;
  const fs::path tmp = fs::temp_directory_path() /
      ("ecce-chk-" + std::to_string((long)fs::file_time_type::clock::now().time_since_epoch().count()) + "-" + std::to_string(serial++));
  std::error_code ec;
  vector<string> args;
  int n = 0;
  size_t seen = 0;
  for (const EcceURL& u : calcs) {
    PropertyTask *t = EDSIFactory::getPropertyTask(u);
    // The gather stays on this (GUI) thread, as EDSI is not thread-safe.
    if (progress && !progress(seen++, calcs.size(), t ? t->getName() : string())) {
      fs::remove_all(tmp, ec);
      why = "Cancelled.";
      return false;
    }
    if (!t) continue;
    string name = t->getName();
    for (char& ch : name) if (ch == '/' || ch == '\\') ch = '_';
    if (!writeFolder(t, tmp / name)) continue;
    args.push_back((tmp / name).string());
    n++;
  }
  if (!n) { why = "No calculation with a structure to list."; return false; }
  const char *home = getenv("ECCE_HOME");
  string script = home && *home ? string(home) + "/bin/" + tool
                                : string(tool);
  vector<string> cmd = Spawn::script(script);
  cmd.insert(cmd.end(), tail.begin(), tail.end());
  cmd.insert(cmd.end(), args.begin(), args.end());
  if (keyCsv) cmd.insert(cmd.end(), {"--key-csv", (tmp / "key.csv").string()});
  Spawn::Options how;
  how.err = Spawn::DISCARD;
  const Spawn::Result ran = Spawn::run(cmd, how);
  text = ran.out;
  const int status = ran.status;
  if (keyCsv && status == 0) {
    std::ifstream in(tmp / "key.csv", std::ios::binary);
    if (!in) { fs::remove_all(tmp, ec); why = "Cannot read the descriptor key."; return false; }
    keyCsv->assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  fs::remove_all(tmp, ec);
  if (status != 0) { why = string(tool) + " failed"; return false; }
  return true;
}

bool checksTable(const vector<EcceURL>& calcs, const string& format,
                 string& text, string& why)
{
  return runScript(calcs, {"--checks", format}, text, why);
}

bool qsarTable(const vector<EcceURL>& calcs, const string& groups, string& text,
               string& why, const GatherProgress& progress, string *keyCsv)
{
  return runScript(calcs, {"table", "--groups", groups, "--csv", "-"}, text, why,
                   progress, "ecce-qsar", keyCsv);
}

bool rankTable(const vector<EcceURL>& calcs, const string& format,
               string& text, string& why, const GatherProgress& progress,
               const string& ref)
{
  vector<string> words = {"--rank", format};
  if (!ref.empty()) words.insert(words.end(), {"--ref", ref});
  return runScript(calcs, words,
                   text, why, progress);
}

bool siExport(const vector<EcceURL>& calcs, const string& xyzFile,
              const string& table, string& why, bool includeExcluded)
{
  static int serial = 0;
  const fs::path tmp = fs::temp_directory_path() /
      ("ecce-si-" + std::to_string((long)fs::file_time_type::clock::now().time_since_epoch().count()) + "-" + std::to_string(serial++));
  std::error_code ec;
  vector<string> args;
  int n = 0;
  for (const EcceURL& u : calcs) {
    PropertyTask *t = EDSIFactory::getPropertyTask(u);
    if (!t) continue;
    // One folder per calculation, named after it (the xyz comment's name).
    string name = t->getName();
    for (char& ch : name) if (ch == '/' || ch == '\\') ch = '_';
    if (!writeFolder(t, tmp / name)) continue;
    args.push_back((tmp / name).string());
    n++;
  }
  if (!n) { why = "None of the selected items is a calculation with a structure."; return false; }
  args.insert(args.end(), {"-o", xyzFile});
  if (!table.empty()) args.insert(args.end(), {"--table", table});
  if (includeExcluded) args.push_back("--include-excluded");

  const char *home = getenv("ECCE_HOME");
  string script = home && *home ? string(home) + "/bin/ecce-si-export"
                                : string("ecce-si-export");
  vector<string> cmd = Spawn::script(script);
  cmd.insert(cmd.end(), args.begin(), args.end());
  Spawn::Options how;
  how.err = Spawn::WITH_OUTPUT;
  const Spawn::Result ran = Spawn::run(cmd, how);
  const string text = ran.out;
  const int status = ran.status;
  fs::remove_all(tmp, ec);
  if (status != 0) { why = "ecce-si-export failed: " + text; return false; }
  return true;
}
