// What Preferences > Save Configuration... writes and Load Configuration...
// applies for the compute machines: the registration, the queues and
// CONFIG.<machine>.  No windows, so that a test can do the round trip.
#ifndef SHAREDCONFIGURATION_HH
#define SHAREDCONFIGURATION_HH

#include <string>
#include <vector>

#include "util/JsonConfigurationProfile.H"

namespace SharedConfiguration {

// What of a machine is a person's own and never goes into a file.
struct Personal {
  std::string username;
  std::string account;
  std::string runDirectory;
  // User names and projects on other machines and of other allocation
  // profiles: not saved either.
  std::vector<std::string> others;
};

// One registered machine.  leftOut gets a line for every setting that is not
// saved because it names a person or a project, or looks like a secret.
bool collect(const std::string& machine, const std::vector<std::string>& codes,
             const std::string& localUser, const Personal& own,
             JsonConfigurationProfile::ComputeResource& out,
             std::vector<std::string>& leftOut);

// Registers the machines for this user and writes their settings.  replace
// also clears what the file could carry and does not have; otherwise codes and
// queues the file does not name stay.  When it fails, the user's machine files
// are as they were, or error says that they may not be.
bool apply(const JsonConfigurationProfile::Profile& profile, bool replace,
           std::string& error);

// "/proj/PROJECT/USER/ecce" from a person's own run directory, and back.
// fill() returns "" while a word of the pattern has no value yet.
std::string pattern(const std::string& directory, const std::string& localUser,
                    const Personal& own);
std::string fill(const std::string& pattern, const std::string& username,
                 const std::string& account);

} // namespace SharedConfiguration

#endif
