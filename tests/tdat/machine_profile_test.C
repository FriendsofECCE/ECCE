#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "tdat/MachineProfile.H"
#include "tdat/QueueMgr.H"

using std::string;

static int fail(const string& message)
{
  std::cerr << message << std::endl;
  return 1;
}

int main()
{
  string queueManager, queueFile;
  if (!QueueManager::machineSettings("test-machine", queueManager, queueFile) ||
      queueManager != "Shell" || !queueFile.empty())
    return fail("machine without a queue assignment did not default to Shell");

  MachineProfile source;
  source.machineName = "test-machine";
  source.machineLine = "test-machine\tTest Machine\tTST\tMODEL_X\tMPI\t8:1\tssh\tnwchem\t";
  source.queueManager = "Shell";
  source.configs["CONFIG.test-machine"]["codes"] = "nwchem";
  source.configs["CONFIG.TST"]["remoteShell"] = "ssh";
  source.configs["CONFIG.TST.MODEL_X"]["launcher"] = "mpirun -n %N";
  source.configs["CONFIG.TST.MODEL_X.MPI"]["description"] = "first\nsecond";

  const string encoded = source.encode();
  MachineProfile decoded;
  string error;
  if (!decoded.decode(encoded, error)) return fail(error);
  if (decoded.machineName != source.machineName ||
      decoded.machineLine != source.machineLine ||
      decoded.queueManager != source.queueManager ||
      decoded.queueFile != source.queueFile ||
      decoded.configs != source.configs)
    return fail("machine profile round trip changed its contents");

  const string invalid =
      "{\"version\":1,\"machine_name\":\"test-machine\","
      "\"machine_line\":\"test-machine\\tTest Machine\\tTST\\tMODEL_X\\tMPI\\t8:1\\tssh\\tnwchem\\t\","
      "\"queue_manager\":\"Shell\",\"queue_file\":\"\","
      "\"configs\":{\"CONFIG.../escape\":{}}}";
  if (decoded.decode(invalid, error))
    return fail("machine profile accepted a path-like config filename");

  const string mismatched =
      "{\"version\":1,\"machine_name\":\"test-machine\","
      "\"machine_line\":\"test-machine\\tTest Machine\\tTST\\tMODEL_X\\tMPI\\t8:1\\tssh\\tnwchem\\t\","
      "\"queue_manager\":\"Shell\",\"queue_file\":\"\","
      "\"configs\":{\"CONFIG.OTHER\":{}}}";
  if (decoded.decode(mismatched, error))
    return fail("machine profile accepted configs for another machine");

  char temp[] = "/tmp/ecce-machine-profile-test-XXXXXX";
  char *root = mkdtemp(temp);
  if (!root) return fail("could not create machine-profile test directory");
  const string profileDir = string(root) + "/profile";
  if (!source.writeTo(profileDir, error)) {
    rmdir(root);
    return fail(error);
  }
  std::ifstream machineFile((profileDir + "/MyMachines").c_str());
  string machineContents;
  std::getline(machineFile, machineContents);
  if (machineContents != source.machineLine) {
    unlink((profileDir + "/MyMachines").c_str());
    unlink((profileDir + "/Queues").c_str());
    for (const auto& config : source.configs)
      unlink((profileDir + "/" + config.first).c_str());
    rmdir(profileDir.c_str());
    rmdir(root);
    return fail("machine profile did not materialize its machine entry");
  }
  struct stat st;
  const bool privateMode = stat(profileDir.c_str(), &st) == 0 &&
                           (st.st_mode & 077) == 0;
  unlink((profileDir + "/MyMachines").c_str());
  unlink((profileDir + "/Queues").c_str());
  for (const auto& config : source.configs)
    unlink((profileDir + "/" + config.first).c_str());
  rmdir(profileDir.c_str());
  rmdir(root);
  if (!privateMode) return fail("machine profile directory is not private");
  return 0;
}
