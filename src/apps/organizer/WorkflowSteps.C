#include <algorithm>
#include <functional>
#include <memory>
#include <cmath>
#include <cctype>
#include <cstring>
#include <map>
#include <set>
#include <sstream>

#include "dsm/DeckWriter.H"
#include "tdat/Fragment.H"
#include "tdat/IBondList.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"
#include "tdat/TFormula.H"
#include "tdat/TPerTab.H"
#include "tdat/SpinMult.H"
#include "util/InvalidException.H"
#include "util/ResourceUtils.H"
#include "util/VibFrequency.H"

#include "dsm/CodeFactory.H"
#include "dsm/JCode.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/TGBSConfig.H"
#include "dsm/ICalculation.H"
#include "dsm/GromacsCalc.H"
#include "dsm/MdTrace.H"
#include "dsm/OrbitalGuess.H"
#include "dsm/TaskJob.H"
#include "comm/Launch.H"
#include "dsm/ChemistryTask.H"
#include "dsm/PropertyTask.H"
#include "dsm/ResourceType.H"
#include "dsm/QstStructures.H"
#include "dsm/ScanPoint.H"
#include "dsm/SolventCarry.H"
#include "dsm/Session.H"
#include "tdat/GUIValues.H"
#include "tdat/TRunType.H"
#include "tdat/TTheory.H"
#include "dsm/VDoc.H"
#include "util/Ecce.H"
#include "CompareEnergies.H"
#include "comm/JobFailureReason.H"
#include "tdat/PropVector.H"
#include "util/JobProgress.H"

#include "WorkflowSteps.H"

using std::string;
using std::vector;

const char *const WorkflowSteps::kGeometryLink = "geometry";

const vector<WorkflowSteps::Code>& WorkflowSteps::codes()
{
  static const vector<Code> list =
      ResourceDescriptor::getResourceDescriptor().getCodes("workflow");
  return list;
}


// Not from codes(): a step of a pack that is not installed keeps its label.
const WorkflowSteps::Code *WorkflowSteps::codeOf(const Resource *step)
{
  ResourceType *rt = step ? const_cast<Resource*>(step)->getDescriptor() : 0;
  if (!rt || rt->getCodeEntry().code.empty()) return 0;
  return rt->getCodeEntry().workflowStep(rt->getContentType()) ?
         &rt->getCodeEntry() : 0;
}


bool WorkflowSteps::canCarryHessian(Resource *source, ResourceType *toType)
{
  ResourceType *from = source ? source->getDescriptor() : 0;
  return from && toType && from->getName() == "orca_es" &&
         toType->getName() == "orca_es" &&
         OrbitalGuess::hessianAvailable(dynamic_cast<TaskJob*>(source));
}


string WorkflowSteps::linkName(const string& role, const string& point)
{
  return point.empty() ? role : role + "." + point;
}


void WorkflowSteps::splitLinkName(const string& name, string& role,
                                  string& point)
{
  size_t at = name.find('.');
  role = name.substr(0, at);
  point = at == string::npos ? string() : name.substr(at + 1);
}


string WorkflowSteps::linkLabel(const string& name)
{
  string role, point;
  splitLinkName(name, role, point);
  if (role == "tsguess") role = "TS guess";
  return point.empty() ? role : role + " (" + ScanPoint::words(point) + ")";
}


// A step of a code whose pack says it stores an MD trajectory (CodeEntry.H).
static bool mdTrajectoryStep(const Resource *r)
{
  ResourceType *rt = r ? const_cast<Resource*>(r)->getDescriptor() : 0;
  return rt && rt->getCodeEntry().mdTrajectory;
}

static bool mdSource(const Resource *r)
{
  return GromacsCalc::isRun(r) || mdTrajectoryStep(r);
}


// An ensemble has no "last" step; its representative is the lowest member,
// the same frame the geometry.c1 link gives.
static Fragment *finalGeometry(PropertyTask *task, bool *fromResult = 0)
{
  if (fromResult) *fromResult = false;
  if (!task) return 0;
  // A run from files ends in the .gro it wrote.
  if (TaskJob *run = dynamic_cast<TaskJob*>(task))
    if (GromacsCalc::isRun(run)) {
      Fragment *f = GromacsCalc::finalFragment(run);
      if (f && fromResult) *fromResult = !GromacsCalc::finalGro(run).empty();
      return f;
    }
  // An MD step of a code that stores a trajectory: the last frame in the
  // box it was written with.
  if (mdTrajectoryStep(task)) {
    Fragment *f = MdTrace::lastFrame(task);
    if (f && fromResult) *fromResult = true;
    if (f) return f;
  }
  if (ScanPoint::ensembleSize(task) > 0) {
    string w;
    Fragment *f = ScanPoint::fragment(task, "c1", w);
    if (f && fromResult) *fromResult = true;
    return f;
  }
  Fragment *f = task->fragment();
  if (f) {
    bool r = task->getFragmentStep(f, -1);
    if (fromResult) *fromResult = r;
  }
  return f;
}


bool WorkflowSteps::isOptimisation(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (!calc) return false;
  const string rt = calc->runtype().name();
  return rt == "Geometry" || rt == "GeoVib";
}


bool WorkflowSteps::isXtbOptimisation(Resource *step)
{
  return Launch::isXtbOptimisation(dynamic_cast<TaskJob*>(step));
}


bool WorkflowSteps::isScan(Resource *step)
{
  return ScanPoint::isScan(dynamic_cast<PropertyTask*>(step));
}


bool WorkflowSteps::hasResultGeometry(Resource *step)
{
  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  if (!task) return false;
  bool result = false;
  delete finalGeometry(task, &result);
  return result;
}


ResourceDescriptor::RUNSTATE WorkflowSteps::stateOf(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (calc) return calc->getState();
  // A run made from files is a task, not a calculation with a theory.
  TaskJob *run = dynamic_cast<TaskJob*>(step);
  return run ? run->getState() : ResourceDescriptor::STATE_ILLEGAL;
}


bool WorkflowSteps::isComplete(Resource *step)
{
  ResourceDescriptor::RUNSTATE s = stateOf(step);
  return s == ResourceDescriptor::STATE_COMPLETED ||
         s == ResourceDescriptor::STATE_LOADED;
}


bool WorkflowSteps::isLaunched(Resource *step)
{
  ResourceDescriptor::RUNSTATE s = stateOf(step);
  return s != ResourceDescriptor::STATE_CREATED &&
         s != ResourceDescriptor::STATE_READY;
}


string WorkflowSteps::defaultName(Session *wf, const Code& code)
{
  std::set<string> used;
  vector<Resource*> members = wf->getMembers();
  for (size_t i = 0; i < members.size(); i++) used.insert(members[i]->getName());
  string base = code.shortLabel;
  for (int n = 1;; n++) {
    string name = base + "-" + std::to_string(n);
    if (!used.count(name)) return name;
  }
}


namespace {
string nsKey(const char *suffix);
void applyDefaultTheory(Resource *step);
void carryMethod(Resource *source, Resource *made);
string carrySolvent(Resource *source, Resource *made);
bool isMethodKey(const string& key);
bool holdsLaunch(Resource *step, Resource *source, const string& link);
}

namespace {
// Set on a hand-made step whose source had not run when it was made.
const char *const kCarryPendingProp = ":workflow.carry";
// "centre radius" of the cluster a step takes from its source run.
const char *const kClusterProp = ":workflow.cluster";
// Marks the hand-made steps written and made Ready without their editor:
// the xTB optimisation New step inserts before CREST, and that CREST step.
const char *const kAutoReadyProp = ":workflow.auto";
// A step its user saved in the editor before its source had run: Created
// again, but not for want of settings.
const char *const kSetUpProp = ":workflow.setup";
}

namespace {
// Records how the taking of a source's result went: only a success ends the
// waiting, a failure is what the step's box says.
void settleCarry(Resource *step, const string& why)
{
  if (why.empty())
    step->addProp(VDoc::getEcceNamespace() + kCarryPendingProp, "");
  if (step->getProp(VDoc::getEcceNamespace() + WorkflowSteps::kNotReadyProp) != why)
    step->addProp(VDoc::getEcceNamespace() + WorkflowSteps::kNotReadyProp, why);
}

// A GROMACS step's files are complete once it has its source's final frame.
string takeFinalFrame(TaskJob *run, Resource *source)
{
  string why;
  const bool ok = GromacsCalc::continueFromFinal(run,
                      dynamic_cast<TaskJob*>(source), why);
  settleCarry(run, why);
  run->setState(ok ? ResourceDescriptor::STATE_READY
                   : ResourceDescriptor::STATE_CREATED);
  return why;
}

// Replaces frag by the cluster of whole molecules around atom `centre`.
bool cutClusterOf(Fragment *&frag, int centre, double radius, string& why)
{
  Fragment *cut = frag ? GromacsCalc::clusterFragment(*frag, centre, radius, why)
                       : 0;
  if (!cut) return false;
  delete frag;
  frag = cut;
  return true;
}
}

bool WorkflowSteps::offersCluster(Resource *source, ResourceType *toType)
{
  return source && toType && mdSource(source) &&
         toType->getContentType() != "ecceMdRun" &&
         !toType->getCodeEntry().mdTrajectory;
}


Fragment *WorkflowSteps::lastFrame(Resource *source)
{
  PropertyTask *task = dynamic_cast<PropertyTask*>(source);
  return task && isComplete(source) ? finalGeometry(task) : 0;
}


bool WorkflowSteps::clusterSize(const Fragment& frame, int centre, double radius,
                                int& atoms, int& molecules, string& why)
{
  atoms = molecules = 0;
  std::unique_ptr<Fragment> frag(GromacsCalc::clusterFragment(frame, centre, radius, why));
  const bool ok = frag != 0;
  if (ok) {
    atoms = (int)frag->numAtoms();
    // Molecules are the connected parts of the bond graph.
    vector<int> root(atoms);
    for (int i = 0; i < atoms; i++) root[i] = i;
    std::function<int(int)> find = [&](int i) {
      while (root[i] != i) i = root[i] = root[root[i]];
      return i;
    };
    std::unique_ptr<IBondList> bl(frag->bondIndices());
    for (size_t b = 0; bl && b < bl->mnumBonds; b++)
      root[find(bl->matomIndices[2*b])] = find(bl->matomIndices[2*b + 1]);
    for (int i = 0; i < atoms; i++)
      if (find(i) == i) molecules++;
  }
  return ok;
}


string WorkflowSteps::clusterNote(Resource *step)
{
  const string cluster = step ? step->getProp(VDoc::getEcceNamespace() +
                                              kClusterProp) : string();
  int centre = 0;
  double radius = 0;
  std::istringstream in(cluster);
  if (!(in >> centre >> radius) || centre < 1) return "";
  char r[32];
  snprintf(r, sizeof r, "%g", radius);
  return "cluster round atom " + std::to_string(centre) + ", " + r + " \xc3\x85";
}


