#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "dsm/DeckWriter.H"
#include "dsm/BasisSteps.H"
#include "dsm/EDSIFactory.H"
#include "dsm/GromacsCalc.H"
#include "dsm/ICalculation.H"
#include "dsm/JCode.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/PropertyTask.H"
#include "dsm/QstStructures.H"
#include "dsm/ResourceType.H"
#include "dsm/ScanPoint.H"
#include "dsm/Series.H"
#include "dsm/SolventCarry.H"
#include "dsm/TGBSConfig.H"
#include "dsm/TaskJob.H"
#include "dsm/VDoc.H"
#include "tdat/GUIValues.H"
#include "tdat/Fragment.H"
#include "tdat/Fukui.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/LatticeDef.H"
#include "tdat/SpinMult.H"
#include "tdat/TAtm.H"
#include "tdat/TRunType.H"
#include "tdat/TTheory.H"
#include "util/EcceURL.H"

using std::string;
using std::vector;

namespace {

struct Structure {
  string name;
  Fragment *frag;        // charge set
  int mult;              // 0: lowest
  Structure() : frag(0), mult(0) {}
};

string baseName(const string& path)
{
  size_t s = path.find_last_of("/\\");  // Windows realpath gives backslashes
  string n = s == string::npos ? path : path.substr(s + 1);
  size_t dot = n.rfind('.');
  if (dot != string::npos && dot > 0) n = n.substr(0, dot);
  return n;
}

// Every key=value word of the comment line, case-insensitive.
bool word(const string& line, const string& key, int& value)
{
  std::istringstream in(line);
  string w;
  while (in >> w) {
    size_t eq = w.find('=');
    if (eq == string::npos) continue;
    string k = w.substr(0, eq);
    for (size_t i = 0; i < k.size(); i++) k[i] = tolower(k[i]);
    if (k == key) { value = atoi(w.c_str() + eq + 1); return true; }
  }
  return false;
}

Fragment *readXyz(const string& path, int defCharge, int& charge, int& mult,
                  string& why)
{
  std::ifstream in(path.c_str());
  if (!in) { why = "cannot read " + path; return 0; }
  string line;
  int n = 0;
  if (!std::getline(in, line) || (n = atoi(line.c_str())) < 1) {
    why = "not an xyz file"; return 0;
  }
  std::getline(in, line);
  charge = defCharge;
  word(line, "charge", charge);
  word(line, "mult", mult);
  Fragment *frag = new Fragment;
  //  Extended xyz: a Lattice="..." entry (three row vectors) makes the
  //  structure periodic, as ecce-sites writes it for a site screen (#728).
  string::size_type lat = line.find("Lattice=\"");
  if (lat != string::npos) {
    std::istringstream vs(line.substr(lat + 9, line.find('"', lat + 9) - lat - 9));
    double v[9];
    int got = 0;
    while (got < 9 && vs >> v[got]) got++;
    if (got != 9) { why = "Lattice= needs 9 numbers"; delete frag; return 0; }
    LatticeDef *cell = new LatticeDef(1, 1, 1, 90, 90, 90);
    cell->assign(MPoint(v[0], v[1], v[2]), MPoint(v[3], v[4], v[5]), MPoint(v[6], v[7], v[8]));
    frag->setLattice(cell);
  }
  for (int i = 0; i < n; i++) {
    string sym;
    double xyz[3];
    if (!std::getline(in, line)) { why = "xyz file ends early"; delete frag; return 0; }
    std::istringstream ls(line);
    if (!(ls >> sym >> xyz[0] >> xyz[1] >> xyz[2])) {
      why = "bad atom line: " + line; delete frag; return 0;
    }
    if (isdigit((unsigned char)sym[0])) {
      why = "atomic numbers are not supported: use element symbols"; delete frag; return 0;
    }
    frag->addAtom(sym, xyz);
  }
  frag->addCovalentBonds();
  return frag;
}

// A source's structure with its charge and multiplicity, or 0 and why not.
// The name is the source's (without .xyz) plus suffix.
Fragment *loadStructure(const string& source, int defaultCharge, int defaultMult,
                        const string& suffix, string& name, int& charge,
                        int& mult, string& why)
{
  charge = defaultCharge;
  mult = defaultMult;
  name = baseName(source) + suffix;
  Fragment *frag = 0;
  const bool isXyz = source.size() > 4 &&
      source.compare(source.size() - 4, 4, ".xyz") == 0;
  if (isXyz) {
    frag = readXyz(source, defaultCharge, charge, mult, why);
  } else {
    Resource *sres = EDSIFactory::getResource(EcceURL(source));
    PropertyTask *stask = dynamic_cast<PropertyTask*>(sres);
    ICalculation *scalc = dynamic_cast<ICalculation*>(sres);
    if (GromacsCalc::isRun(sres)) {
      // An MD system: its net charge is the topology's, and mult 0 lets
      // the electron count choose.
      frag = GromacsCalc::finalFragment(dynamic_cast<TaskJob*>(sres));
      if (frag) {
        charge = 0;
        mult = 0;
        name = sres->getName() + suffix;
      } else why = "the GROMACS calculation has no structure";
    } else if (!stask || !scalc) why = "not a calculation";
    else if ((frag = stask->fragment()) == 0) why = "the calculation has no structure";
    else {
      // The final geometry of a run; a calculation not run keeps its own.
      stask->getFragmentStep(frag, -1);
      charge = frag->charge();
      mult = (int)scalc->spinMultiplicity();
      name = sres->getName() + suffix;
    }
  }
  if (!frag) return 0;
  frag->charge(charge);
  const int electrons = frag->nuclearCharge() - charge;
  if (mult == 0) mult = (electrons % 2 == 0) ? 1 : 2;
  if (electrons < 0 || mult < 1 || mult > 9 || (electrons - (mult - 1)) % 2 != 0 ||
      mult - 1 > electrons) {
    char buf[160];
    snprintf(buf, sizeof buf, "multiplicity %d does not fit %d electrons "
             "(charge %d)", mult, electrons, charge);
    why = buf;
    delete frag;
    return 0;
  }
  return frag;
}

}  // namespace


