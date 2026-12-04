<<<<<<< HEAD
// Versioned profiles include data-server usernames but never passwords.
=======
// Versioned, credential-free configuration profiles saved from Preferences.
>>>>>>> origin/codex/server-tui-rpm
#ifndef JSONCONFIGURATIONPROFILE_HH
#define JSONCONFIGURATIONPROFILE_HH

#include <string>
#include <vector>

namespace JsonConfigurationProfile {

struct DataServer {
  std::string name;
  std::string url;
<<<<<<< HEAD
  std::string username;
  std::string tlsCertificatePem;
=======
  std::string tlsCertificatePem;
  std::string username;
>>>>>>> origin/codex/server-tui-rpm
};

struct Code {
  std::string name;
  std::string program;
  std::vector<std::string> modules;
<<<<<<< HEAD
=======
  std::string setup;
  std::string command;
  std::string environment;
>>>>>>> origin/codex/server-tui-rpm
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

  Queue() : minProcessors(0), maxProcessors(0), maxCPU(0), maxMemory(0),
            minScratch(0), defProcessors(0), defRun(0), defMemory(0),
            defScratch(0) {}
};

struct Setting {
  std::string name;
  std::string value;
};

struct ComputeResource {
  std::string name;
  std::string host;
  std::string vendor;
  std::string model;
  std::string processor;
  unsigned int processors;
  unsigned int nodes;
  bool allocationAccounts;
  std::string queueManager;
  std::vector<Code> codes;
  std::vector<Queue> queues;
  std::vector<Setting> settings;

  ComputeResource() : processors(0), nodes(0), allocationAccounts(false) {}
};

struct Profile {
  unsigned int version;
  std::vector<DataServer> dataServers;
  std::vector<ComputeResource> computeResources;
  std::vector<std::string> jobCreationCodes;

<<<<<<< HEAD
  Profile() : version(3) {}
};

// Save atomically. Only data-server usernames are included; passwords and
// compute-resource machine credentials are excluded.
=======
  Profile() : version(2) {}
};

// Save atomically. The schema has no username or password fields; URLs with
// user-info and hosts containing a login prefix are rejected.
>>>>>>> origin/codex/server-tui-rpm
bool save(const std::string& path, const Profile& profile, std::string& error);

// Parse and validate without applying anything to ECCE preferences.
bool load(const std::string& path, Profile& profile, std::string& error);

} // namespace JsonConfigurationProfile

#endif