Resource *WorkflowSteps::create(Session *wf, ResourceType *rt,
                                const string& name, Resource *source,
                                const Carry& carry, string& why)
{
  Resource *made = 0;
  try {
    // A scan point that cannot be found fails before anything is made.
    Fragment *pointFrag = 0;
    if (source && carry.geometry && !carry.point.empty()) {
      string pwhy;
      pointFrag = ScanPoint::fragment(dynamic_cast<PropertyTask*>(source),
                                      carry.point, pwhy);
      if (!pointFrag) throw InvalidException(pwhy, WHERE);
    }
    if (carry.clusterCentre > 0 && !(source && mdSource(source)))
      throw InvalidException("A cluster can only be cut from a molecular "
          "dynamics step (GROMACS or LAMMPS).", WHERE);
    if (rt && rt->getContentType() == "ecceMdRun") {
      // Its topology and settings are the user's files: they come only from
      // an earlier run of the same kind, as a copy.
      if (!source || !GromacsCalc::isRun(source))
        throw InvalidException("This step needs a topology, which only an "
            "earlier GROMACS step can give. To start from your own files, "
            "make the run with File > New > GROMACS Calculation from Files.",
            WHERE);
      EcceURL target = wf->getURL().getChild(name);
      if (!source->copy(target))
        throw InvalidException("The GROMACS step could not be copied", WHERE);
      made = EDSIFactory::getResource(target);
      TaskJob *run = dynamic_cast<TaskJob*>(made);
      if (!run) throw InvalidException("The step could not be created", WHERE);
      run->resetForRerun(ResourceDescriptor::STATE_READY);
      run->setState(ResourceDescriptor::STATE_READY);
      wf->addMember(made);
      wf->addLink(source, made, Session::INPUT_PROVIDER,
                  linkName(kGeometryLink, carry.point));
      wf->saveLinkbase();
      // Set even when empty: the copy has the source's own marks.
      settleCarry(made, "");
      if (carry.geometry) {
        made->addProp(VDoc::getEcceNamespace() + kCarryPendingProp, "geometry");
        if (isComplete(source)) why = takeFinalFrame(run, source);
      }
      return made;
    }
    made = wf->createChild(name, rt);
    if (!made) throw InvalidException("The step could not be created", WHERE);
    wf->addMember(made);
    if (source)
      wf->addLink(source, made, Session::INPUT_PROVIDER,
                  linkName(kGeometryLink, carry.point));
    wf->saveLinkbase();

    ICalculation *from = dynamic_cast<ICalculation*>(source);
    ICalculation *to = dynamic_cast<ICalculation*>(made);
    PropertyTask *fromTask = dynamic_cast<PropertyTask*>(source);
    ChemistryTask *toTask = dynamic_cast<ChemistryTask*>(made);
    const bool fromRun = fromTask && GromacsCalc::isRun(source);
    if ((from || fromRun) && to && fromTask && toTask) {
      if (carry.geometry) {
        Fragment *frag = pointFrag ? pointFrag : finalGeometry(fromTask);
        // Until the run is complete the step waits for its final frame.
        if (carry.clusterCentre > 0 && isComplete(source)) {
          string cwhy;
          if (!cutClusterOf(frag, carry.clusterCentre, carry.clusterRadius, cwhy))
            throw InvalidException("The cluster could not be cut: " + cwhy,
                                   WHERE);
        } else if (carry.clusterCentre > 0) {
          delete frag;
          frag = 0;
        }
        // A docked pose carries its ligand alone: the receptor would make an
        // unrunnable calculation of the whole complex (#1408).
        if (frag && !carry.atoms.empty()) {
          Fragment *part = new Fragment;
          for (size_t i = 0; i < carry.atoms.size(); i++) {
            const int a = carry.atoms[i];
            if (a < 0 || a >= (int)frag->numAtoms()) continue;
            TAtm *at = frag->atomRef(a);
            part->addAtom(at->atomicSymbol(), at->coordinates());
          }
          part->addCovalentBonds();
          delete frag;
          frag = part;
        }
        if (frag) {
          if (!carry.chargeMult) frag->charge(0);
          toTask->fragment(frag);
          delete frag;
        }
      }
      if (carry.chargeMult && from) {
        to->spinMultiplicity(from->spinMultiplicity());
        to->openShells(from->openShells());
      }
    }
    if (carry.method) carryMethod(source, made);
    carrySolvent(source, made);
    if (carry.hessian && canCarryHessian(source, rt)) {
      TaskJob *target = dynamic_cast<TaskJob*>(made);
      string hessWhy;
      if (!target ||
          !OrbitalGuess::attachHessian(target, dynamic_cast<TaskJob*>(source),
                                       hessWhy))
        throw InvalidException(hessWhy.empty() ? "The Hessian could not be "
                               "carried over" : hessWhy, WHERE);
    }
    // A source that has not run gives only its input structure; the step
    // takes the result when the source completes (refreshFromSources).
    if (source && carry.geometry && !isComplete(source))
      made->addProp(VDoc::getEcceNamespace() + kCarryPendingProp,
                    carry.chargeMult ? "geometry+charge" : "geometry");
    if (carry.clusterCentre > 0)
      made->addProp(VDoc::getEcceNamespace() + kClusterProp,
                    std::to_string(carry.clusterCentre) + " " +
                    std::to_string(carry.clusterRadius));
    // A step nobody has opened yet still shows a theory and run type (#910).
    applyDefaultTheory(made);
  }
  catch (InvalidException& ex) {
    why = ex.what();
    if (made) {
      try { wf->removeMember(made); } catch (...) {}
      made->remove();
    }
    return 0;
  }
  return made;
}


string WorkflowSteps::methodText(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  std::unique_ptr<TTheory> theory(calc ? calc->theory() : 0);
  if (!theory || theory->category().empty()) return "";
  string method, dispersion, solvent;
  std::unique_ptr<GUIValues> g(calc->guiparams());
  if (g)
    for (const auto& kv : *g) {
      const string& key = kv.first;
      if (!kv.second || !kv.second->m_sensitive || !isMethodKey(key)) continue;
      string value = kv.second->getValueAsString();
      value = value.substr(0, value.find(" ("));    // "B3LYP (hybrid)"
      if (value.empty() || strncasecmp(value.c_str(), "none", 4) == 0) continue;
      auto ends = [&key](const char *e) {
        const size_t n = strlen(e);
        return key.size() >= n && key.compare(key.size() - n, n, e) == 0;
      };
      if (ends("XCFunctionals") || ends(".Functional")) method = value;
      else if (ends(".Dispersion")) dispersion = value;
      else if (ends(".Solvent") || ends(".Solvent.Name")) solvent = value;
    }
  if (method.empty() || theory->category() == "SCF") method = theory->name();
  std::unique_ptr<TGBSConfig> gbs(calc->gbsConfig());
  if (gbs && !gbs->name().empty()) method += ", " + gbs->name();
  if (!dispersion.empty()) method += ", dispersion " + dispersion;
  if (!solvent.empty()) method += ", solvent " + solvent;
  return method;
}


bool WorkflowSteps::canCarryMethod(Resource *source, ResourceType *toType)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(source);
  if (!calc || !toType || !source->getDescriptor() ||
      source->getDescriptor()->getName() != toType->getName())
    return false;
  std::unique_ptr<TTheory> theory(calc->theory());
  return theory && !theory->category().empty() && theory->category() != "FF";
}


Resource *WorkflowSteps::methodSource(const vector<Resource*>& sources,
                                      ResourceType *toType)
{
  for (Resource *s : sources) if (canCarryMethod(s, toType)) return s;
  return 0;
}


string WorkflowSteps::methodNote(Resource *source, ResourceType *toType)
{
  const string text = methodText(source);
  if (text.empty() || !toType) return "";
  if (canCarryMethod(source, toType)) return "From " + source->getName() + ": " + text + ".";
  if (source->getDescriptor() && source->getDescriptor()->getName() == toType->getName())
    return "";
  string solvent;
  ICalculation *calc = dynamic_cast<ICalculation*>(source);
  std::unique_ptr<GUIValues> g(calc ? calc->guiparams() : 0);
  if (g && source->getDescriptor())
    solvent = SolventCarry::note(source->getDescriptor()->getCodeEntry().code, *g,
                                 toType->getCodeEntry().code);
  return "The method is not taken over, because " + source->getName() + " is of another code: " +
         text + ". Choose the method in the Calculation Editor." +
         (solvent.empty() ? "" : " " + solvent);
}


bool WorkflowSteps::isEnsemble(Resource *step)
{
  return ScanPoint::ensembleSize(dynamic_cast<PropertyTask*>(step)) > 0;
}


vector<Resource*> WorkflowSteps::createBest(Session *wf, ResourceType *rt,
                                            const string& name,
                                            Resource *source, int n,
                                            const Carry& carry, string& why)
{
  const int size = ScanPoint::ensembleSize(dynamic_cast<PropertyTask*>(source));
  if (size >= 1 && (n < 1 || n > size)) {
    char buf[96];
    snprintf(buf, sizeof buf, "The ensemble has %d conformers; %d asked for.",
             size, n);
    why = buf;
    return vector<Resource*>();
  }
  vector<int> ranks;
  for (int k = 1; k <= n; k++) ranks.push_back(k);
  return createRanks(wf, rt, name, source, ranks, carry, why);
}


vector<Resource*> WorkflowSteps::createRanks(Session *wf, ResourceType *rt,
                                             const string& name,
                                             Resource *source,
                                             const vector<int>& ranks,
                                             const Carry& carry, string& why)
{
  vector<Resource*> made;
  PropertyTask *task = dynamic_cast<PropertyTask*>(source);
  const int size = ScanPoint::ensembleSize(task);
  if (size < 1) {
    why = "The source has no conformer or pose ensemble.";
    return made;
  }
  for (size_t r = 0; r < ranks.size(); r++) {
    const int k = ranks[r];
    if (k < 1 || k > size) {
      why = "The ensemble has " + std::to_string(size) + " members; rank " +
            std::to_string(k) + " asked for.";
      return made;
    }
  }
  for (size_t r = 0; r < ranks.size(); r++) {
    const int k = ranks[r];
    Carry c = carry;
    c.point = "c" + std::to_string(k);
    Resource *step = create(wf, rt, name + "-conf" + std::to_string(k), source,
                            c, why);
    if (!step) {
      for (size_t i = 0; i < made.size(); i++) {
        try { wf->removeMember(made[i]); } catch (...) {}
        made[i]->remove();
      }
      made.clear();
      return made;
    }
    char note[200];
    if (ScanPoint::ensembleIsSites(task))
      snprintf(note, sizeof note,
               "Site %d of %d from %s, E - E(host) %.3f eV (MLP only).",
               k, size, source->getName().c_str(),
               ScanPoint::conformerEnergy(task, k));
    else if (ScanPoint::ensembleIsPoses(task))
      snprintf(note, sizeof note,
               "Pose %d of %d from %s, score %.3f kcal/mol "
               "(within this docking run only).",
               k, size, source->getName().c_str(),
               ScanPoint::conformerEnergy(task, k));
    else
      snprintf(note, sizeof note,
               "Conformer %d of %d from %s, relative energy %.3f kcal/mol "
               "(within the CREST method only).",
               k, size, source->getName().c_str(),
               ScanPoint::conformerEnergy(task, k));
    step->addProp(VDoc::getEcceNamespace() + ":annotation", note);
    made.push_back(step);
  }
  return made;
}


vector<Resource*> WorkflowSteps::createPatterns(Session *wf, ResourceType *rt,
                                                const string& name,
                                                Resource *source,
                                                const Carry& carry, string& why)
{
  vector<Resource*> made;
  PropertyTask *task = dynamic_cast<PropertyTask*>(source);
  vector<ScanPoint::Pattern> pats;
  if (!ScanPoint::ensemblePatterns(task, pats, why)) return made;
  const int size = ScanPoint::ensembleSize(task);
  for (size_t k = 0; k < pats.size(); k++) {
    Carry c = carry;
    c.point = "c" + std::to_string(pats[k].rank);
    Resource *step = create(wf, rt, name + "-pat" + std::to_string(k + 1),
                            source, c, why);
    if (!step) {
      for (size_t i = 0; i < made.size(); i++) {
        try { wf->removeMember(made[i]); } catch (...) {}
        made[i]->remove();
      }
      made.clear();
      return made;
    }
    char note[400];
    snprintf(note, sizeof note,
             "Pattern %d of %d, %s (%d of %d conformers): conformer %d of %s, "
             "relative energy %.3f kcal/mol (within the CREST method only).",
             (int)k + 1, (int)pats.size(), pats[k].label.c_str(),
             pats[k].count, size, pats[k].rank, source->getName().c_str(),
             pats[k].relative);
    step->addProp(VDoc::getEcceNamespace() + ":annotation", note);
    made.push_back(step);
  }
  return made;
}


