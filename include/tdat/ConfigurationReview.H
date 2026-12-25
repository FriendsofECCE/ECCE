// What a configuration file would change, told before anything is written.
// No windows here: ConfigurationReviewDialog shows it.
#ifndef CONFIGURATIONREVIEW_HH
#define CONFIGURATIONREVIEW_HH

#include <string>
#include <vector>

#include "util/JsonConfigurationProfile.H"

namespace ConfigurationReview {

struct Item {
  std::string name;
  std::string address;      // host or URL of the file
  std::string frontend;     // machines only
  std::string oldAddress;   // of the machine or server with this name now
  std::string oldFrontend;
  bool certificate = false;     // the file brings one
  bool newCertificate = false;  // and it differs from the one trusted now
  // Leads somewhere else than now, so it needs a yes of its own.
  bool changed = false;
  bool accepted = true;
};

std::vector<Item> machines(const JsonConfigurationProfile::Profile& profile);

// `now` are the user's ECCE servers; `trusted` holds, for each server of the
// file, the certificate stored for its address, or "".
std::vector<Item> servers(const JsonConfigurationProfile::Profile& profile,
    const std::vector<JsonConfigurationProfile::DataServer>& now,
    const std::vector<std::string>& trusted);

// Every command, path and set-up line the file brings, under the machine's
// name; "" when it has none.
std::string commands(const JsonConfigurationProfile::Profile& profile);

// Takes out what was not accepted.
void drop(JsonConfigurationProfile::Profile& profile,
          const std::vector<Item>& machines, const std::vector<Item>& servers);

} // namespace ConfigurationReview

#endif
