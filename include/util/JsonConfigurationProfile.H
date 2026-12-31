// Versioned profiles include data-server usernames but never passwords.
#ifndef JSONCONFIGURATIONPROFILE_HH
#define JSONCONFIGURATIONPROFILE_HH

#include <string>
#include <vector>

namespace JsonConfigurationProfile {

const unsigned int CURRENT_REVISION = 4;

struct Setting {
  std::string name;
  std::string value;
};

struct DataServer {
  std::string name;
  std::string url;
  std::string username;
  std::string tlsCertificatePem;
};

struct Code {
  std::string name;
  std::string program;
  std::vector<std::string> modules;
  std::string setup;
  std::string command;
  std::string environment;
  // The keys of codeSettings(), named without the code.
  std::vector<Setting> settings;
};

struct Queue {
  std::string name;
  unsigned int minProcessors;
  unsigned int maxProcessors;
  unsigned int maxCPU;
  unsigned int maxMemory;
  unsigned int minScratch;
  unsigned int defProcessors;
  unsigned int defRun;
  unsigned int defMemory;
  unsigned int defScratch;
  std::string memUnits;
  std::string requestLines;
  // Whether the file says anything about GPUs: older files do not.
  bool gpusGiven;
  unsigned int maxGpus;
  std::string gpuTypes;
  std::string gpuRequest;

  Queue() : minProcessors(0), maxProcessors(0), maxCPU(0), maxMemory(0),
            minScratch(0), defProcessors(0), defRun(0), defMemory(0),
            defScratch(0), gpusGiven(false), maxGpus(0) {}
};

struct ComputeResource {
  std::string name;
  std::string host;
  unsigned int processors;
  unsigned int nodes;
  bool allocationAccounts;
  std::string queueManager;
  std::vector<Code> codes;
  std::vector<Queue> queues;
  // The keys of machineSettings().
  std::vector<Setting> settings;
  // Where a user's jobs run, with USER and PROJECT for what is personal.
  std::string runDirectory;

  ComputeResource() : processors(0), nodes(0), allocationAccounts(false) {}
};

struct Profile {
  unsigned int version;
  // Grows with optional fields, which an ECCE that does not know them skips.
  // version is for a change it could not read, and is 4 since the machine descriptors went.
  unsigned int revision;
  std::vector<DataServer> dataServers;
  std::vector<ComputeResource> computeResources;
  std::vector<std::string> jobCreationCodes;
  // Optional (#953): a seed id; "" for none.
  std::string seed;

  Profile() : version(4), revision(CURRENT_REVISION) {}
};

// What a profile carries of CONFIG.<machine>, as Register Machines writes it.
// "requestLines" stands for the block named after the queue manager.
// tests/queues/machine_profile_test.py compares both lists with that window.
const std::vector<std::string>& machineSettings();
// The machine settings every revision has.
bool inFirstRevision(const std::string& setting);
// Per code: the end of the key after the code's name.
const std::vector<std::string>& codeSettings();

// False for text that holds a password, key, user name or project of someone;
// the $account a job script fills in is none.
bool shareable(const std::string& text);

// A name a machine can have in a file: it becomes part of file names and of
// lines other programs split.
bool machineName(const std::string& name);
// A host name or address and nothing else: no login, option or blank.
bool plainHost(const std::string& host);
// A name or address of the computer ECCE runs on, whatever the computer:
// jobs of such a machine run here, without any login.
bool loopbackHost(const std::string& host);
// The above, or this computer's own name.
bool thisComputer(const std::string& host);

// A machine that is this computer, or whose name or host can't be in a file, is
// left out of what is saved or loaded; leftOut gets one line with the reason
// for each. Without leftOut nobody would be told, so then the file is refused.
// It is also refused when no machine of it can be used and it has no server.
// A data server is left out in the same way when others can't use its address:
// plain http, or a server on this computer.

// Save atomically. Only data-server usernames are included; passwords and
// compute-resource machine credentials are excluded.
bool save(const std::string& path, const Profile& profile, std::string& error,
          std::vector<std::string>* leftOut = NULL);

// Parse and validate without applying anything to ECCE preferences.
bool load(const std::string& path, Profile& profile, std::string& error,
          std::vector<std::string>* leftOut = NULL);

// The lines as a list for a message, a long one cut short.
std::string leftOutList(const std::vector<std::string>& leftOut);

} // namespace JsonConfigurationProfile

#endif