string WorkflowSteps::stepTag(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (!calc) return "";
  const string rt = calc->runtype().name();
  if (rt.empty()) return "";
  if (isScan(step) && rt != "IRC") return "Scan";
  if (rt.compare(0, 16, "Transition State") == 0) {
    const bool neb = rt.find("NEB") != string::npos;
    const bool ends = rt.find("Two Ends") != string::npos;
    const bool opt = rt.find("Opt-TS") != string::npos;
    string how = neb ? "NEB" : ends ? "two ends" : opt ? "Opt-TS" : "QST";
    if (how == "QST") {
      GUIValues *g = calc->guiparams();
      GUIValue *guess = g ? g->get("ES.Runtype.GeomOpt.QSTGuess") : 0;
      GUIValue *prod = g ? g->get("ES.Runtype.GeomOpt.QSTProduct") : 0;
      if (guess && !guess->getValueAsString().empty()) how += "3";
      else if (prod && !prod->getValueAsString().empty()) how += "2";
      delete g;
    }
    return "TS (" + how + ")" + (rt.find("+ Freq") != string::npos ? " + freq" : "");
  }
  if (rt == "Geometry") return "Opt";
  if (rt == "GeoVib") return "Opt + freq";
  if (rt == "Vibration") return "Freq";
  if (rt == "Energy" || rt == "Energy only") return "Single point";
  if (rt == "Gradient") return "Gradient";
  if (rt == "IRC") return "IRC";
  if (rt == "Conformer Search" || rt == "Conformer search (simple)" ||
      rt == "Conformer Search (GOAT)")
    return "Conformer search";
  if (rt == "Molecular Dynamics") return "MD";
  if (rt == "Docking (aISS)" || rt == "Docking (Vina)") return "Docking";
  return rt;
}


bool WorkflowSteps::canJoin(const Code& code)
{
  return !joinRunType(code).empty();
}


string WorkflowSteps::joinCodesText()
{
  string names;
  for (const Code& c : codes())
    if (canJoin(c)) names += (names.empty() ? "" : ", ") + c.shortLabel;
  return "Only these codes make a step from a reactant and a product: " +
         (names.empty() ? string("none") : names) + ".";
}


string WorkflowSteps::joinRunType(const Code& code)
{
  string rt;
  for (ResourceType *t :
       ResourceDescriptor::getResourceDescriptor().getResourceTypes())
    if (t->getName() == code.typeName && !t->getApplicationType().empty()) {
      const JCode *jcode =
          CodeFactory::lookup(t->getApplicationType().c_str());
      if (jcode) jcode->get_string("TwoEndsRunType", rt);
      break;
    }
  return rt;
}


vector<WorkflowSteps::JoinSource>
WorkflowSteps::defaultRoles(const vector<Resource*>& sources)
{
  vector<JoinSource> out;
  const bool guess = sources.size() >= 3;
  int scan = -1;
  if (guess)
    for (size_t i = 0; i < sources.size() && scan < 0; i++)
      if (isScan(sources[i])) scan = (int)i;
  if (guess && scan < 0) scan = (int)sources.size() - 1;
  int next = 0;
  for (size_t i = 0; i < sources.size(); i++) {
    JoinSource js = {sources[i], "", ""};
    if ((int)i == scan) {
      js.role = "tsguess";
      if (isScan(sources[i])) js.point = "max";
    } else {
      js.role = next++ == 0 ? "reactant" : "product";
      if (isScan(sources[i])) js.point = "last";
    }
    out.push_back(js);
  }
  return out;
}


string WorkflowSteps::checkRoles(const vector<JoinSource>& sources)
{
  int n[3] = {0, 0, 0};
  for (size_t i = 0; i < sources.size(); i++) {
    const string& r = sources[i].role;
    if (r == "reactant") n[0]++;
    else if (r == "product") n[1]++;
    else if (r == "tsguess") n[2]++;
    else return "Every source needs a role: reactant, product or TS guess.";
    if (!ScanPoint::valid(sources[i].point))
      return "A scan point is last, maximum or a number.";
  }
  if (sources.size() < 2 || sources.size() > 3)
    return "A join takes two or three steps.";
  if (n[0] != 1 || n[1] != 1)
    return "There must be exactly one reactant and one product.";
  if (n[2] > 1) return "There can be only one TS guess.";
  return "";
}


Resource *WorkflowSteps::createJoin(Session *wf, ResourceType *rt,
                                    const string& name,
                                    const vector<JoinSource>& sources,
                                    string& why, bool method)
{
  const Code *code = 0;
  for (size_t i = 0; i < codes().size(); i++)
    if (rt->getName() == codes()[i].typeName) code = &codes()[i];
  if (!code || !canJoin(*code)) {
    why = joinCodesText();
    return 0;
  }
  why = checkRoles(sources);
  if (!why.empty()) return 0;

  const bool neb = tsEndsOf(joinRunType(*code)) == TS_ENDS_XYZ;
  string picks[3];
  const JoinSource *reactant = 0;
  for (size_t i = 0; i < sources.size(); i++) {
    const JoinSource& js = sources[i];
    int slot = js.role == "reactant" ? 0 : js.role == "product" ? 1 : 2;
    if (slot == 0) reactant = &js;
    picks[slot] = qstMakePick(js.step->getURL().toString(), js.point);
    // Every structure must be there before the step exists.
    vector<string> el;
    vector<double> xyz;
    bool opt;
    string w;
    if (!qstPickStructure(picks[slot], el, xyz, opt, 0, &w)) {
      why = js.step->getName() + " has no structure to take" +
            (w.empty() ? "." : ": " + w);
      return 0;
    }
  }

  Resource *made = 0;
  try {
    made = wf->createChild(name, rt);
    if (!made) throw InvalidException("The step could not be created", WHERE);
    wf->addMember(made);
    for (size_t i = 0; i < sources.size(); i++)
      wf->addLink(sources[i].step, made, Session::INPUT_PROVIDER,
                  linkName(sources[i].role, sources[i].point));
    wf->saveLinkbase();

    ICalculation *to = dynamic_cast<ICalculation*>(made);
    ChemistryTask *toTask = dynamic_cast<ChemistryTask*>(made);
    ICalculation *from = dynamic_cast<ICalculation*>(reactant->step);
    if (!to || !toTask)
      throw InvalidException("The step is not a calculation", WHERE);
    Fragment *frag = qstReactantFragment(picks[0]);
    if (!frag)
      throw InvalidException("The reactant has no structure", WHERE);
    toTask->fragment(frag);
    delete frag;
    if (from) {
      to->spinMultiplicity(from->spinMultiplicity());
      to->openShells(from->openShells());
    }

    // The keys the TS Search of the Calculation Editor stores.
    TRunType runtype;
    runtype.name(joinRunType(*code));
    to->runtype(runtype);
    if (method) {
      vector<Resource*> from(1, reactant->step);
      for (const JoinSource& js : sources) from.push_back(js.step);
      carryMethod(methodSource(from, rt), made);
    }
    carrySolvent(reactant->step, made);
    const char *keys[3] = {
      neb ? "ES.Runtype.NEB.Reactant" : "ES.Runtype.GeomOpt.QSTReactant",
      neb ? "ES.Runtype.NEB.Product" : "ES.Runtype.GeomOpt.QSTProduct",
      neb ? "ES.Runtype.NEB.Guess" : "ES.Runtype.GeomOpt.QSTGuess"};
    GUIValues *g = to->guiparams();
    if (!g) g = new GUIValues();
    for (int k = 0; k < 3; k++) {
      if (picks[k].empty()) continue;
      GUIValue *e = new GUIValue();
      e->m_key = keys[k];
      e->m_type = "menu_input";
      e->m_sensitive = true;
      e->m_write = true;
      g->set(e->m_key, e);
      e->setValue(picks[k]);
    }
    to->guiparams(g);
    delete g;
  }
  catch (InvalidException& ex) {
    why = ex.what();
    if (made) {
      try { wf->removeMember(made); } catch (...) {}
      made->remove();
    }
    return 0;
  }
  return made;
}


namespace {
struct Walk {
  vector<Session::Link*> links;
  vector<WorkflowSteps::Node> out;
  std::set<const Resource*> seen;
  std::map<const Resource*, vector<WorkflowSteps::Incoming> > in;

  bool allSeen(const Resource *step) const {
    std::map<const Resource*, vector<WorkflowSteps::Incoming> >::const_iterator
        it = in.find(step);
    if (it == in.end()) return false;
    const vector<WorkflowSteps::Incoming> &v = it->second;
    for (size_t i = 0; i < v.size(); i++)
      if (!seen.count(v[i].source)) return false;
    return true;
  }

  // A step with several sources is reached from the last of them.
  void go(Resource *step) {
    if (!seen.insert(step).second) return;
    WorkflowSteps::Node n;
    n.step = step;
    n.in = in[step];
    n.source = n.in.size() == 1 ? n.in[0].source : 0;
    n.depth = 0;
    out.push_back(n);
    for (size_t i = 0; i < links.size(); i++)
      if (links[i]->linkType == Session::INPUT_PROVIDER &&
          links[i]->source == step && allSeen(links[i]->target))
        go(links[i]->target);
  }
};
}


vector<WorkflowSteps::Node> WorkflowSteps::tree(Session *wf)
{
  Walk walk;
  walk.links = wf->getLinks();
  vector<Resource*> members = wf->getMembers();
  for (size_t i = 0; i < members.size(); i++) walk.in[members[i]];
  for (size_t k = 0; k < walk.links.size(); k++)
    if (walk.links[k]->linkType == Session::INPUT_PROVIDER &&
        walk.in.count(walk.links[k]->target) && walk.in.count(walk.links[k]->source))
      walk.in[walk.links[k]->target].push_back(
          {walk.links[k]->source, walk.links[k]->linkName});
  for (size_t i = 0; i < members.size(); i++)
    if (walk.in[members[i]].empty()) walk.go(members[i]);

  std::map<const Resource*, int> depth;
  for (size_t i = 0; i < walk.out.size(); i++) {
    Node &n = walk.out[i];
    for (size_t k = 0; k < n.in.size(); k++)
      n.depth = std::max(n.depth, depth[n.in[k].source] + 1);
    depth[n.step] = n.depth;
  }
  return walk.out;
}


string WorkflowSteps::untouchedRunType(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  TaskJob *job = dynamic_cast<TaskJob*>(step);
  if (!calc || !job || job->getState() != ResourceDescriptor::STATE_CREATED)
    return "";
  for (const char *prop : {":recipe.step", kAutoReadyProp, kSetUpProp})
    if (!step->getProp(nsKey(prop)).empty()) return "";
  // Any run type but the code's first one was chosen (a join).
  const string rt = calc->runtype().name();
  const JCode *code = job->application();
  std::unique_ptr<TTheory> theory(calc->theory());
  if (rt.empty() || !code || !theory) return "";
  std::unique_ptr<vector<TRunType> > types(code->runTypes(theory.get()));
  return types && types->size() > 1 && (*types)[0].name() == rt ? rt : "";
}


vector<Resource*> WorkflowSteps::readySteps(Session *wf, vector<string> *waiting,
                                            vector<string> *excluded,
                                            vector<string> *guesses)
{
  vector<Resource*> ready;
  vector<Node> nodes = tree(wf);
  // Steps that only lend their structure to a join as its guess.
  std::set<const Resource*> lends, needed;
  for (const Node& n : nodes)
    for (const Incoming& in : n.in)
      (holdsLaunch(n.step, in.source, in.name) || isComplete(in.source)
           ? needed : lends).insert(in.source);
  for (size_t i = 0; i < nodes.size(); i++) {
    Resource *step = nodes[i].step;
    if (isLaunched(step)) continue;
    // An excluded step is not launched (#617).
    if (!step->getProp(VDoc::getEcceNamespace() + ":excluded").empty()) {
      if (excluded) excluded->push_back(step->getName());
      continue;
    }
    bool sourcesDone = true;
    for (size_t k = 0; k < nodes[i].in.size(); k++)
      if (holdsLaunch(step, nodes[i].in[k].source, nodes[i].in[k].name))
        sourcesDone = false;
    if (lends.count(step) && !needed.count(step)) {
      if (guesses) guesses->push_back(step->getName());
      continue;
    }
    if (sourcesDone) ready.push_back(step);
    else if (waiting) waiting->push_back(step->getName());
  }
  return ready;
}


