#include <memory>
#include <unistd.h>

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "comm/RCommand.H"
#include "dsm/DeckWriter.H"
#include "dsm/InputMark.H"
#include "dsm/EDSI.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/ESPConstraintModelXMLizer.H"
#include "dsm/GBSRules.H"
#include "dsm/GeomConstraintModelXMLizer.H"
#include <sstream>
#include "dsm/ICalculation.H"
#include "dsm/JCode.H"
#include "dsm/QstStructures.H"
#include "dsm/PropertyTask.H"
#include "dsm/ScanPoint.H"
#include "dsm/TGBSConfig.H"
#include "dsm/TaskJob.H"
#include "dsm/VDoc.H"
#include "tdat/ESPConstraintModel.H"
#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/LatticeDef.H"
#include "tdat/TTheory.H"
#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/Filesystem.H"
#include "util/SDirectory.H"
#include "util/SFile.H"
#include "util/STLUtil.H"
#include "util/TempStorage.H"
#include "util/StringConverter.H"
#include "util/TypedFile.H"

using std::string;
using std::ofstream;
using std::endl;

namespace {

// genmol and the generators are found relative to the working directory.
string changeWD(const string& newDir)
{
  string oldPath;
  if (newDir != "") {
    char cwd[1025];
    if (!getcwd(cwd, 1024)) cwd[0] = '\0';
    SDirectory workingDir(newDir);
    if (workingDir.exists() && !chdir(workingDir.path().c_str()))
      oldPath = cwd;
  }
  return oldPath;
}

// File work is done here rather than through shell commands: every process
// costs a noticeable fraction of a second on Windows (#940).
bool copyTemplate(const string& from, const string& to)
{
  std::ifstream in(from.c_str(), std::ios::binary);
  std::ofstream out(to.c_str(), std::ios::binary | std::ios::trunc);
  if (!in || !out) return false;
  out << in.rdbuf();
  out.close();
  if (!out) return false;
#ifndef _WIN32
  chmod(to.c_str(), 0666);   // the generator rewrites it in place
#endif
  return true;
}

// What scripts/parsers/prettyInput does: a run of blank lines becomes the
// first of them.  Text mode on both sides, as Perl's own I/O on Windows.
bool prettyCopy(const string& from, const string& to)
{
  std::ifstream in(from.c_str());
  std::ofstream out(to.c_str(), std::ios::trunc);
  if (!in || !out) return false;
  string line;
  bool lastBlank = false;
  while (std::getline(in, line)) {
    const bool blank =
        line.find_first_not_of(" \t\r\n\f\v") == string::npos;
    if (!blank || !lastBlank) {
      out << line;
      if (!in.eof()) out << '\n';
    }
    lastBlank = blank;
  }
  out.close();
  return !in.bad() && !out.fail();
}

// The non-hidden files in the working directory whose names end in suffix,
// as `ls -1 *suffix` lists them.
std::vector<string> filesEndingIn(const string& suffix)
{
  std::vector<string> names;
  std::error_code ec;
  for (const auto& e : ecce::fs::directory_iterator(".", ec)) {
    const string n = e.path().filename().u8string();   // UTF-8 on MSW too
    if (n.size() >= suffix.size() && n[0] != '.' &&
        n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0 &&
        e.is_regular_file(ec))
      names.push_back(n);
  }
  std::sort(names.begin(), names.end());
  return names;
}

unsigned long coreElectrons(unsigned long atomicNumber)
{
  static unsigned long electrons[] = {0, 2, 10, 18, 36, 54, 86, 999};
  int ie;
  for (ie = 1; atomicNumber > electrons[ie]; ie++);
  return electrons[ie-1];
}

// The same Fragment the editor expands: a copy, so the stored one is kept.
Fragment *fullFragment(const Fragment *frag, string& warning)
{
  Fragment *full = new Fragment(*frag);
  if (frag->needsExpansion()) {
    string binDir = string(Ecce::ecceHome()) + "/";
    const char *sysdir = getenv("ECCE_SYSDIR");
    if (sysdir) binDir += sysdir;
    binDir += "bin";
    string currDir = changeWD(binDir);
    if (!full->generateFullMolecule())
      warning = "The full molecule could not be generated from its "
                "symmetry-unique atoms (point group " + full->pointGroup() +
                "); see the terminal for why.";
    changeWD(currDir);
  }
  return full;
}

bool writeCS(ICalculation *calc, const string& file)
{
  bool status = false;
  Fragment *frag = calc->fragment();
  if (frag) {
    ofstream os(file.c_str());
    if (os) status = frag->dumpMVM(os);
    delete frag;
  }
  return status;
}

template <class Model>
bool writeXml(Serializer *ser, Model& model, const string& file, bool& flag)
{
  bool status = false;
  string data;
  EcceMap props;
  try {
    ser->serialize(model, data, props);
    ofstream out(file.c_str());
    if (out) {
      out << data << endl;
      status = true;
      flag = true;
    }
  } catch (std::exception&) {
    status = false;
  }
  delete ser;
  return status;
}

bool writeESP(ICalculation *calc, const string& file, bool& flag)
{
  if (calc->runtype().name() != "ESP") return true;
  flag = false;
  Fragment *frag = calc->fragment();
  bool status = true;
  if (frag) {
    ESPConstraintModel esp(*frag);
    calc->getESPModel(esp);
    if (esp.size() > 0)
      status = writeXml(new ESPConstraintModelXMLizer(), esp, file, flag);
    delete frag;
  }
  return status;
}

bool writeConstraints(ICalculation *calc, const JCode *code,
                      const string& file, bool& flag)
{
  if (!code->constraintUse().takesScan(calc->runtype().name())) return true;
  flag = false;
  Fragment *frag = calc->fragment();
  bool status = true;
  if (frag) {
    GeomConstraintModel gcon(*frag, GeomConstraintRules());
    calc->getGeomConstraintModel(gcon);
    if (gcon.size() > 0)
      status = writeXml(new GeomConstraintModelXMLizer(), gcon, file, flag);
    delete frag;
  }
  return status;
}

// The generators' names, element and position, for the groups of single atoms.
// False, with a message, when a name fits no atom or several: writing the
// set for the whole element would silently compute something else.
bool atomDeckTags(ICalculation *calc, const TGBSConfig& cfg,
                  map<string, string>& tags, string& message)
{
  if (cfg.type() != TGBSConfig::atom) return true;
  std::unique_ptr<Fragment> frag(calc->fragment());
  for (const auto& group : cfg) {
    const string& name = group.first;
    if (!group.second || name.find_first_of("0123456789") == string::npos)
      continue;
    const TGBSConfigTags element(name.c_str());
    int found = 0;
    for (size_t i = 0; frag && i < frag->numAtoms(); i++) {
      TAtm *atom = frag->atomRef(i);
      string atomName = atom->atomName();
      STLUtil::stripLeadingAndTrailingWhiteSpace(atomName);
      if (atomName != name || element.empty() ||
          atom->atomicSymbol() != element[0]) continue;
      found++;
      tags[name] = element[0] + std::to_string(i + 1);
    }
    if (found != 1) {
      message = "The input was not written: atom " + name +
                " has a basis set of its own, but " +
                (found ? "several atoms have" : "no atom of that element has") +
                " that name now. Assign the basis set again.";
      return false;
    }
  }
  return true;
}

// The editor's unsaved basis in a preview, else the stored one; the caller's.
TGBSConfig *basisFor(ICalculation *calc, const DeckWriter::Options& opt)
{
  return opt.basis ? new TGBSConfig(*opt.basis) : calc->gbsConfig();
}

bool writeGbs(ICalculation *calc, const TTheory *theory, const string& file,
              const DeckWriter::Options& opt, bool& fileFlag, bool& ecp, bool& spherical,
              string& atomMessage)
{
  bool status = false;
  fileFlag = ecp = spherical = false;
  const JCode *code = calc->application();
  // A step nobody has opened in the editor may store no theory (#950).
  if (!code || !theory) return false;
  std::unique_ptr<GUIValues> stored(opt.gui ? 0 : calc->guiparams());
  if (DeckWriter::needsBasis(code, theory, opt.gui ? opt.gui : stored.get())) {
    const std::unique_ptr<TGBSConfig> cfg(basisFor(calc, opt));
    if (cfg) {
      // dump() returns null when the translator fails.
      map<string, string> deckTags;
      if (!atomDeckTags(calc, *cfg, deckTags, atomMessage)) return false;
      const char *data = cfg->dump(code->name().c_str(), !opt.useExpCoeff,
                                   &deckTags);
      ofstream out(file.c_str());
      if (out && data != NULL && data[0] != '\0') {
        out << data;
        status = true;
        fileFlag = true;
      }
      ecp = cfg->hasECPs();
      spherical = cfg->coordsys() == TGaussianBasisSet::Spherical;
    }
  } else
    status = true;   // semi-empirical: no basis file
  return status;
}

bool writeParams(ICalculation *calc, const string& file,
                 const DeckWriter::Options& opt, string& fullWarning)
{
  ofstream os(file.c_str());
  if (!os) return false;
  os << "title: " << calc->getName() << endl;

  // No whitespace or newlines, and at most 80 characters, in the annotation.
  string annotation = calc->getName();
  Resource *resource = dynamic_cast<Resource*>(calc);
  if (resource) {
    string annoprop = resource->getProp(VDoc::getEcceNamespace() + ":annotation");
    STLUtil::stripLeadingAndTrailingWhiteSpace(annoprop);
    if (annoprop != "") {
      if (annoprop.size() > 80) annoprop.resize(80);
      annotation = annoprop;
    }
  }
  os << "annotation: " << annotation << endl;

  const JCode *codecap = calc->application();
  if (codecap) {
    TypedFile f = codecap->getCodeFile(JCode::PARSE_OUTPUT);
    os << "parseFile: " << f.name() << endl;
  }
  TTheory *theory = calc->theory();
  if (!theory && !opt.theory.empty())
    theory = new TTheory(opt.category, opt.theory);
  if (!opt.theory.empty()) {
    os << "Category: " << opt.category << endl;
    os << "Theory: " << opt.theory << endl;
  } else if (theory) {
    os << "Category: " << theory->category() << endl;
    os << "Theory: " << theory->name() << endl;
  }
  os << "RunType: " << (opt.runtype.empty() ? calc->runtype().name()
                                             : opt.runtype) << endl;

  Fragment *frag = calc->fragment();
  if (frag) {
    os << "Charge: " << frag->charge() << endl;
    Fragment *full = frag;
    if (frag->needsExpansion()) {
      // The editor expands this one in place before NumElectrons.
      string w;
      full = fullFragment(frag, w);
      if (!w.empty()) fullWarning = w;
    }
    // C1 where the structure no longer has the stored group.
    os << "Symmetry: " << full->pointGroup() << endl;
    os << "NumElectrons: " << full->numElectrons() << endl;

    // Orbital counts, as the editor's getOrbitalParams: the full molecule's
    // electrons, the basis from the stored configuration.
    const int spin = (opt.spin > 0 ? opt.spin : (int)calc->spinMultiplicity());
    const int electrons = full->nuclearCharge() - full->charge();
    long core = 0;
    for (size_t i = 0; i < frag->numAtoms(); i++)
      core += coreElectrons(frag->atomRef(i)->atomicNumber());
    int openShells = 0;
    const string tn = theory ? theory->name() : string();
    if (tn.find("RO") == 0 || tn.find('U') == 0)
      openShells = opt.openShells >= 0 ? opt.openShells
                                       : (int)calc->openShells();
    const int occupied = (electrons - openShells) / 2;
    int frozen = -1, virt = -1;
    const std::unique_ptr<TGBSConfig> basis(basisFor(calc, opt));
    if (basis) {
      TagCountMap *tcmap = full->tagCountsSTL();
      frozen = (core - basis->num_ecpCoreElectrons(*tcmap)) / 2;
      virt = basis->num_functions(*tcmap) - occupied - openShells;
    }
    (void)spin;
    os << "NumFrozenOrbs: " << frozen << endl;
    os << "NumOccupiedOrbs: " << occupied << endl;
    os << "NumVirtualOrbs: " << virt << endl;
    os << "NumNormalModes: " << 3 * frag->numAtoms() << endl;
    if (full != frag) delete full;
    delete frag;
  }

  os << "ChemSys.Multiplicity: " << (opt.spin > 0 ? opt.spin : (int)calc->spinMultiplicity()) << endl;

  std::unique_ptr<GUIValues> stored(opt.gui ? 0 : calc->guiparams());
  const GUIValues *gv = opt.gui ? opt.gui : stored.get();
  if (codecap && theory && DeckWriter::needsBasis(codecap, theory, gv)) {
    const std::unique_ptr<TGBSConfig> cfg(basisFor(calc, opt));
    if (cfg) {
      string coords = cfg->coordsys() == TGaussianBasisSet::Cartesian
                          ? "Cartesian" : "Spherical";
      os << "BasisSet.Coordinates: " << coords << endl;
    }
  }

  if (gv) gv->dumpKeyVals(os);

  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  const string guess = job ? job->attachedOrbitalGuessFile() : string();
  if (!guess.empty())
    os << "ES.Theory.SCF.OrbitalGuessFile: " << guess << endl;
  if (job && job->hasPointChargeInput())
    os << "ES.Theory.SCF.PointChargeFile: " << job->pointChargeInputFile() << endl;
  if (job && job->hasHessianInput()) {
    os << "ES.Runtype.GeomOpt.HessianFile: " << job->hessianInputFile() << endl;
    // A workflow step made with "Start from the source's Hessian" reads it
    // unless the Initial Hessian was set to something else; the last line
    // of a key wins.
    GUIValue *init = gv ? gv->get("ES.Runtype.GeomOpt.InitialHessian") : 0;
    const string chosen = init ? init->getValueAsString() : "";
    if (!job->getProp(TaskJob::hessianFromSourceProp()).empty() &&
        (chosen.empty() || chosen == "Default"))
      os << "ES.Runtype.GeomOpt.InitialHessian: "
            "Read from previous calculation" << endl;
  }
  return true;
}

}  // namespace