namespace {

// A single point of the calculation with its electron count changed; the
// theory's unrestricted form where the code has one and the ion is open shell.
bool toSinglePoint(TaskJob *job, ICalculation *calc, int mult, string& why)
{
  const JCode *code = job->application();
  TTheory *have = calc->theory();
  if (!code || !have) { delete have; why = "the calculation has no theory"; return false; }
  TTheory use(*have);
  delete have;
  if (mult > 1 && use.name().compare(0, 1, "R") == 0 && use.name().compare(0, 2, "RO") != 0) {
    const string open = "U" + use.name().substr(1);
    vector<TTheory> *theories = code->theories();
    for (size_t i = 0; theories && i < theories->size(); i++)
      if ((*theories)[i].category() == use.category() && (*theories)[i].name() == open) {
        use = (*theories)[i];
        if (!calc->theory(&use)) { why = "the theory could not be stored"; return false; }
        break;
      }
  }
  vector<TRunType> *types = code->runTypes(&use);
  for (size_t i = 0; types && i < types->size(); i++)
    if ((*types)[i].name() == "Energy") return calc->runtype((*types)[i]);
  why = "the code has no single point (run type Energy) for " + use.name();
  return false;
}

// The template copied to `target` with `frag` as its structure: the part of make()
// that is the same whether the structure came from a file or the caller built it.
// `frag` stays the caller's.
Series::Outcome applyTemplate(Resource *tres, const string& basisName,
                              const string& templateTags, int templateConstraints,
                              EcceURL target, Fragment *frag, int mult, bool writeDeck,
                              const string& basis = string(),
                              int electrons = 0,   // added; not 0: makeFukui
                              const Series::Settings& settings = Series::Settings())
{
  Series::Outcome o;
  string why;
  if (EDSIFactory::getResource(target)) {
    o.note = "a calculation of that name exists in the folder";
    return o;
  }
  if (!tres->copy(target)) {
    o.note = "copy failed: " + tres->messages();
    return o;
  }
  Resource *cres = EDSIFactory::getResource(target);
  TaskJob *job = dynamic_cast<TaskJob*>(cres);
  ICalculation *calc = dynamic_cast<ICalculation*>(cres);
  ChemistryTask *ctask = dynamic_cast<ChemistryTask*>(cres);
  bool good = job && calc && ctask;
  if (good) {
    job->resetForRerun(ResourceDescriptor::STATE_CREATED);
    // The copied job_path is the template's run directory: a launch that
    // reuses it runs two calculations in one directory, and Clean Run
    // Directory on the copy would empty the template's.
    job->jobdata(Jobdata());
    // The template's annotation describes the template's own results.
    if (!cres->getProp(VDoc::getEcceNamespace() + ":annotation").empty())
      cres->addProp(VDoc::getEcceNamespace() + ":annotation", "");
    // Remove the copied constraints; one stored without a configuration
    // entry is not found by name, so delete its file if it is still read.
    ctask->setGeomConstraintModel(0);
    if (Fragment *f0 = ctask->fragment()) {
      GeomConstraintModel left(*f0, GeomConstraintRules());
      ctask->getGeomConstraintModel(left);
      delete f0;
      if (left.size() > 0)
        if (Resource *file = EDSIFactory::getResource(
                target.getChild("Parameters").getChild("GeomConstraintModel.gcst")))
          file->remove();
    }
    good = ctask->fragment(frag) &&
           calc->spinMultiplicity((SpinMult::SpinMultEnum)mult) &&
           calc->openShells(mult - 1);
    if (!good) o.note = "the structure could not be stored";
  } else o.note = "the copy is not a calculation";
  // As the editor's `detail`: a key stored while its field was disabled
  // would otherwise be held and left out of the deck.
  if (good && !settings.empty()) {
    std::unique_ptr<GUIValues> g(calc->guiparams());
    for (size_t i = 0; g && i < settings.size(); i++)
      if (GUIValue *v = g->get(settings[i].first)) {
        v->m_sensitive = true;
        v->m_write = true;
        v->setValue(settings[i].second);
      }
    if (g) calc->guiparams(g.get());
  }
  if (good && electrons != 0 && !toSinglePoint(job, calc, mult, why)) {
    o.note = why;
    good = false;
  }
  if (good && !basisName.empty() && frag->uniqueTagStr() != templateTags) {
    if (!DeckWriter::rebuildBasis(calc, basisName, why)) {
      o.note = why;
      good = false;
    }
  }
  if (good && !basis.empty() && !BasisSteps::assignToCalc(calc, basis, why)) {
    o.note = why;
    good = false;
  }
  //  A caller that still has to change the copy's settings (a docking member gets
  //  its own ligand and box) leaves it Created: a deck written from the template's
  //  settings here would name the template's ligand atoms, which are not the
  //  copy's, and the generator refuses it (#1373).  The caller writes the deck.
  if (good && writeDeck) {
    DeckWriter::Result r = DeckWriter::generate(calc);
    if (r.ok) job->setState(ResourceDescriptor::STATE_READY);
    else o.note = r.message;
    good = r.ok;
    // No Verify dialog here, so the generator's warnings go in the note.
    for (size_t w = 0; good && w < r.warnings.size(); w++) {
      if (!o.note.empty()) o.note += "; ";
      o.note += "warning [" + r.warnings[w].first + "]: " +
                r.warnings[w].second;
    }
  }
  // The template's restricted theory is kept as it is; say so, since the
  // code will refuse or misread an open-shell structure under it.
  if (good && mult > 1) {
    TTheory *th = calc->theory();
    const string tn = th ? th->name() : string();
    if (tn.compare(0, 1, "R") == 0 && tn.compare(0, 2, "RO") != 0)
      o.note = "warning: the template's theory " + tn +
               " is restricted and the structure has multiplicity " +
               std::to_string(mult) + "; use an unrestricted template";
  }
  if (good && templateConstraints > 0) {
    if (!o.note.empty()) o.note += "; ";
    o.note += "the template's " + std::to_string(templateConstraints) +
              " geometry constraint(s) were not carried";
  }
  o.ok = good;
  if (good) o.url = target.toString();
  else if (cres) cres->remove();
  return o;
}

// What of the template the copy has to be told about, read once per series.
struct TemplateInfo {
  string basisName, tags;
  int constraints = 0;
};

TemplateInfo readTemplate(Resource *tres, ICalculation *tcalc)
{
  TemplateInfo t;
  if (TGBSConfig *cfg = tcalc->gbsConfig()) t.basisName = cfg->name();
  Fragment *tfrag = tcalc->fragment();
  t.tags = tfrag ? tfrag->uniqueTagStr() : string();
  // Constraints name atom indices of the template's structure.
  if (tfrag) {
    GeomConstraintModel gcon(*tfrag, GeomConstraintRules());
    if (ChemistryTask *tt = dynamic_cast<ChemistryTask*>(tres)) {
      tt->getGeomConstraintModel(gcon);
      t.constraints = gcon.size();
    }
  }
  delete tfrag;
  return t;
}

vector<Series::Outcome> makeAll(const EcceURL& templ, const EcceURL& folder,
                                const vector<string>& sources,
                                int defaultCharge, int defaultMult,
                                const string& nameSuffix, const string& basis,
                                int electrons,   // added; not 0: makeFukui
                                const Series::Settings& settings = Series::Settings())
{
  using Series::Outcome;
  vector<Outcome> results;
  Resource *tres = EDSIFactory::getResource(templ);
  ICalculation *tcalc = dynamic_cast<ICalculation*>(tres);
  if (!tcalc) {
    Outcome o; o.note = "the template is not a calculation";
    results.push_back(o);
    return results;
  }
  const TemplateInfo tinfo = readTemplate(tres, tcalc);
  if (!settings.empty()) {
    std::unique_ptr<GUIValues> g(tcalc->guiparams());
    for (size_t i = 0; i < settings.size(); i++)
      if (!g || !g->get(settings[i].first)) {
        Outcome o;
        o.name = settings[i].first;
        o.note = "the template has no setting " + settings[i].first + "; its settings are:";
        if (g)
          for (const auto& kv : *g) o.note += " " + kv.first;
        results.push_back(o);
        return results;
      }
  }

  for (size_t i = 0; i < sources.size(); i++) {
    Outcome o;
    string why;
    int charge = 0, mult = 0;
    Fragment *frag = loadStructure(sources[i], defaultCharge, defaultMult,
                                   nameSuffix, o.name, charge, mult, why);
    if (!frag) { o.note = why; results.push_back(o); continue; }
    if (electrons != 0) {
      charge -= electrons;
      mult = Fukui::ionMultiplicity(mult);
      if (frag->nuclearCharge() - charge < 1) {
        o.note = "no electron would be left";
        delete frag;
        results.push_back(o);
        continue;
      }
      frag->charge(charge);
    }
    const string name = o.name;
    o = applyTemplate(tres, tinfo.basisName, tinfo.tags, tinfo.constraints,
                      folder.getChild(name), frag, mult, true, basis, electrons,
                      settings);
    o.name = name;
    delete frag;
    results.push_back(o);
  }
  return results;
}

}  // namespace