std::map<Resource*, string> WorkflowSteps::stepBlockers(Session *wf)
{
  std::map<Resource*, string> out;
  vector<Node> nodes = tree(wf);
  for (size_t i = 0; i < nodes.size(); i++) {
    Resource *step = nodes[i].step;
    if (isLaunched(step)) { out[step] = "already run"; continue; }
    if (!step->getProp(VDoc::getEcceNamespace() + ":excluded").empty()) {
      out[step] = "excluded";
      continue;
    }
    string waiting;
    for (size_t k = 0; k < nodes[i].in.size(); k++)
      if (holdsLaunch(step, nodes[i].in[k].source, nodes[i].in[k].name))
        waiting += (waiting.empty() ? "" : ", ") + nodes[i].in[k].source->getName();
    if (!waiting.empty()) out[step] = "waiting for " + waiting;
  }
  return out;
}


bool WorkflowSteps::autoRun(Session *wf)
{
  return wf && wf->getProp(VDoc::getEcceNamespace() + ":autorun") == "1";
}


void WorkflowSteps::setAutoRun(Session *wf, bool on)
{
  if (wf) wf->addProp(VDoc::getEcceNamespace() + ":autorun", on ? "1" : "0");
  if (!on) setRunStarted(wf, false);
}


bool WorkflowSteps::runStarted(Session *wf)
{
  return wf && wf->getProp(VDoc::getEcceNamespace() + ":autorun.started") == "1";
}


void WorkflowSteps::setRunStarted(Session *wf, bool on)
{
  // Stored on the workflow, so a run goes on after an Organizer restart.
  if (wf && runStarted(wf) != on)
    wf->addProp(VDoc::getEcceNamespace() + ":autorun.started", on ? "1" : "0");
}


bool WorkflowSteps::allComplete(Session *wf)
{
  if (!wf) return false;
  for (Resource *m : wf->getMembers())
    if (!isComplete(m)) return false;
  return true;
}


namespace {
string sourcesText(const WorkflowSteps::Node& n)
{
  if (n.in.empty()) return "-";
  string out;
  for (size_t i = 0; i < n.in.size(); i++)
    out += (i ? "+" : "") + n.in[i].source->getName();
  return out;
}
}


string WorkflowSteps::info(Session *wf)
{
  std::ostringstream out;
  vector<Node> nodes = tree(wf);
  for (size_t i = 0; i < nodes.size(); i++) {
    Resource *step = nodes[i].step;
    ICalculation *calc = dynamic_cast<ICalculation*>(step);
    PropertyTask *task = dynamic_cast<PropertyTask*>(step);
    Fragment *frag = task ? task->fragment() : 0;
    const Code *code = codeOf(step);
    if (i) out << "|";
    out << step->getName() << " " << (code ? code->shortLabel : "?") << " "
        << ResourceUtils::stateToString(stateOf(step)) << " "
        << sourcesText(nodes[i]) << " "
        << "charge=" << (frag ? frag->charge() : -99) << " "
        << "mult=" << (calc ? (int)calc->spinMultiplicity() : -1) << " "
        << "atoms=" << (frag ? (int)frag->numAtoms() : -1);
    if (needsStructure(step, !nodes[i].in.empty())) out << " needs=1";
    TTheory *th = calc ? calc->theory() : 0;
    if (th && !th->name().empty()) out << " theory=" << th->name();
    delete th;
    if (calc && !calc->runtype().name().empty())
      out << " runtype=" << calc->runtype().name();
    if (!stepTag(step).empty()) {
      string tag = stepTag(step);
      std::replace(tag.begin(), tag.end(), ' ', '_');
      out << " tag=" << tag;
    }
    GUIValues *gv = calc ? calc->guiparams() : 0;
    GUIValue *xc = gv ? gv->get("ES.Theory.DFT.XCFunctionals") : 0;
    if (xc && !xc->getValueAsString().empty()) {
      string v = xc->getValueAsString();
      std::replace(v.begin(), v.end(), ' ', '_');
      out << " xc=" << v;
    }
    if (gv && code) {
      string model, solvent;
      auto value = [&](const char *key) {
        GUIValue *v = gv->get(key);
        return v ? v->getValueAsString() : string();
      };
      if (code->code == "CREST" || code->code == "xTB") {
        model = value("ES.Theory.Solvent.Model");
        solvent = value("ES.Theory.Solvent.Name");
      } else if (code->code == "ORCA") {
        model = value("ES.Theory.SCF.UseSolvation") == "1" ? value("ES.Theory.SCF.SolvationModel") : "None";
        solvent = value("ES.Theory.SCF.Solvent");
      } else if (code->code == "Gaussian-16") {
        model = value("ES.Theory.SCF.UseSCRF") == "1" ? value("ES.Theory.SCF.SCRF") : "None";
        solvent = value("ES.Theory.SCF.Solvent");
      } else if (code->code == "ECCE-QM") {
        solvent = value("ES.Theory.ECCEQM.Solvent");
        model = solvent == "None" || solvent.empty() ? "None" : "CPCM";
      } else if (code->code == "ECCE-SE") {
        solvent = value("ES.Theory.ECCESE.Solvent");
        model = solvent == "None" || solvent.empty() ? "None" : "CPCM";
      }
      if (!model.empty()) out << " solvent-model=" << model << " solvent=" << solvent;
      const char *toggleKey = code->code == "Gaussian-16" ? "ES.Theory.SCF.UseSCRF"
                              : code->code == "ORCA" ? "ES.Theory.SCF.UseSolvation" : "";
      GUIValue *toggle = gv->get(toggleKey);
      if (toggle) out << " solvent-toggle-type=" << toggle->m_type;
    }
    delete gv;
    TGBSConfig *gbs = calc ? calc->gbsConfig() : 0;
    if (gbs && !gbs->name().empty()) out << " basis=" << gbs->name();
    string level = methodText(step);
    std::replace(level.begin(), level.end(), ' ', '_');
    std::replace(level.begin(), level.end(), '|', '/');
    if (!level.empty()) out << " method=" << level;
    delete gbs;
    TaskJob *job = dynamic_cast<TaskJob*>(step);
    if (job && job->hasHessianInput())
      out << " hess=" << job->getProp(TaskJob::hessianFromSourceProp());
    // The cell of a periodic step (a/b/c vectors), so a test sees it carried.
    if (frag)
      if (LatticeDef *lat = frag->getLattice())
        if (vector<MPoint> *v = lat->toVectors()) {
          char buf[128];
          out << " cell=";
          for (size_t k = 0; k < 3 && k < v->size(); k++) {
            snprintf(buf, sizeof buf, "%s%.5f,%.5f,%.5f", k ? "/" : "",
                     (*v)[k].x(), (*v)[k].y(), (*v)[k].z());
            out << buf;
          }
          delete v;
        }
    if (frag && frag->numAtoms() > 0) {
      const double *c = frag->atomRef(0)->coordinates();
      out << " xyz0=" << c[0] << "," << c[1] << "," << c[2];
      bool result = false;
      Fragment *last = finalGeometry(task, &result);
      if (result) {
        const double *f = last->atomRef(0)->coordinates();
        out << " final0=" << f[0] << "," << f[1] << "," << f[2];
      }
      delete last;
    }
    delete frag;
  }
  out << " links:";
  vector<Session::Link*> links = wf->getLinks();
  for (size_t i = 0; i < links.size(); i++)
    if (links[i]->linkType == Session::INPUT_PROVIDER)
      out << " " << links[i]->source->getName() << ">"
          << links[i]->target->getName() << ":" << links[i]->linkName;
  return out.str();
}


// ---- recipes (#710) ----

namespace {

const string kRecipeProp = ":recipe";

string nsKey(const char *suffix)
{
  return VDoc::getEcceNamespace() + suffix;
}

string uniqueName(Session *wf, const string& want)
{
  std::set<string> used;
  vector<Resource*> members = wf->getMembers();
  for (size_t i = 0; i < members.size(); i++) used.insert(members[i]->getName());
  if (!used.count(want)) return want;
  for (int n = 2;; n++) {
    string name = want + "-" + std::to_string(n);
    if (!used.count(name)) return name;
  }
}

const WorkflowSteps::Code *codeByLabel(const string& label)
{
  for (size_t i = 0; i < WorkflowSteps::codes().size(); i++)
    if (label == WorkflowSteps::codes()[i].shortLabel) return &WorkflowSteps::codes()[i];
  return 0;
}

ResourceType *typeNamed(const string& name)
{
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == name) return types[i];
  return 0;
}

void setKey(GUIValues *g, const string& key, const string& value)
{
  GUIValue *e = g->get(key);
  if (!e) {
    e = new GUIValue();
    e->m_key = key;
    e->m_type = "menu_input";
    e->m_sensitive = true;
    e->m_write = true;
    g->set(key, e);
  }
  e->setValue(value);
}

// The library names d and p polarisation with stars; a recipe may use either.
string libraryBasisName(const string& name)
{
  string n = name;
  const char *from[2] = {"(d,p)", "(d)"}, *to[2] = {"**", "*"};
  for (int k = 0; k < 2; k++) {
    size_t at = n.find(from[k]);
    if (at != string::npos) n.replace(at, strlen(from[k]), to[k]);
  }
  return n;
}

// A recipe method names a functional as the papers do (M06-2X, wB97X-D);
// the codes' choice lists drop dashes, so compare without them.
string methodKey(const string& m)
{
  string k;
  for (char c : m) if (c != '-' && c != ' ') k += (char)tolower((unsigned char)c);
  return k;
}

// Stores the role's method as the step's theory and functional, for codes
// whose functional list is known here (see WorkflowSteps::methodValue).
void applyRoleMethod(Resource *step)
{
  const string method = step->getProp(nsKey(":recipe.method"));
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (method.empty() || !calc) return;
  if (calc->getState() >= ResourceDescriptor::STATE_SUBMITTED) return;
  const string type = step->getDescriptor() ? step->getDescriptor()->getName() : "";
  const bool hf = methodKey(method) == "hf";
  const string value = hf ? "" : WorkflowSteps::methodValue(type, method);
  if (!hf && value.empty()) return;
  // ECCE-QM names its theories after the category ("DFT", "HF"); an open
  // shell (a fragment that is a radical) needs the unrestricted theory.
  const bool qm = type == "ecceqm_es";
  const bool open = calc->spinMultiplicity() > SpinMult::singlet;
  // An open-shell fragment of a fragment analysis runs restricted open
  // shell: its orbitals must serve as one set for both spins of the complex.
  const bool fragment = atoi(step->getProp(nsKey(":recipe.fragment")).c_str()) > 0;
  const string openHf = fragment ? "ROHF" : "UHF", openDft = fragment ? "RODFT" : "UDFT";
  TTheory theory(hf ? "SCF" : "DFT", qm ? (hf ? "HF" : "DFT")
                                        : hf ? (open ? openHf : "RHF") : (open ? openDft : "RDFT"));
  calc->theory(&theory);
  if (hf) return;
  GUIValues *g = calc->guiparams();
  if (!g) g = new GUIValues();
  setKey(g, "ES.Theory.DFT.XCFunctionals", value);
  calc->guiparams(g);
  delete g;
}

