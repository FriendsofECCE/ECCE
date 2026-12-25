// Preferences > Save/Load Configuration... without its windows, for
// machine_profile_test.py.
//   -keys                         the settings a file carries
//   -save FILE USER ACCOUNT DIR   every machine; LEFT OUT lines on stdout
//   -load FILE merge|replace
//   -fill PATTERN USER ACCOUNT
//   -queue MACHINE QUEUE          the queue as ECCE reads it
#include <cstring>
#include <iostream>

#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "tdat/SharedConfiguration.H"

using std::cout;
using std::string;
using std::vector;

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
  if (argc == 6 && !strcmp(argv[1], "-save")) {
    SharedConfiguration::Personal own;
    own.username = argv[3];
    own.account = argv[4];
    own.runDirectory = argv[5];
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
