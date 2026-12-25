// What a configuration file leaves to the person who loads it: user name,
// project and run directory of each machine.  No windows, so that a test can
// give the answers.
#ifndef PERSONALSETTINGS_HH
#define PERSONALSETTINGS_HH

#include <string>
#include <vector>

#include "util/JsonConfigurationProfile.H"

namespace PersonalSettings {

struct Row {
  std::string machine;
  std::string host;
  std::string pattern;        // "/proj/PROJECT/USER/ecce", from the file
  bool asksUser = true;       // ECCE logs in to this machine
  bool asksProject = false;
  std::string username;
  std::string project;
  std::string runDirectory;
  bool ownDirectory = false;  // typed or stored: the pattern leaves it alone
};

// One row per machine of the file, with what the user has stored.  Call it
// after SharedConfiguration::apply.  The local user name, which ECCE assumes
// for a new machine, is not an answer and is left out; for one of `known`,
// from registered(), it is the name in use and stays.
std::vector<Row> rows(const JsonConfigurationProfile::Profile& profile,
                      const std::vector<std::string>& known);

// The machines of the file the user has already.  Call it before apply.
std::vector<std::string> registered(
    const JsonConfigurationProfile::Profile& profile);

// Fills the pattern in, once its words have values.
void fillDirectory(Row& row);

// The rows on the same host as rows[from], itself not counted.
std::vector<size_t> sameHost(const std::vector<Row>& rows, size_t from);

// Gives the answers of rows[from] to the others on its host; the run
// directory only where the file suggests the same one.
void share(std::vector<Row>& rows, size_t from);

// Stores the rows for the Launcher and Register Machines; empty stays empty.
void store(const std::vector<Row>& rows);

// "cluster: user name, run directory" for each machine that lacks something.
std::vector<std::string> missing(const std::vector<Row>& rows);

} // namespace PersonalSettings

#endif