// A step nobody has opened in the Calculation Editor stores no theory, so
// the Calculation panel shows none (#910).  Store the first theory its code
// offers for the run type, as the editor's list would; codes whose theory is
// set from a recipe method (applyRoleMethod) already have one.
void applyDefaultTheory(Resource *step)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  TaskJob *job = dynamic_cast<TaskJob*>(step);
  const JCode *jcode = job ? job->application() : 0;
  if (!calc || !jcode) return;
  TTheory *have = calc->theory();
  const bool set = have && !have->category().empty();
  delete have;
  if (set) return;
  const string rt = calc->runtype().name();
  vector<TTheory> *theories = jcode->theories();
  if (!theories) return;
  for (size_t i = 0; i < theories->size(); i++) {
    vector<TRunType> *types = jcode->runTypes(&(*theories)[i]);
    bool ok = rt.empty();
    for (size_t k = 0; types && k < types->size() && !ok; k++)
      ok = (*types)[k].name() == rt;
    if (ok) {
      calc->theory(&(*theories)[i]);
      if (rt.empty() && types && !types->empty())
        calc->runtype((*types)[0]);
      return;
    }
  }
}

// Settings of one run rather than of its level of theory: excited states,
// EPR and starting orbitals belong to the source's own question, and a force
// field's build settings would pack the box a second time.
bool isMethodKey(const string& key)
{
  if (key.compare(0, 10, "ES.Theory.") != 0) return false;
  for (const char *part : {".TDDFT.", ".EPR.", "Guess", "PointCharge"})
    if (key.find(part) != string::npos) return false;
  return true;
}

// The run type is a search for, or a path from, a transition state: its
// output has no use for population analysis at every structure.
bool isPathRun(const string& runtype)
{
  return runtype.find("Transition") != string::npos ||
         runtype.find("IRC") != string::npos ||
         runtype.find("Scan") != string::npos ||
         runtype.find("NEB") != string::npos;
}

bool isChargeKey(const string& key)
{
  for (const char *part : {"ESPCharges", "UseHirshfeld", "UseMayer", "UseNBO",
                           "NBOVersion", "UseAIM", ".AIM."})
    if (key.find(part) != string::npos) return true;
  return false;
}

// The source's basis set for the elements of `made`; false when one of them
// has none, or when a set per atom no longer meets the same atoms.
bool carryBasis(ICalculation *from, ICalculation *to, Fragment *was, Fragment *is)
{
  std::unique_ptr<TGBSConfig> cfg(from->gbsConfig());
  if (!cfg || cfg->empty() || !is || is->numAtoms() == 0) return false;
  bool same = was && was->numAtoms() == is->numAtoms();
  std::set<string> now;
  for (size_t i = 0; i < is->numAtoms(); i++) {
    now.insert(is->atomRef(i)->atomicSymbol());
    if (same && string(was->atomRef(i)->atomicSymbol()) !=
                is->atomRef(i)->atomicSymbol())
      same = false;
  }
  if (!same) {
    if (cfg->type() == TGBSConfig::atom) return false;
    std::unique_ptr<set<string, less<string> > > have(cfg->elements());
    if (!have) return false;
    for (const string& el : now) if (!have->count(el)) return false;
    bool extra = false;
    for (const string& el : *have) if (!now.count(el)) extra = true;
    if (extra) {
      cfg->splitGroups();
      for (const string& el : *have)
        if (!now.count(el)) cfg->remove(el.c_str());
    }
  }
  return to->gbsConfig(cfg.get());
}

// The level of theory of a source of the same code: the theory, its settings
// and the basis set.  A run type already set (a join's) must allow it.
void carryMethod(Resource *source, Resource *made)
{
  if (!source || !made || !source->getDescriptor() || !made->getDescriptor() ||
      !WorkflowSteps::canCarryMethod(source, made->getDescriptor()))
    return;
  ICalculation *from = dynamic_cast<ICalculation*>(source);
  ICalculation *to = dynamic_cast<ICalculation*>(made);
  const JCode *code = to ? to->application() : 0;
  if (!from || !to || !code) return;
  std::unique_ptr<TTheory> theory(from->theory());
  std::unique_ptr<vector<TRunType> > types(code->runTypes(theory.get()));
  if (!types || types->empty()) return;
  string rt = to->runtype().name();
  bool allowed = rt.empty();
  for (const TRunType& t : *types) if (t.name() == rt) allowed = true;
  if (!allowed) return;
  to->theory(theory.get());
  if (rt.empty()) {
    to->runtype((*types)[0]);
    rt = (*types)[0].name();
  }
  std::unique_ptr<GUIValues> had(from->guiparams());
  if (had) {
    std::unique_ptr<GUIValues> g(to->guiparams());
    if (!g) g.reset(new GUIValues());
    for (const auto& kv : *had)
      if (kv.second && isMethodKey(kv.first) &&
          !(isChargeKey(kv.first) && isPathRun(rt)))
        g->set(kv.first, new GUIValue(*kv.second));
    to->guiparams(g.get());
  }
  std::unique_ptr<Fragment> was(from->fragment()), is(to->fragment());
  if (code->theoryNeedsBasis(*theory)) carryBasis(from, to, was.get(), is.get());
}

// The solvent of a source of another code, whose method cannot be carried.
string carrySolvent(Resource *source, Resource *made)
{
  if (!source || !made || !source->getDescriptor() || !made->getDescriptor() ||
      source->getDescriptor()->getName() == made->getDescriptor()->getName())
    return "";
  ICalculation *from = dynamic_cast<ICalculation*>(source);
  ICalculation *to = dynamic_cast<ICalculation*>(made);
  std::unique_ptr<GUIValues> had(from ? from->guiparams() : 0);
  if (!had || !to) return "";
  std::unique_ptr<GUIValues> g(to->guiparams());
  if (!g) g.reset(new GUIValues());
  const string said = SolventCarry::carry(source->getDescriptor()->getCodeEntry().code, *had,
                                          made->getDescriptor()->getCodeEntry().code, *g);
  if (!g->empty()) to->guiparams(g.get());
  return said;
}

// True while `step` must wait for `source`.  The guess of a hand-made join
// is only a structure; a recipe plans its guess as a run of its own.
bool holdsLaunch(Resource *step, Resource *source, const string& link)
{
  if (WorkflowSteps::isComplete(source)) return false;
  string role, point;
  WorkflowSteps::splitLinkName(link, role, point);
  if (role != "tsguess" || !step->getProp(nsKey(":recipe.step")).empty())
    return true;
  vector<string> el;
  vector<double> xyz;
  bool opt;
  return !qstPickStructure(qstMakePick(source->getURL().toString(), point),
                           el, xyz, opt, 0, 0);
}

// A basis set is per element, so the role's one is stored once the step
// has a structure; a name the library does not know leaves the step as is.
void applyRoleBasis(Resource *step)
{
  const string name = step->getProp(nsKey(":recipe.basis"));
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  if (name.empty() || !calc || !task) return;
  if (calc->getState() >= ResourceDescriptor::STATE_SUBMITTED) return;
  Fragment *frag = task->fragment();
  const string tags = frag && frag->numAtoms() > 0 ? frag->uniqueTagStr() : "";
  delete frag;
  if (tags.empty()) return;
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary lib(central.getDefaultBasisSetLibrary());
  // The library spelling first: it is the name the step should keep.
  const string names[2] = {libraryBasisName(name), name};
  for (int k = 0; k < 2; k++) {
    vector<TGaussianBasisSet*> found =
        lib.lookup(names[k].c_str(), TGaussianBasisSet::UnknownGBSType, tags.c_str());
    for (size_t i = 0; i < found.size(); i++) delete found[i];
    if (found.empty()) continue;
    TGBSConfig *cfg = lib.simpleLookup(names[k].c_str(), tags.c_str());
    calc->gbsConfig(cfg);
    delete cfg;
    return;
  }
}

// Weak point charge (e) at each donor atom of a metal fragment's complex. It
// only decides WHICH d orbitals are occupied by breaking their degeneracy in
// the complex's frame, it does not model the ligand field: charges of -0.5 e
// and more push the compact 3d above 4s (d4 4s2 for Cr(0)), which the
// complex avoids through Pauli repulsion. -0.1 e keeps t2g6 (Cr(CO)6, Co(III)).
static const double kFieldCharge = -0.1;

// Stores the point-charge file of a field step: the non-hydrogen atoms
// within 1.25 covalent radii of the metal atom `metal` (0-based) of `whole`.
static void storeFieldCharges(TaskJob *target, Fragment *whole, int metal)
{
  if (!target || target->pointChargeInputFile().empty()) return;
  TPerTab table;
  const TAtm *m = whole->atomRef(metal);
  std::ostringstream body;
  int n = 0;
  for (size_t i = 0; i < whole->numAtoms(); i++) {
    if ((int)i == metal) continue;
    const TAtm *a = whole->atomRef((int)i);
    if (a->atomicNumber() < 2) continue;
    double d2 = 0;
    for (int c = 0; c < 3; c++) {
      const double dx = a->coordinates()[c] - m->coordinates()[c];
      d2 += dx * dx;
    }
    const double lim = 1.25 * (table.covalentRadius(m->atomicNumber()) +
                               table.covalentRadius(a->atomicNumber()));
    if (d2 > lim * lim) continue;
    body << kFieldCharge << " " << a->coordinates()[0] << " " << a->coordinates()[1]
         << " " << a->coordinates()[2] << "\n";
    n++;
  }
  std::istringstream in(std::to_string(n) + "\n" + body.str());
  target->putInputFile(target->pointChargeInputFile(), &in);
}

// Copies what a link carries from `source` into `made`.
void carryInto(Resource *source, Resource *made, const string& point, int chargeShift = 0)
{
  ICalculation *from = dynamic_cast<ICalculation*>(source);
  ICalculation *to = dynamic_cast<ICalculation*>(made);
  PropertyTask *fromTask = dynamic_cast<PropertyTask*>(source);
  ChemistryTask *toTask = dynamic_cast<ChemistryTask*>(made);
  if (!from || !to || !fromTask || !toTask) return;
  Fragment *frag = 0;
  if (!point.empty()) {
    string w;
    frag = ScanPoint::fragment(fromTask, point, w);
  } else {
    frag = finalGeometry(fromTask);
  }
  // A fragment step (#201) takes its own atoms of the structure, with its
  // own charge and multiplicity.
  vector<RecipeFragment> parts;
  const int part = atoi(made->getProp(nsKey(":recipe.fragment")).c_str());
  if (part > 0 && parseFragments(made->getProp(nsKey(":recipe.fragments")), parts) &&
      part <= (int)parts.size()) {
    vector<vector<int> > atoms;
    string why;
    Fragment *sub = frag && frag->numAtoms() > 0 &&
                    resolveFragments(parts, (int)frag->numAtoms(), atoms, why)
                        ? frag->createSubFragment(atoms[part - 1]) : 0;
    if (sub && made->getProp(nsKey(":recipe.field")) == "1" && atoms[part - 1].size() == 1)
      storeFieldCharges(dynamic_cast<TaskJob*>(made), frag, atoms[part - 1][0]);
    delete frag;
    if (sub) {
      sub->charge(parts[part - 1].charge);
      toTask->fragment(sub);
    }
    delete sub;
    to->spinMultiplicity((SpinMult::SpinMultEnum)parts[part - 1].mult);
    to->openShells(parts[part - 1].mult - 1);
    applyRoleBasis(made);
    return;
  }
  if (frag && frag->numAtoms() > 0) {
    if (chargeShift) frag->charge(frag->charge() + chargeShift);
    toTask->fragment(frag);
  }
  delete frag;
  to->spinMultiplicity(from->spinMultiplicity());
  to->openShells(from->openShells());
  applyRoleBasis(made);
}

}  // namespace


