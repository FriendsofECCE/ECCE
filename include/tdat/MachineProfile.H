// The selected Register Machines entry and the settings needed to launch a
// job on it. Sent by a remote-submit client and materialized in a private,
// per-request directory on the data server.
#ifndef MACHINEPROFILE_HH
#define MACHINEPROFILE_HH

#include <map>
#include <string>

class MachineProfile
{
public:
  MachineProfile() {}

  std::string machineName;
  std::string machineLine;
  std::string queueManager;
  std::string queueFile;
  std::map<std::string, std::map<std::string, std::string> > configs;

  // Capture the effective client-side profile for one registered machine.
  bool capture(const std::string& name, std::string& error);
  std::string encode() const;
  bool decode(const std::string& text, std::string& error);

  // Write the validated profile below an existing private directory. The
  // caller then points Ecce's machine-config layer at that directory.
  bool writeTo(const std::string& directory, std::string& error) const;

  static bool validMachineName(const std::string& name);
};

#endif