vector<Series::Outcome> Series::make(const EcceURL& templ, const EcceURL& folder,
                                     const vector<string>& sources,
                                     int defaultCharge, int defaultMult,
                                     const string& nameSuffix,
                                     const string& basis,
                                     const Settings& settings)
{
  return makeAll(templ, folder, sources, defaultCharge, defaultMult, nameSuffix,
                 basis, 0, settings);
}


vector<Series::Outcome> Series::makeFukui(const EcceURL& url)
{
  vector<Outcome> made;
  TaskJob *job = dynamic_cast<TaskJob*>(EDSIFactory::getResource(url));
  if (!job || job->getState() != ResourceDescriptor::STATE_COMPLETED) {
    Outcome o;
    o.name = url.getFilePathTail();
    o.note = "the calculation is not finished";
    made.push_back(o);
    return made;
  }
  for (int electrons = 1; electrons >= -1; electrons -= 2) {
    vector<Outcome> one = makeAll(url, url.getParent(), vector<string>(1, url.toString()), 0, 0,
        electrons > 0 ? Fukui::ADDED_SUFFIX : Fukui::REMOVED_SUFFIX, "", electrons);
    for (Outcome& o : one) {
      ICalculation *calc = o.ok ? dynamic_cast<ICalculation*>(
          EDSIFactory::getResource(EcceURL(o.url))) : 0;
      Fragment *frag = calc ? calc->fragment() : 0;
      if (frag) {
        const int mult = (int)calc->spinMultiplicity();
        static const char *const names[] = {"", "singlet", "doublet", "triplet", "quartet",
                                            "quintet"};
        char text[160], charge[16];
        snprintf(charge, sizeof charge, frag->charge() ? "%+d" : "%d", (int)frag->charge());
        snprintf(text, sizeof text, "one electron %s: charge %s, multiplicity %d%s%s%s",
                 electrons > 0 ? "more" : "fewer", charge, mult,
                 mult < 6 ? " (" : "", mult < 6 ? names[mult] : "", mult < 6 ? ")" : "");
        o.note = text + (o.note.empty() ? string() : "; " + o.note);
      }
      delete frag;
      made.push_back(o);
    }
  }
  return made;
}


