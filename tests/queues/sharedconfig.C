// Preferences > Save/Load Configuration... without its windows, for
// machine_profile_test.py.
//   -keys                         the settings a file carries
//   -save FILE USER ACCOUNT DIR   every machine; LEFT OUT lines on stdout
//   -load FILE merge|replace
//   -fill PATTERN USER ACCOUNT
//   -queue MACHINE QUEUE          the queue as ECCE reads it
//   -answers FILE [MACHINE.user=V | .project= | .dir= | MACHINE.share=]...
//                                 what is asked after loading FILE, the
//                                 answers in order, and what is stored
#include <cstring>
#include <iostream>

#include "dsm/MachinePreferences.H"
#include "dsm/PersonalSettings.H"
#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "tdat/SharedConfiguration.H"

using std::cout;
using std::string;
using std::vector;

static void show(const char* what, const vector<PersonalSettings::Row>& rows)
{
  for (const PersonalSettings::Row& r : rows)
    cout << what << ' ' << r.machine << '|' << r.username << '|' << r.project
         << '|' << r.runDirectory << '|' << (r.asksProject ? "project" : "")
         << '\n';
}

static int answers(int argc, char** argv)
{
  JsonConfigurationProfile::Profile profile;
  string error;
  if (!JsonConfigurationProfile::load(argv[2], profile, error)) {
    std::cerr << "FAIL " << error << '\n';
    return 1;
  }
  // known: as if the machine was there before the file was loaded.
  vector<string> known;
  if (argc > 3 && !strcmp(argv[3], "known"))
    known = PersonalSettings::registered(profile);
  vector<PersonalSettings::Row> rows = PersonalSettings::rows(profile, known);
  show("ASK", rows);
  for (int i = known.empty() ? 3 : 4; i < argc; ++i) {
    const string arg = argv[i];
    const size_t dot = arg.find('.'), eq = arg.find('=');
    const string field = arg.substr(dot + 1, eq - dot - 1);
    const string value = arg.substr(eq + 1);
    for (size_t k = 0; k < rows.size(); ++k) {
      if (rows[k].machine != arg.substr(0, dot)) continue;
      if (field == "user") rows[k].username = value;
      if (field == "project") rows[k].project = value;
      if (field == "dir") {
        rows[k].runDirectory = value;
        rows[k].ownDirectory = !value.empty();
      }
      PersonalSettings::fillDirectory(rows[k]);
      if (field == "share") PersonalSettings::share(rows, k);
    }
  }
  PersonalSettings::store(rows);
  MachinePreferences::refresh(true);   // read back from the file
  for (const PersonalSettings::Row& r : rows) {
    const MachinePreferences* p = MachinePreferences::lookup(r.machine);
    cout << "STORED " << r.machine << '|' << p->getUsername() << '|'
         << p->getAllocationAccount() << '|' << p->getRemoteDirectory() << '\n';
  }
  for (const string& m : PersonalSettings::missing(rows))
    cout << "MISSING " << m << '\n';
  return 0;
}

int main(int argc, char** argv)
{
  string error;
  if (argc == 2 && !strcmp(argv[1], "-keys")) {
    for (const string& k : JsonConfigurationProfile::machineSettings())
      cout << "machine " << k << '\n';
    for (const string& k : JsonConfigurationProfile::codeSettings())
      cout << "code " << k << '\n';
    return 0;
  }
  if (argc >= 3 && !strcmp(argv[1], "-answers")) return answers(argc, argv);
  if (argc >= 6 && !strcmp(argv[1], "-save")) {
    SharedConfiguration::Personal own;
    own.username = argv[3];
    own.account = argv[4];
    own.runDirectory = argv[5];
    own.others.assign(argv + 6, argv + argc);
    JsonConfigurationProfile::Profile profile;
    const vector<string> codes = { "NWChem", "GROMACS", "ORCA" };
    vector<string>* names = RefMachine::referenceNames(RefMachine::allMachines);
    vector<string> leftOut;
    for (size_t i = 0; names != NULL && i < names->size(); ++i) {
      JsonConfigurationProfile::ComputeResource r;
      if ((*names)[i] != "localhost" &&
          SharedConfiguration::collect((*names)[i], codes, "localname", own, r,
                                       leftOut))
        profile.computeResources.push_back(r);
    }
    delete names;
    for (const string& l : leftOut) cout << "LEFT OUT " << l << '\n';
    if (JsonConfigurationProfile::save(argv[2], profile, error)) return 0;
  } else if (argc == 4 && !strcmp(argv[1], "-load")) {
    JsonConfigurationProfile::Profile profile;
    if (JsonConfigurationProfile::load(argv[2], profile, error) &&
        SharedConfiguration::apply(profile, !strcmp(argv[3], "replace"), error))
      return 0;
  } else if (argc == 5 && !strcmp(argv[1], "-fill")) {
    cout << SharedConfiguration::fill(argv[2], argv[3], argv[4]) << '\n';
    return 0;
  } else if (argc == 4 && !strcmp(argv[1], "-queue")) {
    const QueueManager* m = QueueManager::lookup(argv[2]);
    const ESQHDict* all = m == NULL ? NULL : m->queues();
    if (all != NULL)
      for (ESQHDict::const_iterator it = all->begin(); it != all->end(); ++it)
        if (it->second != NULL && it->second->name() == argv[3]) {
          const Queue& q = *it->second;
          cout << "minProcessors " << q.minProcessors()
               << "\nmaxProcessors " << q.maxProcessors()
               << "\nrunLimit " << q.runLimit()
               << "\nmemLimit " << q.memLimit()
               << "\nscratchLimit " << q.scratchLimit()
               << "\ndefProcessors " << q.defProcessors()
               << "\ndefRun " << q.defRun()
               << "\ndefMemory " << q.defMemory()
               << "\ndefScratch " << q.defScratch()
               << "\nmemUnits " << q.memUnits()
               << "\nrequestLines " << q.requestLines()
               << "\ngpuTypes " << q.gpuTypes()
               << "\nmaxGpus " << q.maxGpus()
               << "\ngpuRequest " << q.gpuRequest() << '\n';
          return 0;
        }
    error = "no such queue";
  }
  std::cerr << "FAIL " << error << '\n';
  return 1;
}
