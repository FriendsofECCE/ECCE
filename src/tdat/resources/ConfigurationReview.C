#include "tdat/ConfigurationReview.H"

#include <cctype>
#include <map>
#include <sstream>

#include "tdat/RefMachine.H"

using std::string;
using std::vector;
using namespace JsonConfigurationProfile;

namespace {

string lower(string s)
{
  for (size_t i = 0; i < s.size(); ++i)
    s[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
  return s;
}

string trimmedUrl(string s)
{
  while (!s.empty() && s[s.size() - 1] == '/') s.erase(s.size() - 1);
  return lower(s);
}

string withoutBlanks(const string& s)
{
  string out;
  for (char c : s) if (!std::isspace(static_cast<unsigned char>(c))) out += c;
  return out;
}

string setting(const vector<Setting>& settings, const string& name)
{
  for (const Setting& s : settings) if (lower(s.name) == name) return s.value;
  return "";
}

void show(std::ostringstream& out, const string& what, const string& value)
{
  if (value.empty()) return;
  out << "  " << what << ":\n";
  std::istringstream in(value);
  for (string line; std::getline(in, line); ) out << "    " << line << '\n';
}

} // namespace

namespace ConfigurationReview {

vector<Item> machines(const Profile& profile)
{
  vector<Item> items;
  for (const ComputeResource& r : profile.computeResources) {
    Item item;
    item.name = r.name;
    item.address = r.host;
    item.frontend = setting(r.settings, "frontendmachine");
    RefMachine* now = RefMachine::refLookup(r.name);
    if (now != NULL) {
      item.oldAddress = now->fullname();
      // A version 1 file adds codes; it does not move the machine.
      if (profile.version < 2) item.address = item.oldAddress;
      const std::map<string, string> config = RefMachine::config(r.name);
      const auto at = config.find("frontendmachine");
      if (at != config.end()) item.oldFrontend = at->second;
      item.changed = lower(item.address) != lower(item.oldAddress) ||
          (!item.frontend.empty() &&
           lower(item.frontend) != lower(item.oldFrontend));
      delete now;
    }
    item.accepted = !item.changed;
    items.push_back(item);
  }
  return items;
}

vector<Item> servers(const Profile& profile, const vector<DataServer>& now,
                     const vector<string>& trusted)
{
  vector<Item> items;
  for (size_t i = 0; i < profile.dataServers.size(); ++i) {
    const DataServer& s = profile.dataServers[i];
    Item item;
    item.name = s.name;
    item.address = s.url;
    item.certificate = !s.tlsCertificatePem.empty();
    item.newCertificate = item.certificate && i < trusted.size() &&
        !trusted[i].empty() &&
        withoutBlanks(trusted[i]) != withoutBlanks(s.tlsCertificatePem);
    for (const DataServer& old : now)
      if (old.name == s.name) item.oldAddress = old.url;
    item.changed = item.newCertificate ||
        (!item.oldAddress.empty() &&
         trimmedUrl(item.oldAddress) != trimmedUrl(item.address));
    item.accepted = !item.changed;
    items.push_back(item);
  }
  return items;
}

string commands(const Profile& profile)
{
  std::ostringstream out;
  for (const ComputeResource& r : profile.computeResources) {
    std::ostringstream one;
    for (const Setting& s : r.settings)
      show(one, s.name == "requestLines" ? "Request lines" : s.name, s.value);
    for (const Queue& q : r.queues) {
      show(one, "Queue " + q.name + ", request lines", q.requestLines);
      show(one, "Queue " + q.name + ", GPU request", q.gpuRequest);
    }
    for (const Code& c : r.codes) {
      if (c.program != "EMSL") show(one, c.name + ", program", c.program);
      string modules;
      for (const string& m : c.modules) modules += (modules.empty() ? "" : " ") + m;
      show(one, c.name + ", modules", modules);
      show(one, c.name + ", commands before the program", c.setup);
      show(one, c.name + ", command line", c.command);
      show(one, c.name + ", environment variables", c.environment);
      for (const Setting& s : c.settings)
        show(one, c.name + ", " + s.name, s.value);
    }
    show(one, "Run directory", r.runDirectory);
    if (!one.str().empty())
      out << (out.tellp() > 0 ? "\n" : "") << r.name << '\n' << one.str();
  }
  return out.str();
}

void drop(Profile& profile, const vector<Item>& machines,
          const vector<Item>& servers)
{
  vector<ComputeResource> keptMachines;
  for (size_t i = 0; i < profile.computeResources.size(); ++i)
    if (i >= machines.size() || machines[i].accepted)
      keptMachines.push_back(profile.computeResources[i]);
  profile.computeResources = keptMachines;
  vector<DataServer> keptServers;
  for (size_t i = 0; i < profile.dataServers.size(); ++i)
    if (i >= servers.size() || servers[i].accepted)
      keptServers.push_back(profile.dataServers[i]);
  profile.dataServers = keptServers;
}

} // namespace ConfigurationReview