DeckWriter::Result DeckWriter::generate(ICalculation *calc, const Options& opt)
{
  // The basis translators (std2<code>) are run by name; only the ecce-<app>
  // wrappers of the GUI put them on PATH.
  {
    // The install's folder, and the folders of installed packs before it.
    std::vector<string> dirs = Ecce::codePartDirs(Ecce::CodeParsers);
    for (size_t i = dirs.size(); i-- > 0; ) {
      const string dir = dirs[i];
      const char *old = getenv("PATH");
      const string path = old ? old : "";
#ifdef _WIN32
      const string sep = ";";   // a ':' would glue dir onto the first entry
#else
      const string sep = ":";
#endif
      if (!dir.empty() &&
          (sep + path + sep).find(sep + dir + sep) == string::npos)
        setenv("PATH", (dir + (path.empty() ? "" : sep) + path).c_str(), 1);
    }
  }
  Result r;
  string &message = r.message;
  string atomMessage;
  DeckWriter::StepTimer timer("DeckWriter");

  SDirectory *dir = TempStorage::getTempJobDirectory(
                        calc->getURL().getFilePathTail().c_str());
  const string base = calc->getName();
  const string fragFile = base + ".frag", espFile = base + ".esp",
               conFile = base + ".con", basisFile = base + ".basis",
               paramFile = base + ".param";
  string lastDir;
  const JCode *codecap = calc->application();
  RCommand localconn("system");

  std::unique_ptr<TTheory> theory(calc->theory());
  // The editor's preview passes the theory it shows; a calculation not yet
  // saved (a code with one fixed theory, Vina) stores none.
  if (!theory && !opt.theory.empty())
    theory.reset(new TTheory(opt.category, opt.theory));
  std::unique_ptr<Fragment> structure(calc->fragment());
  string reduced;
  if (structure && structure->needsExpansion()) {
    std::unique_ptr<Fragment> full(fullFragment(structure.get(),
                                                r.fullMoleculeWarning));
    reduced = refusesReduced(codecap, structure.get(), full.get());
  }
  if (codecap == (JCode*)0)
    message = "Input files could not be generated--code does not exist";
  else if (!refusesBeads(codecap, structure.get()).empty())
    message = refusesBeads(codecap, structure.get());
  else if (!reduced.empty())
    message = "The input was not written: " + reduced;
  else if (!theory)
    message = "Input files could not be generated--no theory yet";
  else if (!localconn.isOpen())
    message = "Unable to create local command shell.";
  else if (!SFile::is_dir(dir->path()))
    message = "Unable to create temporary local calculation directory " +
              dir->path() + ". Out of disk space or permissions failure?";
  else if (!SFile(dir->path()).is_writable())
    message = "Unable to write to the temporary local calculation directory " +
              dir->path() + ". Out of disk space?";
  // The generator inherits this working directory: localconn has no cd.
  else if ((lastDir = changeWD(dir->path())) == "")
    message = "Input files could not be generated--temporary local directory " +
              dir->path() + " does not exist";
  else {
    TypedFile typedInFile = codecap->getCodeFile(JCode::PRIMARY_INPUT);
    const string inputFile = typedInFile.name();
    const string origInput = inputFile + ".orig";
    string parser, templateFile;
    codecap->get_string("InputGenerator", parser);
    codecap->get_string("Template", templateFile);

    bool ecp = false, spherical = false, espFlag = false, conFlag = false,
         basisFlag = false;

    // QST/NEB structure files are written first, as the editor always did.
    for (char k = '1'; k <= '3'; k++)
      remove((base + ".qst" + k + ".frag").c_str());
    remove("neb_product.xyz");
    remove("neb_guess.xyz");
    remove("ensemble.xyz");
    // A refinement's members come from the ensemble it was made from, read
    // again on every Save: Save removes the staged inputs (#1590).
    string refineWhy;
    {
      const string rt = calc->runtype().name();
      Resource *self = dynamic_cast<Resource*>(calc);
      const string src = self && refinesEnsemble(rt)
          ? self->getProp(VDoc::getEcceNamespace() + ":ensemblesource") : string();
      if (!src.empty()) {
        PropertyTask *from = dynamic_cast<PropertyTask*>(
            EDSIFactory::getResource(EcceURL(src)));
        if (!from) refineWhy = "the ensemble " + src + " is not there any more";
        else ScanPoint::writeEnsembleXyz(from, "ensemble.xyz", refineWhy);
      }
    }
    bool qstOk = true;
    {
      GUIValues *g = calc->guiparams();
      const string rt = calc->runtype().name();
      const TsEnds ends = tsEndsOf(rt);
      const bool neb = ends == TS_ENDS_XYZ;
      if (g && ends != TS_ENDS_NONE) {
        string status, warning;
        qstOk = neb ? nebWriteStructureFiles(calc, status, warning,
                                             &r.qstDetail, &r.qstTable)
                    : qstWriteStructureFiles(calc, base, status, warning,
                                             &r.qstDetail, &r.qstTable);
        r.qstStatus = status;
        if (!warning.empty())
          r.warnings.push_back(std::make_pair(string(neb ? "TS search" : "Opt"),
                                              warning));
      }
    }

    timer.lap("setup, QST files");
    if (opt.stage) opt.stage("Writing the structure and basis set");
    if (!writeCS(calc, fragFile))
      message = "Input files could not be generated--failed writing "
                "chemical system";
    else if (!refineWhy.empty())
      message = "Input files could not be generated--the ensemble to refine: " + refineWhy;
    else if (!(timer.lap("write .frag (fetch+dump)"), qstOk))
      message = "Input files could not be generated--failed writing "
                "the QST structures";
    else if (!writeESP(calc, espFile, espFlag))
      message = "Input files could not be generated--failed writing ESP file";
    else if (!writeConstraints(calc, codecap, conFile, conFlag))
      message = "Input files could not be generated--failed writing "
                "chemical system constraints";
    else if (!writeGbs(calc, theory.get(), basisFile, opt, basisFlag, ecp,
                       spherical, atomMessage))
      message = !atomMessage.empty() ? atomMessage
          : "Input files could not be generated--failed writing basis set";
    else if (!(timer.lap("write .esp/.con/.basis"),
               writeParams(calc, paramFile, opt, r.fullMoleculeWarning)))
      message = "Input files could not be generated--failed writing "
                "output file " + paramFile;
    else {
      timer.lap("write .param");
      bool haveTemplate = false;
      if (!templateFile.empty()) {
        string tp = Ecce::codeFile(Ecce::CodeParsers, templateFile);
        haveTemplate = SFile(tp).exists() && copyTemplate(tp, origInput);
      }
      if (!haveTemplate) {
        message = "Input files could not be generated--failed writing "
                  "code template (no template for ";
        message += codecap->name();
        message += "?)";
      } else if (parser == "")
        message = "Input files could not be generated--input parser not found";
      else {
        string parserPath = Ecce::codeFile(Ecce::CodeParsers, parser);
        if (!SFile(parserPath).exists())
          message = "Input files could not be generated--parser file " +
                    parserPath + " not found";
        else {
          // By full path: only the Linux wrappers put scripts/parsers on PATH.
          parserPath = RCommand::quotePath(parserPath);
          if (ecp) parserPath += " -e";
          if (spherical) parserPath += " -s";
          parserPath += " -n " + RCommand::quotePath(base) + " -p -f";
          if (espFlag) parserPath += " -q";
          if (conFlag) parserPath += " -c";
          if (basisFlag) parserPath += " -b";
          parserPath += " -t " + RCommand::quotePath(origInput);

          // The generator's own output says what was wrong, so it leads.
          if (opt.stage) opt.stage("Running the " + codecap->name() +
                                   " input generator");
          string out;
          const bool genOk = localconn.execout(parserPath, out);
          timer.lap("generator process (ai.<code>)");
          if (!genOk) {
            message = "Input files could not be generated.";
            if (!out.empty()) message += "\n\n" + out;
            message += "\n(command: " + parserPath + ")";
          } else {
            // Form: ai.<code> warning [<anchor>]: <text>
            //       ai.<code> fact: <text>
            //       ai.<code> hint [<key>]: <text>
            size_t pos = 0;
            while (pos < out.size()) {
              size_t eol = out.find('\n', pos);
              if (eol == string::npos) eol = out.size();
              string line = out.substr(pos, eol - pos);
              pos = eol + 1;
              const size_t fact = line.find(" fact: ");
              if (line.compare(0, 3, "ai.") == 0 && fact != string::npos &&
                  line.find(' ') == fact) {
                const size_t last = line.find_last_not_of(" \t\r");
                r.facts += (r.facts.empty() ? "" : "\n") +
                           line.substr(fact + 7, last + 1 - (fact + 7));
                continue;
              }
              const size_t hint = line.find(" hint [");
              const size_t hintEnd = line.find("]: ");
              if (line.compare(0, 3, "ai.") == 0 && hint != string::npos &&
                  line.find(' ') == hint && hintEnd != string::npos) {
                const size_t last = line.find_last_not_of(" \t\r");
                r.hints += line.substr(hint + 7, hintEnd - (hint + 7)) + "\t" +
                           line.substr(hintEnd + 3, last + 1 - (hintEnd + 3)) +
                           "\n";
                continue;
              }
              // "note [...]" is advice (Verify shows it as "?", never as
              // wrong); "warning [...]" is a problem that stops the run.
              // A note's text is kept with a "Note: " prefix, which the
              // editor turns back into the level.
              size_t open = line.find(" warning [");
              size_t skip = 10;
              string prefix;
              if (open == string::npos) {
                open = line.find(" note [");
                skip = 7;
                prefix = "Note: ";
              }
              size_t close = line.find("]: ", open == string::npos ? 0 : open);
              if (line.compare(0, 3, "ai.") == 0 && open != string::npos &&
                  close != string::npos) {
                size_t a = open + skip;
                size_t end = line.find_last_not_of(" \t\r");
                r.warnings.push_back(std::make_pair(
                    line.substr(a, close - a),
                    prefix + line.substr(close + 3, end + 1 - (close + 3))));
              }
            }
            if (opt.stage) opt.stage("Storing the input file");
            timer.lap("parse generator warnings");
            if (!prettyCopy(origInput, inputFile))
              message = "Input files could not be generated--could not "
                        "write " + inputFile;
            else if (opt.dryRun) {
              std::ifstream in(inputFile.c_str());
              std::stringstream ss;
              ss << in.rdbuf();
              r.deck = ss.str();
              r.ok = true;
            }
            // Only now that there is a new deck: a failed generation leaves
            // the last good one for Final Edit.
            else if (!calc->removeInputFiles())
              message = "Input files could not be deleted from DAV before "
                        "regeneration";
            else {
              timer.lap("prettyCopy + removeInputFiles");
              std::ifstream ifs(inputFile.c_str());
              const bool putOk = calc->putInputFile(inputFile, &ifs);
              timer.lap("store " + inputFile);
              if (putOk) {
                r.ok = true;
                // A copied template carries the marks of its own file.
                InputMark::store(calc);
              }
              else message = "Input files could not be generated--input file "
                             "copy to DAV failed";
              ifs.close();

              // The product / guess of a two-ended TS search and the members of a refinement:
              // inputs of the calculation.
              const char *neb[3] = {"neb_product.xyz", "neb_guess.xyz", "ensemble.xyz"};
              for (int k = 0; k < 3 && r.ok; k++) {
                std::ifstream in(neb[k]);
                if (in && !calc->putInputFile(neb[k], &in)) {
                  r.ok = false;
                  message = string("Input files could not be generated--") +
                            neb[k] + " copy to DAV failed";
                }
              }

              // auxiliary basis set files (Amica)
              TypedFile aux = codecap->getCodeFile(JCode::AUXILIARY_INPUT);
              if (aux.name() != "") {
                for (const string& name : filesEndingIn(aux.name())) {
                  if (opt.stage) opt.stage("Storing " + name);
                  std::ifstream in(name.c_str());
                  const bool auxOk = calc->putInputFile(name, &in);
                  timer.lap("store auxiliary " + name);
                  if (!auxOk) {
                    r.ok = false;
                    message = "Input files could not be generated--basis "
                              "file copy to DAV failed";
                    break;
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  // Back out before deleting: the current directory cannot be removed.
  if (lastDir != "") changeWD(lastDir);
  if (!opt.keepFiles) dir->remove();
  else r.keptDir = dir->path();
  timer.lap("cleanup");
  return r;
}


bool DeckWriter::rebuildBasis(ICalculation *calc, const string& name,
                              string& why)
{
  Fragment *frag = calc->fragment();
  const JCode *code = calc->application();
  if (!frag || !code) { why = "no structure or code"; delete frag; return false; }
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary lib(central.getDefaultBasisSetLibrary());
  TGBSConfig *cfg = lib.simpleLookup(name.c_str(), frag->uniqueTagStr().c_str());
  delete frag;
  if (!cfg) { why = "basis set " + name + " has no functions for this structure"; return false; }
  TTheory *theory = calc->theory();
  GBSRules::autoOptimize(cfg, code, theory);
  if (!calc->gbsConfig(cfg)) { why = "the basis set could not be stored"; delete cfg; return false; }
  return true;
}


bool DeckWriter::missingCell(const JCode *code, const Fragment *frag)
{
  string flag;
  if (!code || !frag || !code->get_string("RequiresPeriodic", flag))
    return false;
  if (flag != "true" && flag != "TRUE" && flag != "yes" && flag != "1")
    return false;
  return frag->getLattice() == (LatticeDef*)0;
}


string DeckWriter::refusesBeads(const JCode *code, const Fragment *frag)
{
  if (!frag || frag->numBeads() == 0 || (code && code->supportsBeads()))
    return "";
  return "The structure is made of beads, which " +
         (code ? code->name() : string("this code")) + " cannot take.";
}


string DeckWriter::refusesReduced(const JCode *code, const Fragment *frag,
                                  const Fragment *full)
{
  // A code that declares it can take the symmetry-unique atoms gets them.
  if (!frag || !full || !frag->needsExpansion() || frag->getLattice() ||
      (code && code->getIrreducibleFragmentSupported())) return "";
  auto atoms = [](const Fragment *f) {
    int n = 0;
    for (size_t i = 0; i < f->numAtoms(); i++)
      if (f->atomRef(i)->atomicNumber() > 0) n++;   // no ghost atoms
    return n;
  };
  const int part = atoms(frag), whole = atoms(full);
  if (whole <= part) return "";
  return "only " + std::to_string(part) + " of the " + std::to_string(whole) +
         " atoms of the molecule are drawn (its symmetry-unique part, point "
         "group " + frag->pointGroup() + "). In the Builder's Symmetry panel, "
         "press Gen. Molecule to get the others, or Find if the drawn atoms "
         "are the whole molecule.";
}


string DeckWriter::ownBasisMethod(const JCode *code, const TTheory *theory,
                                  const GUIValues *gui)
{
  string category, key;
  vector<string> methods;
  if (!code || !theory || !gui || !code->get_string("OwnBasisKey", key) ||
      !code->get_string_list("OwnBasisMethods", methods)) return "";
  if (code->get_string("OwnBasisCategory", category) &&
      category != theory->category()) return "";
  // A greyed-out detail does not reach the input file.
  const GUIValue *value = gui->get(key);
  if (!value || !value->m_sensitive) return "";
  const string method = value->getValueAsString();
  for (const string& one : methods) if (one == method) return method;
  return "";
}


bool DeckWriter::needsBasis(const JCode *code, const TTheory *theory,
                            const GUIValues *gui)
{
  // Without a code the editor assumes the theory needs a basis.
  if (!code || !theory) return true;
  return code->theoryNeedsBasis(*theory) &&
         ownBasisMethod(code, theory, gui).empty();
}


bool DeckWriter::setupComplete(Fragment *frag, TGBSConfig *basis,
                               const JCode *code, const TTheory *theory,
                               const GUIValues *gui)
{
  if (!frag || frag->containsNubs() || missingCell(code, frag) ||
      !refusesBeads(code, frag).empty()) return false;
  if (!needsBasis(code, theory, gui)) return true;
  return basis && GBSRules::isConsistent(frag, basis, code, theory) &&
         GBSRules::isComplete(frag, basis, code, theory);
}


string DeckWriter::atomsChanged(const Fragment& stored, const Fragment& now)
{
  if (stored.numAtoms() != now.numAtoms()) {
    // Open bonds are stored as Nub atoms; the user counts only real ones.
    auto real = [](const Fragment& f) {
      size_t n = 0;
      for (size_t i = 0; i < f.numAtoms(); i++)
        if (f.atomRef((int)i)->atomicSymbol() != "Nub") n++;
      return n;
    };
    const size_t was = real(stored), is = real(now);
    if (was == is) return "open bonds were added or removed";
    return "the number of atoms changed (" + std::to_string(was) + " to " +
           std::to_string(is) + ")";
  }
  for (size_t i = 0; i < now.numAtoms(); i++) {
    const string was = stored.atomRef((int)i)->atomicSymbol();
    const string is = now.atomRef((int)i)->atomicSymbol();
    if (was != is)
      return "atom " + std::to_string(i + 1) + " changed from " + was + " to " + is;
  }
  if (stored.charge() != now.charge())
    return "the charge changed (" + std::to_string(stored.charge()) + " to " +
           std::to_string(now.charge()) + ")";
  return "";
}


bool DeckWriter::makeReadyIfComplete(ICalculation *calc, string& why)
{
  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  if (!job) { why = "not a calculation"; return false; }
  {
    std::unique_ptr<Fragment> frag(calc->fragment());
    std::unique_ptr<TGBSConfig> basis(calc->gbsConfig());
    std::unique_ptr<TTheory> theory(calc->theory());
    std::unique_ptr<GUIValues> gui(calc->guiparams());
    if (!theory || !setupComplete(frag.get(), basis.get(), calc->application(),
                                  theory.get(), gui.get())) {
      why = frag && frag->containsNubs()
          ? "the structure has " + frag->openBondsText() +
                "; in the Builder, close them with Add H or delete the orange balls"
          : string("its settings are not complete");
      return false;
    }
  }
  // A stored example ships no Inputs folder, and the deck is put there.
  const EcceURL inputs = job->getURL().getChild("Inputs");
  if (!EDSIFactory::getResource(inputs)) {
    std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(job->getURL()));
    std::unique_ptr<EcceURL> made(edsi ? edsi->makeCollection("Inputs") : 0);
  }
  Result r = generate(calc);
  if (!r.ok) { why = r.message; return false; }
  return job->setState(ResourceDescriptor::STATE_READY);
}