// A series member whose structure the caller built: the docking series (#1373)
// keeps the template's receptor and box and only changes the ligand, so there is
// no file to load the structure from.
Series::Outcome Series::fromTemplate(const EcceURL& templ, const EcceURL& target,
                                     Fragment *frag, int mult, bool writeDeck)
{
  Outcome o;
  Resource *tres = EDSIFactory::getResource(templ);
  ICalculation *tcalc = dynamic_cast<ICalculation*>(tres);
  if (!tcalc) { o.note = "the template is not a calculation"; return o; }
  if (!frag) { o.note = "no structure"; return o; }
  const TemplateInfo tinfo = readTemplate(tres, tcalc);
  o = applyTemplate(tres, tinfo.basisName, tinfo.tags, tinfo.constraints,
                    target, frag, mult, writeDeck);
  o.name = target.getFilePathTail();
  return o;
}

// The first calculation of "In Another Code": a new calculation of the code
// holding the source's structure, for the user to set up in the editor.
Series::Outcome Series::first(const string& typeName, const EcceURL& folder,
                              const string& source, const string& nameSuffix)
{
  Outcome o;
  ResourceType *rt = 0;
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size() && !rt; i++)
    if (types[i]->getName() == typeName) rt = types[i];
  Resource *parent = EDSIFactory::getResource(folder);
  string why;
  int charge = 0, mult = 0;
  Fragment *frag = loadStructure(source, 0, 0, nameSuffix, o.name, charge, mult, why);
  if (!frag) { o.note = why; return o; }
  if (!rt || !parent) { o.note = "no such code or folder"; delete frag; return o; }
  if (EDSIFactory::getResource(folder.getChild(o.name))) {
    o.note = "a calculation of that name exists in the folder";
    delete frag;
    return o;
  }
  Resource *r = parent->createChild(o.name, rt);
  ChemistryTask *ct = dynamic_cast<ChemistryTask*>(r);
  ICalculation *calc = dynamic_cast<ICalculation*>(r);
  if (!ct || !calc || !ct->fragment(frag) ||
      !calc->spinMultiplicity((SpinMult::SpinMultEnum)mult) ||
      !calc->openShells(mult - 1)) {
    o.note = "the calculation could not be created";
    if (r) r->remove();
    delete frag;
    return o;
  }
  delete frag;
  // The method is the user's to choose in the other code; the medium is not
  // a matter of the code.  A source that is a file has none.
  Resource *sres = EDSIFactory::getResource(EcceURL(source));
  TaskJob *sjob = dynamic_cast<TaskJob*>(sres), *job = dynamic_cast<TaskJob*>(r);
  ICalculation *scalc = dynamic_cast<ICalculation*>(sres);
  if (sjob && job && scalc && sjob->application() && job->application()) {
    std::unique_ptr<GUIValues> had(scalc->guiparams()), g(calc->guiparams());
    if (!g) g.reset(new GUIValues());
    if (had)
      o.note = SolventCarry::carry(sjob->application()->name(), *had,
                                   job->application()->name(), *g);
    if (!g->empty()) calc->guiparams(g.get());
  }
  o.ok = true;
  o.url = r->getURL().toString();
  return o;
}