vector<Resource*> WorkflowSteps::applyRecipe(Session *wf, const Recipe& recipe,
                                             const RecipeVariant& variant,
                                             const Levels& levels,
                                             Resource *after, string& why)
{
  vector<Resource*> made;
  std::map<string, Resource*> byId;
  try {
    vector<string> names;
    {
      std::set<string> used;
      vector<Resource*> members = wf->getMembers();
      for (size_t i = 0; i < members.size(); i++) used.insert(members[i]->getName());
      for (size_t i = 0; i < variant.steps.size(); i++) {
        string n = variant.steps[i].id;
        for (int k = 2; used.count(n); k++) n = variant.steps[i].id + "-" + std::to_string(k);
        used.insert(n);
        names.push_back(n);
      }
    }
    for (size_t i = 0; i < variant.steps.size(); i++) {
      const RecipeStep& rs = variant.steps[i];
      const Code *code = codeByLabel(rs.code);
      ResourceType *rt = code ? typeNamed(code->typeName) : 0;
      if (!rt) throw InvalidException("This installation has no " + rs.code + ".", WHERE);
      Resource *step = wf->createChild(names[i], rt);
      if (!step) throw InvalidException("The step " + rs.id + " could not be created", WHERE);
      // A step exists as a link source only once something is stored in it.
      ICalculation *first = dynamic_cast<ICalculation*>(step);
      if (first) {
        TRunType rtype;
        rtype.name(rs.runType);
        first->runtype(rtype);
      }
      made.push_back(step);
      byId[rs.id] = step;
    }
    // Session::createChild re-reads the linkbase from disk, dropping members
    // not yet saved, so the steps join the session only once all exist; the
    // session's own objects are used, as the links compare pointers.
    {
      vector<Resource*> *kids = wf->getChildren(false);
      for (size_t i = 0; i < made.size(); i++)
        for (size_t k = 0; kids && k < kids->size(); k++)
          if ((*kids)[k]->getURL() == made[i]->getURL()) {
            made[i] = (*kids)[k];
            byId[variant.steps[i].id] = (*kids)[k];
          }
      for (size_t i = 0; i < made.size(); i++)
        if (!wf->addMember(made[i]))
          throw InvalidException("The step " + variant.steps[i].id +
                                 " could not join the workflow", WHERE);
      if (after) {
        vector<Resource*> members = wf->getMembers();
        for (size_t k = 0; k < members.size(); k++)
          if (members[k]->getURL() == after->getURL()) after = members[k];
      }
    }
    // Links, with the picks of a TS search (what createJoin stores).
    std::map<string, string> picks[3];
    vector<bool> hasSource(variant.steps.size(), false);
    for (size_t k = 0; k < variant.links.size(); k++) {
      const RecipeLink& l = variant.links[k];
      wf->addLink(byId[l.from], byId[l.to], Session::INPUT_PROVIDER, l.name);
      for (size_t i = 0; i < variant.steps.size(); i++)
        if (variant.steps[i].id == l.to) hasSource[i] = true;
      string role, point;
      splitLinkName(l.name, role, point);
      const int slot = role == "reactant" ? 0 : role == "product" ? 1
                       : role == "tsguess" ? 2 : -1;
      if (slot >= 0) picks[slot][l.to] = qstMakePick(byId[l.from]->getURL().toString(), point);
    }
    for (size_t i = 0; i < variant.steps.size(); i++)
      if (variant.steps[i].fragment > 0) {
        made[i]->addProp(nsKey(":recipe.fragment"), std::to_string(variant.steps[i].fragment));
        made[i]->addProp(nsKey(":recipe.fragments"), variant.steps[i].fragments);
        if (variant.steps[i].field) made[i]->addProp(nsKey(":recipe.field"), "1");
      }
    if (after)
      for (size_t i = 0; i < variant.steps.size(); i++)
        if (!hasSource[i]) {
          wf->addLink(after, made[i], Session::INPUT_PROVIDER, kGeometryLink);
          carryInto(after, made[i], "", variant.steps[i].chargeShift);
          hasSource[i] = true;
        }
    // Fragment steps show their atoms at once when their source has a
    // structure; they take it again from its result when launched.
    for (size_t k = 0; k < variant.links.size(); k++) {
      const RecipeLink& l = variant.links[k];
      for (size_t i = 0; i < variant.steps.size(); i++)
        if (variant.steps[i].id == l.to && variant.steps[i].fragment > 0 &&
            l.name == kGeometryLink)
          carryInto(byId[l.from], made[i], "");
    }
    wf->saveLinkbase();

    for (size_t i = 0; i < variant.steps.size(); i++) {
      const RecipeStep& rs = variant.steps[i];
      Resource *step = made[i];
      ICalculation *calc = dynamic_cast<ICalculation*>(step);
      if (!calc) continue;
      TRunType runtype;
      runtype.name(rs.runType);
      calc->runtype(runtype);
      GUIValues *g = calc->guiparams();
      if (!g) g = new GUIValues();
      const bool neb = tsEndsOf(rs.runType) == TS_ENDS_XYZ;
      const char *keys[3] = {
        neb ? "ES.Runtype.NEB.Reactant" : "ES.Runtype.GeomOpt.QSTReactant",
        neb ? "ES.Runtype.NEB.Product" : "ES.Runtype.GeomOpt.QSTProduct",
        neb ? "ES.Runtype.NEB.Guess" : "ES.Runtype.GeomOpt.QSTGuess"};
      for (int k = 0; k < 3; k++)
        if (picks[k].count(rs.id)) setKey(g, keys[k], picks[k][rs.id]);
      for (size_t k = 0; k < rs.settings.size(); k++)
        setKey(g, rs.settings[k].first, rs.settings[k].second);
      Levels::const_iterator lv = levels.find(rs.role);
      const string method = lv == levels.end() ? "" : lv->second.first;
      const string basis = lv == levels.end() ? "" : lv->second.second;
      auto solvent = levels.find("solvent");
      const string solventName = solvent == levels.end() ? "none" : solvent->second.second;
      for (const auto& kv : recipeSolventSettings(rs.code, solventName)) {
        setKey(g, kv.first, kv.second);
        // The theory editor restores checkboxes according to the wire type.
        if (kv.first == "ES.Theory.SCF.UseSCRF" || kv.first == "ES.Theory.SCF.UseSolvation")
          g->get(kv.first)->m_type = "toggle_input";
      }
      // The shell's molecule follows the Solvent row when CREST can build it.
      if (rs.runType == "Solvation Shell") {
        string lower = solventName;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (lower == "water" || lower == "methanol" || lower == "acetonitrile")
          setKey(g, "ES.Runtype.QCG.Solvent", lower);
      }
      calc->guiparams(g);
      delete g;

      step->addProp(nsKey(":recipe.step"), rs.id);
      step->addProp(nsKey(":recipe.role"), rs.role);
      step->addProp(nsKey(":recipe.key"), rs.keyRole);
      step->addProp(nsKey(":recipe.thermo"), rs.thermo ? "1" : "0");
      step->addProp(nsKey(":recipe.charge"), std::to_string(rs.chargeShift));
      step->addProp(nsKey(":recipe.method"), method);
      step->addProp(nsKey(":recipe.basis"), basis);
      step->addProp(nsKey(":recipe.caption"), rs.caption);
      applyRoleMethod(step);
      applyDefaultTheory(step);
      applyRoleBasis(step);
    }
    wf->addProp(nsKey(kRecipeProp.c_str()), recipe.id + "/" + variant.id);
  }
  catch (InvalidException& ex) {
    why = ex.what();
    for (size_t i = made.size(); i-- > 0;) {
      try { wf->removeMember(made[i]); } catch (...) {}
      made[i]->remove();
    }
    try { wf->saveLinkbase(); } catch (...) {}
    return vector<Resource*>();
  }
  return made;
}


bool WorkflowSteps::needsStructure(Resource *step, bool hasSource)
{
  if (hasSource || !step || step->getProp(nsKey(":recipe.step")).empty()) return false;
  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  Fragment *frag = task ? task->fragment() : 0;
  const bool empty = !frag || frag->numAtoms() == 0;
  delete frag;
  return empty;
}


string WorkflowSteps::recipeId(Session *wf)
{
  return wf ? wf->getProp(nsKey(kRecipeProp.c_str())) : string();
}


bool WorkflowSteps::attachFieldOrbitals(Resource *step, Resource *source)
{
  // The orbitals of a recipe's field step, once it has finished, are the
  // starting guess of the step they are linked to.
  TaskJob *to = dynamic_cast<TaskJob*>(step);
  TaskJob *from = dynamic_cast<TaskJob*>(source);
  string why;
  return to && from && isComplete(source) && !to->hasOrbitalGuess() &&
         OrbitalGuess::available(from, why) && OrbitalGuess::attach(to, from, why);
}


string WorkflowSteps::refreshFromSources(Session *wf, Resource *step, bool prepare)
{
  if (step->getProp(nsKey(":recipe.step")).empty()) {
    // A hand-made step keeps what it was given unless its source had not run.
    const string pending = step->getProp(nsKey(kCarryPendingProp));
    if (!pending.empty() && !isLaunched(step)) {
      string failed;
      for (Session::Link *l : wf->getLinks()) {
        if (l->linkType != Session::INPUT_PROVIDER || l->target != step ||
            !isComplete(l->source))
          continue;
        string role, point;
        splitLinkName(l->linkName, role, point);
        if (role != "geometry") continue;
        if (GromacsCalc::isRun(step)) {
          failed = takeFinalFrame(dynamic_cast<TaskJob*>(step), l->source);
          continue;
        }
        PropertyTask *fromTask = dynamic_cast<PropertyTask*>(l->source);
        ChemistryTask *toTask = dynamic_cast<ChemistryTask*>(step);
        ICalculation *from = dynamic_cast<ICalculation*>(l->source);
        ICalculation *to = dynamic_cast<ICalculation*>(step);
        string w;
        Fragment *frag = point.empty() ? finalGeometry(fromTask)
                                       : ScanPoint::fragment(fromTask, point, w);
        const bool charge = pending.find("charge") != string::npos;
        const string cluster = step->getProp(nsKey(kClusterProp));
        if (frag && !cluster.empty()) {
          int centre = 0;
          double radius = 0;
          std::istringstream in(cluster);
          in >> centre >> radius;
          if (!cutClusterOf(frag, centre, radius, w)) {
            delete frag;
            frag = 0;
            w = "The cluster could not be cut: " + w;
          }
        }
        bool stored = false;
        if (frag && frag->numAtoms() > 0 && toTask) {
          if (!charge) frag->charge(0);
          stored = toTask->fragment(frag);
          if (!stored) w = "the structure could not be stored";
        } else if (w.empty()) {
          w = l->source->getName() + " gave no structure";
        }
        delete frag;
        if (!stored) {
          failed = w;
          settleCarry(step, failed);
          continue;
        }
        if (charge && from && to) {
          to->spinMultiplicity(from->spinMultiplicity());
          to->openShells(from->openShells());
        }
        settleCarry(step, "");
      }
      if (!failed.empty()) {
        // Still waiting: also takes back a Ready the editor gave.
        if (prepare) prepareStep(wf, step);
        return failed;
      }
    }
    return prepare ? prepareStep(wf, step) : string();
  }
  bool carried = false;
  for (Session::Link *l : wf->getLinks()) {
    if (l->linkType != Session::INPUT_PROVIDER || l->target != step) continue;
    string role, point;
    splitLinkName(l->linkName, role, point);
    if (role == "orbitals") {
      // A deck written before the guess existed lacks MORead; auto-run and
      // Launch Ready Steps do not pass through the editor, so rewrite it.
      if (attachFieldOrbitals(step, l->source) &&
          dynamic_cast<TaskJob*>(step)->getState() == ResourceDescriptor::STATE_READY)
        if (ICalculation *calc = dynamic_cast<ICalculation*>(step))
          if (!DeckWriter::generate(calc).ok)
            dynamic_cast<TaskJob*>(step)->setState(ResourceDescriptor::STATE_CREATED);
      continue;
    }
    if ((role == "geometry" || role == "reactant") &&
        hasResultGeometry(l->source)) {
      carryInto(l->source, step, role == "reactant" ? "" : point,
                atoi(step->getProp(nsKey(":recipe.charge")).c_str()));
      carried = true;
    }
  }
  if (carried) structureSet(wf, step);
  return prepare ? prepareStep(wf, step) : string();
}


