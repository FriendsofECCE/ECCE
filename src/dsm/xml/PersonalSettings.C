#include "dsm/PersonalSettings.H"

#include <algorithm>
#include <cctype>

#include "dsm/MachinePreferences.H"
#include "tdat/RefMachine.H"
#include "tdat/SharedConfiguration.H"
#include "util/Ecce.H"

using std::string;
using std::vector;

namespace {

string lower(string s)
{
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return s;
}

// The preferences file keeps a machine on one line, with | between fields.
string clean(string s)
{
  s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) {
            return c == '|' || c < 32; }), s.end());
  const size_t a = s.find_first_not_of(' ');
  return a == string::npos ? "" : s.substr(a, s.find_last_not_of(' ') - a + 1);
}

bool needs(const string& pattern, const char* user, const char* project)
{
  return !pattern.empty() &&
      SharedConfiguration::fill(pattern, user, project).empty();
}

} // namespace

namespace PersonalSettings {

vector<string> registered(const JsonConfigurationProfile::Profile& profile)
{
  vector<string> known;
  for (const JsonConfigurationProfile::ComputeResource& r :
           profile.computeResources) {
    RefMachine* machine = RefMachine::refLookup(r.name);
    if (machine != NULL) known.push_back(r.name);
    delete machine;
  }
  return known;
}

vector<Row> rows(const JsonConfigurationProfile::Profile& profile,
                 const vector<string>& known)
{
  vector<Row> all;
  MachinePreferences::lookup("");     // loads the file
  MachinePreferences::refresh(true);  // and again, now with the new machines
  for (const JsonConfigurationProfile::ComputeResource& r :
           profile.computeResources) {
    MachinePreferences* prefs = MachinePreferences::lookup(r.name);
    if (r.name == "localhost" || prefs == NULL ||
        prefs->getRegisteredMachine() == NULL)
      continue;
    Row row;
    row.machine = r.name;
    row.host = prefs->getRegisteredMachine()->fullname();
    row.pattern = r.runDirectory;
    // Without a login the name only matters for the run directory.
    row.asksUser = prefs->isOptionSupported("UN") &&
        (!prefs->getRegisteredMachine()->noRemoteAccess() ||
         needs(row.pattern, "", "x"));
    row.asksProject = prefs->isOptionSupported("AA") ||
        needs(row.pattern, "x", "");
    row.runDirectory = prefs->getRemoteDirectory();
    row.ownDirectory = !row.runDirectory.empty();
    row.project = prefs->getAllocationAccount();
    row.username = prefs->getUsername();
    // With a run directory stored the machine was in use under this name.
    if (row.username == Ecce::realUser() && !row.ownDirectory &&
        std::find(known.begin(), known.end(), r.name) == known.end())
      row.username.clear();
    fillDirectory(row);
    all.push_back(row);
  }
  return all;
}

void fillDirectory(Row& row)
{
  if (!row.ownDirectory)
    row.runDirectory = SharedConfiguration::fill(
        row.pattern, clean(row.username), clean(row.project));
}

vector<size_t> sameHost(const vector<Row>& rows, size_t from)
{
  vector<size_t> others;
  for (size_t i = 0; i < rows.size(); ++i)
    if (i != from && lower(rows[i].host) == lower(rows[from].host))
      others.push_back(i);
  return others;
}

void share(vector<Row>& rows, size_t from)
{
  const Row source = rows[from];
  for (size_t i : sameHost(rows, from)) {
    rows[i].username = source.username;
    rows[i].project = source.project;
    if (rows[i].pattern == source.pattern) {
      rows[i].runDirectory = source.runDirectory;
      rows[i].ownDirectory = source.ownDirectory;
    } else
      fillDirectory(rows[i]);
  }
}

void store(const vector<Row>& rows)
{
  for (const Row& row : rows) {
    MachinePreferences* prefs = MachinePreferences::create(row.machine);
    if (row.asksUser) prefs->setUsername(clean(row.username));
    if (row.asksProject) prefs->setAllocationAccount(clean(row.project));
    prefs->setRemoteDirectory(clean(row.runDirectory));
  }
  if (!rows.empty()) MachinePreferences::saveChanges();
}

vector<string> missing(const vector<Row>& rows)
{
  vector<string> lines;
  for (const Row& row : rows) {
    string what;
    auto lacks = [&what](const string& value, const char* name) {
      if (clean(value).empty()) what += string(what.empty() ? "" : ", ") + name;
    };
    if (row.asksUser) lacks(row.username, "user name");
    if (row.asksProject) lacks(row.project, "project");
    lacks(row.runDirectory, "run directory");
    if (!what.empty()) lines.push_back(row.machine + ": " + what);
  }
  return lines;
}

} // namespace PersonalSettings