namespace {
// The run type "Refine Ensemble (Energy)" of a calculation whose theory offers it;
// a calculation without a theory gets the first theory that does.
bool setRefineRunType(JCode *code, ICalculation *calc)
{
  if (!code) return false;
  const string want = "Refine Ensemble (Energy)";
  std::unique_ptr<TTheory> have(calc->theory());
  vector<TTheory> theories;
  if (have && !have->category().empty()) theories.push_back(*have);
  else if (vector<TTheory> *all = code->theories()) theories = *all;
  for (TTheory& th : theories) {
    std::unique_ptr<vector<TRunType> > types(code->runTypes(&th));
    for (size_t k = 0; types && k < types->size(); k++)
      if ((*types)[k].name() == want) {
        if (!have || have->category().empty()) calc->theory(&th);
        return calc->runtype((*types)[k]);
      }
  }
  return false;
}
}  // namespace


bool Series::hasEnsemble(const EcceURL& source)
{
  return ScanPoint::ensembleSize(dynamic_cast<PropertyTask*>(EDSIFactory::getResource(source))) > 0;
}


Series::Outcome Series::refineEnsemble(const EcceURL& source, const EcceURL& templ)
{
  Outcome o;
  PropertyTask *stask = dynamic_cast<PropertyTask*>(EDSIFactory::getResource(source));
  ICalculation *scalc = dynamic_cast<ICalculation*>(stask);
  if (!stask || !scalc || ScanPoint::ensembleSize(stask) < 1) {
    o.note = "the calculation has no ensemble to refine";
    return o;
  }
  string why;
  std::unique_ptr<Fragment> frag(ScanPoint::fragment(stask, "c1", why));
  if (!frag) { o.note = why; return o; }
  const string suffix = "_refine";
  const EcceURL folder = source.getParent();
  // The code is the one whose run types include the refinement, found by its
  // template or, for the editor, by trying the codes in turn.
  if (!templ.toString().empty()) {
    const int mult = (int)scalc->spinMultiplicity();
    o = fromTemplate(templ, folder.getChild(source.getFilePathTail() + suffix), frag.get(),
                     mult > 0 ? mult : 1, false);
  } else {
    o.note = "no installed code refines an ensemble";
    for (ResourceType *rt : ResourceDescriptor::getResourceDescriptor().getResourceTypes()) {
      if (!rt || !rt->getCodeEntry().refinesEnsemble) continue;
      o = first(rt->getName(), folder, source.toString(), suffix);
      if (o.ok) {
        ChemistryTask *ct = dynamic_cast<ChemistryTask*>(EDSIFactory::getResource(EcceURL(o.url)));
        if (ct) ct->fragment(frag.get());
        break;
      }
    }
  }
  if (!o.ok) return o;
  Resource *res = EDSIFactory::getResource(EcceURL(o.url));
  TaskJob *job = dynamic_cast<TaskJob*>(res);
  ICalculation *calc = dynamic_cast<ICalculation*>(res);
  o.ok = false;
  if (!job || !calc || !setRefineRunType(const_cast<JCode*>(job->application()), calc)) {
    o.note = "the calculation's code has no run type Refine Ensemble (Energy)";
    if (res) res->remove();
    return o;
  }
  res->addProp(VDoc::getEcceNamespace() + ":ensemblesource", source.toString());
  if (!templ.toString().empty()) {
    DeckWriter::Result r = DeckWriter::generate(calc);
    if (!r.ok) {
      o.note = r.message;
      res->remove();
      return o;
    }
    job->setState(ResourceDescriptor::STATE_READY);
  }
  o.ok = true;
  return o;
}


Fragment *Series::structure(const string& source, const string& nameSuffix,
                            string& name, string& why)
{
  int charge = 0, mult = 0;
  return loadStructure(source, 0, 0, nameSuffix, name, charge, mult, why);
}


// A calculation the editor was closed on without saving a deck: generate it.
bool Series::makeReady(const EcceURL& calcUrl, string& why)
{
  Resource *res = EDSIFactory::getResource(calcUrl);
  TaskJob *job = dynamic_cast<TaskJob*>(res);
  ICalculation *calc = dynamic_cast<ICalculation*>(res);
  if (!job || !calc) { why = "not a calculation"; return false; }
  if (job->getState() == ResourceDescriptor::STATE_READY) return true;
  DeckWriter::Result r = DeckWriter::generate(calc);
  if (!r.ok) { why = r.message; return false; }
  job->setState(ResourceDescriptor::STATE_READY);
  return true;
}