const char *const WorkflowSteps::kNotReadyProp = ":workflow.notready";


string WorkflowSteps::prepareStep(Session *wf, Resource *step)
{
  if (!wf || !step) return "";
  const bool recipe = !step->getProp(nsKey(":recipe.step")).empty();
  TaskJob *job = dynamic_cast<TaskJob*>(step);
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (!job || !calc) return "";
  const ResourceDescriptor::RUNSTATE st = job->getState();
  if (st != ResourceDescriptor::STATE_CREATED && st != ResourceDescriptor::STATE_READY)
    return "";
  TaskJob *launchFrom = 0;
  bool hasSource = false, waiting = false;
  for (Session::Link *l : wf->getLinks()) {
    if (l->linkType != Session::INPUT_PROVIDER || l->target != step) continue;
    hasSource = true;
    if (holdsLaunch(step, l->source, l->linkName)) waiting = true;
    TaskJob *src = dynamic_cast<TaskJob*>(l->source);
    if (!launchFrom && src && !src->launchdata().machine.empty()) launchFrom = src;
  }
  if (!recipe && !hasSource) return "";
  if (waiting || !step->getProp(nsKey(kCarryPendingProp)).empty()) {
    // The editor's Save makes a step Ready, but a deck written before its
    // source ran has the source's input structure, not its result (#926).
    if (st == ResourceDescriptor::STATE_READY) {
      if (!recipe) step->addProp(nsKey(kSetUpProp), "1");
      job->setState(ResourceDescriptor::STATE_CREATED);
    }
    return "";                                        // waiting; the box says so
  }
  // Other hand-made steps become Ready only through their editor's Save.
  if (!recipe && step->getProp(nsKey(kAutoReadyProp)).empty()) return "";
  string why;
  if (st == ResourceDescriptor::STATE_CREATED) {
    // Recipe steps are never opened in the editor on the way to a launch,
    // and a Created step has no deck for Launch to submit.
    PropertyTask *task = dynamic_cast<PropertyTask*>(step);
    Fragment *frag = task ? task->fragment() : 0;
    const bool atoms = frag && frag->numAtoms() > 0;
    delete frag;
    // Steps made before #910 stored no theory, and the deck needs one (#950).
    TTheory *th = calc->theory();
    if (!th) {
      applyDefaultTheory(step);
      th = calc->theory();
    }
    const bool theory = th != 0;
    delete th;
    if (!atoms) {
      why = "no structure yet";
    } else if (!theory) {
      why = "no theory yet (open it in the Calculation Editor)";
    } else {
      DeckWriter::Result r = DeckWriter::generate(calc);
      if (r.ok) {
        job->setState(ResourceDescriptor::STATE_READY);
      } else {
        string msg = r.message.substr(0, r.message.find('\n'));
        why = "input not written (open it in the Calculation Editor)" +
              (msg.empty() ? string() : ": " + msg);
      }
    }
  }
  if (why.empty() && job->launchdata().machine.empty()) {
    // Steps launched together run where the chain started; the Launcher
    // can still change it.  The same user's own settings, nothing new.
    if (!launchFrom)
      for (Resource *m : wf->getMembers()) {
        TaskJob *t = dynamic_cast<TaskJob*>(m);
        if (t && t != job && !t->launchdata().machine.empty()) { launchFrom = t; break; }
      }
    if (!launchFrom || !job->launchdata(launchFrom->launchdata()))
      why = "no launch settings (set them in the Launcher)";
  }
  if (step->getProp(nsKey(kNotReadyProp)) != why) step->addProp(nsKey(kNotReadyProp), why);
  return why;
}


string WorkflowSteps::methodValue(const string& codeType, const string& method)
{
  // Copies of the functional lists in ged16theory.py, orcatheory.py and ecceqmtheory.py: a
  // method neither list has is left to the Calculation Editor.
  static const char *g16[] = {"B3LYP (hybrid)", "B3PW91 (hybrid)", "B97D3 (nonlocal)",
    "BLYP (nonlocal)", "BP86 (GGA)", "CAM-B3LYP (range)", "M06 (hybrid)",
    "M062X (hybrid)", "M06L (meta-GGA)", "MN15 (hybrid)", "PBE (GGA)",
    "PBE0 (hybrid)", "PBE1PBE (hybrid)", "TPSSh (hybrid)", "wB97XD (range)",
    "X3LYP (hybrid)", 0};
  static const char *orca[] = {"B2PLYP", "B3LYP", "B97-D3", "B97M-V", "BLYP", "BP86",
    "CAM-B3LYP", "DSD-PBEP86", "M06", "M062X", "M06L", "PBE", "PBE0", "PWPB95",
    "r2SCAN", "revPBE", "TPSS", "TPSSh", "wB97M-V", "wB97X-D3", "wB97X-V", 0};
  static const char *qm[] = {"SVWN", "PBE", "r2SCAN", "TPSS", "B3LYP", "PBE0", "TPSSh", "CAM-B3LYP", "wB97X", "LC-wPBE", 0};   // XC_FUNCTIONALS, ecceqmtheory.py
  const char **list = codeType == "gaussian16_es" ? g16 : codeType == "orca_es" ? orca
                    : codeType == "ecceqm_es" ? qm : 0;
  if (!list) return "";
  const string want = methodKey(method);
  for (int i = 0; list[i]; i++) {
    string name = list[i];
    const size_t paren = name.find(" (");
    if (methodKey(paren == string::npos ? name : name.substr(0, paren)) == want)
      return name;
  }
  return "";
}


string WorkflowSteps::structureSet(Session *wf, Resource *step)
{
  if (!wf || !step || step->getProp(nsKey(":recipe.step")).empty()) return "";
  // A fragment's structure says nothing about the level of theory, which
  // must stay the complex's.
  if (atoi(step->getProp(nsKey(":recipe.fragment")).c_str()) > 0) {
    applyRoleMethod(step);
    applyRoleBasis(step);
    return step->getName() + "=" + step->getProp(nsKey(":recipe.method")) + "/" +
           step->getProp(nsKey(":recipe.basis"));
  }
  const string rid = recipeId(wf);
  StructureFacts facts;
  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  Fragment *frag = task ? task->fragment() : 0;
  if (frag && frag->numAtoms() > 0) {
    facts.known = true;
    facts.charge = frag->charge();
    facts.atoms = (int)frag->numAtoms();
    for (size_t i = 0; i < frag->numAtoms(); i++) {
      const int z = frag->atomRef(i)->atomicNumber();
      if (std::find(facts.elements.begin(), facts.elements.end(), z) == facts.elements.end())
        facts.elements.push_back(z);
    }
  }
  delete frag;
  if (!facts.known) return "";

  const Recipe *recipe = 0;
  vector<Recipe> all = loadRecipes(recipeDirs());
  const string id = rid.substr(0, rid.find('/'));
  for (size_t i = 0; i < all.size(); i++) if (all[i].id == id) recipe = &all[i];
  vector<Resource*> members = wf->getMembers();
  std::ostringstream out;
  for (size_t m = 0; m < members.size(); m++) {
    Resource *r = members[m];
    const string role = r->getProp(nsKey(":recipe.role"));
    if (role.empty()) continue;
    ICalculation *calc = dynamic_cast<ICalculation*>(r);
    if (calc && calc->getState() >= ResourceDescriptor::STATE_SUBMITTED) continue;
    for (size_t k = 0; recipe && k < recipe->roles.size(); k++) {
      const RecipeRole& rr = recipe->roles[k];
      if (rr.id != role) continue;
      // Only a level that is still a recommendation follows the structure;
      // one typed in the set-up panel stays.
      const RoleChoice blank = recommend(*recipe, rr, StructureFacts());
      const RoleChoice now = recommend(*recipe, rr, facts);
      const string ruled = r->getProp(nsKey(":recipe.ruled"));
      const string method = r->getProp(nsKey(":recipe.method"));
      const string basis = r->getProp(nsKey(":recipe.basis"));
      const bool asRecommended = (method == blank.method && basis == blank.basis) ||
                                 method + "|" + basis == ruled;
      if (asRecommended) {
        r->addProp(nsKey(":recipe.method"), now.method);
        r->addProp(nsKey(":recipe.basis"), now.basis);
        r->addProp(nsKey(":recipe.ruled"), now.method + "|" + now.basis);
      }
    }
    applyRoleMethod(r);
    applyRoleBasis(r);
    out << (out.tellp() > 0 ? " " : "") << r->getName() << "="
        << r->getProp(nsKey(":recipe.method")) << "/" << r->getProp(nsKey(":recipe.basis"));
  }
  return out.str();
}


namespace {

// One word per CREST run type, plural and singular.
void ensembleWords(const string& runtype, string& many, string& one)
{
  if (runtype == "Protonation Sites") { many = "protonation sites"; one = "protonation site"; }
  else if (runtype == "Tautomers") { many = "tautomers"; one = "tautomer"; }
  else if (runtype == "Solvation Shell") { many = "clusters"; one = "cluster"; }
  else { many = "conformers"; one = "conformer"; }
}

string number(const char *fmt, double v)
{
  char b[64];
  snprintf(b, sizeof b, fmt, v);
  return b;
}

}  // namespace


string WorkflowSteps::resultLine(Resource *step, const string& progress)
{
  const ResourceDescriptor::RUNSTATE st = stateOf(step);
  if (st == ResourceDescriptor::STATE_RUNNING) {
    JobProgress p;
    return p.parse(progress) ? p.shortLine() : string();
  }
  if (st == ResourceDescriptor::STATE_UNSUCCESSFUL ||
      st == ResourceDescriptor::STATE_FAILED ||
      st == ResourceDescriptor::STATE_SYSTEM_FAILURE) {
    const string why = JobFailureReason::reasonForProgressBox(
        step->getProp(VDoc::getEcceNamespace() + ":runStatusReason"));
    return why.empty() ? string("Incomplete") : why.substr(0, why.find('\n'));
  }
  if (!isComplete(step)) return "";

  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  ICalculation *calc = dynamic_cast<ICalculation*>(step);
  if (!task || !calc) return "";
  const string dot = " \xc2\xb7 ";

  const int n = ScanPoint::ensembleSize(task);
  if (n > 0 && !ScanPoint::ensembleIsPoses(task)) {
    const string rt = calc->runtype().name();
    string many, one;
    ensembleWords(rt, many, one);
    // A site screen's results copy the MLP run type, not a CREST one.
    if (ScanPoint::ensembleIsSites(task))
      return std::to_string(n) + (n == 1 ? " site" : " sites");
    string line = std::to_string(n) + " " + (n == 1 ? one : many);
    // Protonation and tautomer runs have no window of their own.
    if (rt != "Protonation Sites" && rt != "Tautomers" && rt != "Solvation Shell") {
      double w = 6;                         // what ai.crest writes when none is set
      GUIValues *g = calc->guiparams();
      GUIValue *v = g ? g->get("ES.Runtype.Conformers.EnergyWindow") : 0;
      if (v && atof(v->getValueAsString().c_str()) > 0)
        w = atof(v->getValueAsString().c_str());
      // A dialog that asks in kJ/mol has a key of its own.
      const char *unit = " kcal/mol";
      GUIValue *kj = g ? g->get("ES.Runtype.Conformers.EnergyWindowKJ") : 0;
      if (kj && atof(kj->getValueAsString().c_str()) > 0) {
        w = atof(kj->getValueAsString().c_str());
        unit = " kJ/mol";
      }
      delete g;
      line += " within " + number("%g", w) + unit;
    }
    return line;
  }

  string line;
  const FinalEnergy fe = finalEnergyOf(task);
  double hartree;
  if (fe.found && !fe.heat && finalEnergyHartree(fe, &hartree)) {
    // U+2212, as the Progress box writes a negative number
    string e = number("%.3f", hartree);
    if (e[0] == '-') e = "\xe2\x88\x92" + e.substr(1);
    line = (fe.ts ? "TS E " : "E ") + e + " Eh";
  } else if (!fe.none.empty()) {
    line = "no barrier found";
  }
  PropVector *vf = dynamic_cast<PropVector*>(task->getProperty("VIBFREQ"));
  if (vf && !vf->values().empty()) {
    int imag = 0;
    for (double f : vf->values()) if (VibFrequency::isImaginary(f)) imag++;
    line += (line.empty() ? "" : dot) + std::to_string(imag) + " imaginary";
  }
  return line;
}


vector<KeyStep> WorkflowSteps::keySteps(Session *wf)
{
  vector<KeyStep> out;
  vector<Node> nodes = tree(wf);
  for (size_t i = 0; i < nodes.size(); i++) {
    Resource *step = nodes[i].step;
    // Example workflows carry only the key (workflow.txt), recipe steps both.
    if (step->getProp(nsKey(":recipe.step")).empty() &&
        step->getProp(nsKey(":recipe.key")).empty()) continue;
    KeyStep k;
    k.name = step->getName();
    k.url = step->getURL().toString();
    k.stamp = step->getProp(nsKey(":completiondate"));
    k.keyRole = step->getProp(nsKey(":recipe.key"));
    k.thermo = step->getProp(nsKey(":recipe.thermo")) == "1";
    k.complete = isComplete(step);
    if (k.complete) k.term = gatherEnergyTerm(step->getURL().toString(), 1);
    out.push_back(k);
  }
  return out;
}


vector<RecipeFragment> WorkflowSteps::proposedFragments(Resource *step, vector<int> *zOut,
                                                       int *chargeOut)
{
  PropertyTask *task = dynamic_cast<PropertyTask*>(step);
  Fragment *frag = task ? finalGeometry(task) : 0;
  vector<int> z;
  vector<double> xyz, radii;
  int charge = 0;
  if (frag) {
    TPerTab table;
    for (size_t i = 0; i < frag->numAtoms(); i++) {
      const TAtm *a = frag->atomRef((int)i);
      z.push_back(a->atomicNumber());
      for (int c = 0; c < 3; c++) xyz.push_back(a->coordinates()[c]);
      radii.push_back(table.covalentRadius(a->atomicNumber()));
    }
    charge = frag->charge();
  }
  delete frag;
  if (zOut) *zOut = z;
  if (chargeOut) *chargeOut = charge;
  return proposeFragments(z, xyz, radii, charge);
}



vector<FragStep> WorkflowSteps::fragmentSteps(Session *wf)
{
  vector<FragStep> out;
  if (!wf) return out;
  Resource *complex = 0;
  vector<std::pair<Resource*, int> > parts;
  for (const Node& n : tree(wf)) {
    const int k = atoi(n.step->getProp(nsKey(":recipe.fragment")).c_str());
    if (k <= 0) continue;
    if (n.step->getProp(nsKey(":recipe.field")) == "1") continue;   // not an analysed fragment
    // A fragment that follows a field step has two sources; the complex is
    // the one it takes its geometry from.
    Resource *src = n.source;
    for (const Incoming& in : n.in) if (in.name == kGeometryLink) src = in.source;
    if (!src) continue;
    if (!complex) complex = src;
    if (src == complex) parts.push_back(std::make_pair(n.step, k));
  }
  if (!complex) return out;
  auto make = [&](Resource *step, int k) {
    FragStep s;
    s.name = step->getName();
    s.url = step->getURL().toString();
    s.stamp = step->getProp(nsKey(":completiondate"));
    s.fragment = k;
    s.complete = isComplete(step);
    const ResourceDescriptor::RUNSTATE st = stateOf(step);
    if (st == ResourceDescriptor::STATE_UNSUCCESSFUL || st == ResourceDescriptor::STATE_FAILED ||
        st == ResourceDescriptor::STATE_SYSTEM_FAILURE || st == ResourceDescriptor::STATE_KILLED)
      s.state = ResourceUtils::stateToString(st);
    PropertyTask *task = dynamic_cast<PropertyTask*>(step);
    Fragment *frag = task ? task->fragment() : 0;
    if (frag && frag->numAtoms() > 0) s.formula = groupedFormula(*frag);
    delete frag;
    vector<RecipeFragment> spec;
    if (k > 0 && parseFragments(step->getProp(nsKey(":recipe.fragments")), spec) &&
        k <= (int)spec.size()) {
      s.atoms = spec[k - 1].atoms;
      s.charge = spec[k - 1].charge;
      s.mult = spec[k - 1].mult;
    }
    return s;
  };
  out.push_back(make(complex, 0));
  for (const auto& p : parts) out.push_back(make(p.first, p.second));
  return out;
}


bool WorkflowSteps::toRecipe(Session *wf, const string& id, const string& title,
                             Recipe& out, string& why)
{
  vector<Node> nodes = tree(wf);
  if (nodes.empty()) { why = "The workflow has no steps."; return false; }
  out = Recipe();
  out.id = id;
  out.title = title;
  out.field = "Mine";
  out.summary = "Saved from the workflow " + wf->getName();
  out.description = out.summary + ": its settings and links, without structures or results.";
  RecipeVariant v;
  v.id = "main";
  std::map<const Resource*, string> ids;
  for (size_t i = 0; i < nodes.size(); i++) {
    Resource *step = nodes[i].step;
    const Code *code = codeOf(step);
    ICalculation *calc = dynamic_cast<ICalculation*>(step);
    if (!code || !calc) continue;
    RecipeStep s;
    string name = step->getName();
    for (size_t c = 0; c < name.size(); c++)
      if (name[c] == '|' || name[c] == ' ') name[c] = '_';
    s.id = name;
    ids[step] = s.id;
    s.code = code->shortLabel;
    s.runType = calc->runtype().name();
    s.caption = step->getProp(nsKey(":recipe.caption"));
    s.keyRole = step->getProp(nsKey(":recipe.key"));
    s.thermo = step->getProp(nsKey(":recipe.thermo")) == "1";
    s.chargeShift = atoi(step->getProp(nsKey(":recipe.charge")).c_str());
    s.role = step->getProp(nsKey(":recipe.role"));
    s.needsStructure = nodes[i].in.empty();
    GUIValues *g = calc->guiparams();
    if (g) {
      for (GUIValues::const_iterator it = g->begin(); it != g->end(); ++it) {
        const string val = it->second->getValueAsString();
        if (!it->second->m_write || it->first.compare(0, 3, "ES.") != 0 ||
            it->first.find("QST") != string::npos || it->first.find("NEB.") != string::npos ||
            val.empty() || val.find('|') != string::npos || val.find('\n') != string::npos)
          continue;
        s.settings.push_back(std::make_pair(it->first, val));
      }
      delete g;
    }
    if (v.code.empty()) { v.code = s.code; v.label = s.code; }
    v.steps.push_back(s);
  }
  for (size_t i = 0; i < nodes.size(); i++)
    for (size_t k = 0; k < nodes[i].in.size(); k++)
      if (ids.count(nodes[i].step) && ids.count(nodes[i].in[k].source))
        v.links.push_back({ids[nodes[i].in[k].source], ids[nodes[i].step],
                           nodes[i].in[k].name});
  if (v.steps.empty()) { why = "The workflow has no calculation steps."; return false; }
  // Keep a shared solution setting when the saved recipe opens its selector.
  string solvent = "none";
  for (const string& name : recipeSolvents(v)) {
    if (name == "none") continue;
    bool matches = true, mapped = false;
    for (const RecipeStep& step : v.steps) {
      const auto settings = recipeSolventSettings(step.code, name);
      if (settings.empty()) continue;
      mapped = true;
      for (const auto& kv : settings)
        if (std::find(step.settings.begin(), step.settings.end(), kv) == step.settings.end())
          matches = false;
    }
    if (mapped && matches) solvent = name;
  }
  out.roles.push_back({"solvent", "Solvent", "", solvent, "saved workflow solvent"});
  out.variants.push_back(v);
  return true;
}


string WorkflowSteps::userRecipeDir()
{
  return Ecce::userRegistrationDir() + "Recipes";
}


bool WorkflowSteps::sameStructure(const Fragment *a, const Fragment *b,
                                  double tol)
{
  if (!a || !b) return false;
  auto atoms = [](const Fragment *f, vector<string>& sym, vector<const double*>& xyz) {
    for (size_t i = 0; i < f->numAtoms(); i++) {
      TAtm *t = f->atomRef((int)i);
      if (t->atomicSymbol() == "X") continue;
      sym.push_back(t->atomicSymbol());
      xyz.push_back(t->coordinates());
    }
  };
  vector<string> sa, sb;
  vector<const double*> xa, xb;
  atoms(a, sa, xa);
  atoms(b, sb, xb);
  if (sa.empty() || sa != sb) return false;
  auto dist = [](const double *p, const double *q) {
    double d = 0;
    for (int k = 0; k < 3; k++) d += (p[k] - q[k]) * (p[k] - q[k]);
    return std::sqrt(d);
  };
  for (size_t i = 0; i < xa.size(); i++)
    for (size_t j = i + 1; j < xa.size(); j++)
      if (std::fabs(dist(xa[i], xa[j]) - dist(xb[i], xb[j])) > tol) return false;
  return true;
}


// A calculation's starting geometry is the first frame of its trace: after a
// run (and for an imported output) the stored structure can be the final one.
static Fragment *startGeometry(PropertyTask *task)
{
  Fragment *f = task ? task->fragment() : 0;
  if (f) task->getFragmentStep(f, 0);
  return f;
}


vector<WorkflowSteps::ProposedLink> WorkflowSteps::proposeLinks(
    const vector<Resource*>& sources, const vector<Resource*>& targets)
{
  vector<ProposedLink> out;
  std::map<Resource*, Fragment*> finals, starts;
  auto finalOf = [&](Resource *r) -> Fragment* {
    if (!finals.count(r)) {
      bool fromResult = false;
      Fragment *f = finalGeometry(dynamic_cast<PropertyTask*>(r), &fromResult);
      if (!fromResult) { delete f; f = 0; }
      finals[r] = f;
    }
    return finals[r];
  };
  auto startOf = [&](Resource *r) -> Fragment* {
    if (!starts.count(r)) starts[r] = startGeometry(dynamic_cast<PropertyTask*>(r));
    return starts[r];
  };
  std::map<Resource*, Resource*> parent;
  auto makesCycle = [&](Resource *from, Resource *to) {
    for (Resource *r = from; r; r = parent.count(r) ? parent[r] : 0)
      if (r == to) return true;
    return false;
  };
  for (Resource *t : targets) {
    vector<ProposedLink> cands;
    const string orb = t->getProp(TaskJob::orbitalGuessSourceProp());
    const string hess = t->getProp(TaskJob::hessianFromSourceProp());
    for (Resource *s : sources) {
      if (s == t) continue;
      const string n = s->getName(), leaf = s->getURL().getFilePathTail();
      if (!orb.empty() && (orb == n || orb == leaf))
        cands.push_back({s, t, kGeometryLink, "orbitals"});
      else if (!hess.empty() && (hess == n || hess == leaf))
        cands.push_back({s, t, kGeometryLink, "Hessian"});
    }
    if (cands.empty()) {
      // A source that changed the structure (an optimisation, a scan) is the
      // likelier origin than a single point that ended where it started.
      vector<ProposedLink> moved, kept;
      for (Resource *s : sources) {
        if (s == t || !sameStructure(finalOf(s), startOf(t))) continue;
        (sameStructure(startOf(s), finalOf(s)) ? kept : moved)
            .push_back({s, t, kGeometryLink, "geometry"});
      }
      cands = moved;
      cands.insert(cands.end(), kept.begin(), kept.end());
    }
    for (const ProposedLink& c : cands)
      if (!makesCycle(c.source, t)) {
        out.push_back(c);
        parent[t] = c.source;
        break;
      }
  }
  for (auto& f : finals) delete f.second;
  for (auto& f : starts) delete f.second;
  return out;
}
