#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

#include "tdat/SharedConfiguration.H"
#include "tdat/ConfigFile.H"
#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "util/Ecce.H"
#include "util/ProcessMachine.H"

using std::map;
using std::string;
using std::vector;
using JsonConfigurationProfile::Code;
using JsonConfigurationProfile::ComputeResource;
using JsonConfigurationProfile::Profile;
using JsonConfigurationProfile::Setting;

namespace {

string lower(string s)
{
  for (size_t i = 0; i < s.size(); ++i)
    s[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
  return s;
}

bool wordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)); }

// The name between other characters than letters and digits, in any case: a
// login "anna" is in "/home/Anna" and "anna_runs", not in "hannah".  Rather
// too much than too little; what is left out is shown.
bool names(const string& given, const string& name)
{
  if (name.empty()) return false;
  const string text = lower(given), word = lower(name);
  for (size_t at = text.find(word); at != string::npos;
       at = text.find(word, at + 1))
    if ((at == 0 || !wordChar(text[at - 1])) &&
        (at + word.size() == text.size() || !wordChar(text[at + word.size()])))
      return true;
  return false;
}

struct Filter
{
  string localUser;
  SharedConfiguration::Personal own;
  string machine;
  vector<string>* leftOut;

  bool ok(const string& value) const
  {
    return JsonConfigurationProfile::shareable(value) &&
        !names(value, localUser) && !names(value, own.username) &&
        !names(value, own.account) &&
        std::none_of(own.others.begin(), own.others.end(),
                     [&](const string& o) { return names(value, o); });
  }

  // The value, or "" and a note.
  string take(const string& what, const string& value) const
  {
    if (value.empty() || ok(value)) return value;
    leftOut->push_back(machine + ": " + what);
    return "";
  }

  // Request lines stand each for themselves; commands do not.
  string lines(const string& what, const string& value) const
  {
    std::istringstream in(value);
    string line, out;
    while (std::getline(in, line)) {
      if (!ok(line)) {
        leftOut->push_back(machine + ": a line of the " + what);
        continue;
      }
      if (!out.empty()) out += '\n';
      out += line;
    }
    return out;
  }
};

string get(const map<string,string>& config, const string& key)
{
  map<string,string>::const_iterator it = config.find(lower(key));
  return it == config.end() ? string() : it->second;
}

string words(const vector<string>& v)
{
  string out;
  for (size_t i = 0; i < v.size(); ++i) out += (i ? " " : "") + v[i];
  return out;
}

// processmachine splits a queue at ',' and '|'.
string escaped(const string& value)
{
  static const char hex[] = "0123456789ABCDEF";
  string out;
  for (size_t i = 0; i < value.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    if (c == '%' || c == ',' || c == '|' || c == '\n' || c == '\r') {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    } else out += value[i];
  }
  return out;
}

string number(unsigned int n) { return n ? std::to_string(n) : string(); }

string orUnspecified(const string& s) { return s.empty() ? "Unspecified" : s; }

string registration(const ComputeResource& r)
{
  typedef ProcessMachine PM;
  string form = "type=accept";
  form += PM::field("siteconfig", "false");
  form += PM::field("config", "external");
  form += PM::field("machine", r.host);
  form += PM::field("name", r.name);
  form += PM::field("vendor", orUnspecified(r.vendor));
  form += PM::field("model", orUnspecified(r.model));
  form += PM::field("processor", orUnspecified(r.processor));
  form += PM::field("procs", std::to_string(r.processors));
  form += PM::field("nodes", std::to_string(r.nodes));
  form += PM::field("ssh", "true");
  string codes;
  for (size_t j = 0; j < r.codes.size(); ++j)
    codes += (j ? "," : "") + r.codes[j].name;
  form += PM::field("registeredcodes", codes);
  for (size_t j = 0; j < r.codes.size(); ++j)
    form += PM::field(r.codes[j].name,
                      r.codes[j].program.empty() ? "EMSL" : r.codes[j].program);
  form += PM::field("AA", r.allocationAccounts ? "true" : "false");
  form += PM::field("qmgr", r.queueManager);
  form += PM::field("numQueues", std::to_string(r.queues.size()));
  for (size_t j = 0; j < r.queues.size(); ++j) {
    const JsonConfigurationProfile::Queue& q = r.queues[j];
    std::ostringstream d;
    // An unset default (0) is left out of the .Q file.
    d << "name|" << q.name
      << ",minNodes|" << q.minProcessors << ",maxNodes|" << q.maxProcessors
      << ",maxCPU|" << q.maxCPU << ",maxMemory|" << q.maxMemory
      << ",minScratch|" << q.minScratch
      << ",defProcessors|" << number(q.defProcessors)
      << ",defRun|" << number(q.defRun)
      << ",defMemory|" << number(q.defMemory)
      << ",defScratch|" << number(q.defScratch)
      << ",memUnits|" << q.memUnits
      << ",requestLines|" << escaped(q.requestLines) << ",";
    // Not sent, a queue that has GPUs already keeps them.
    if (q.gpusGiven)
      d << "maxGpus|" << number(q.maxGpus) << ",gpuTypes|" << q.gpuTypes
        << ",gpuRequest|" << escaped(q.gpuRequest) << ",";
    form += PM::field("q" + std::to_string(j), d.str());
  }
  return form;
}

JsonConfigurationProfile::Queue queueOf(const Queue& source)
{
  JsonConfigurationProfile::Queue q;
  q.name = source.name();
  q.minProcessors = source.minProcessors();
  q.maxProcessors = source.maxProcessors();
  q.maxCPU = source.runLimit();
  q.maxMemory = source.memLimit();
  q.minScratch = source.scratchLimit();
  q.defProcessors = source.defProcessors();
  q.defRun = source.defRun();
  q.defMemory = source.defMemory();
  q.defScratch = source.defScratch();
  q.memUnits = source.memUnits();
  q.requestLines = source.requestLines();
  q.gpusGiven = true;
  q.maxGpus = source.maxGpus();
  q.gpuTypes = source.gpuTypes();
  q.gpuRequest = source.gpuRequest();
  return q;
}

// A registration replaces the machine's codes and queues, so Merge sends those
// the file doesn't name along.  Queues of another queue manager can't stay.
void keepRegistered(ComputeResource& r)
{
  RefMachine* machine = RefMachine::refLookup(r.name);
  if (machine == NULL) return;
  vector<string>* codes = machine->codes();
  for (size_t i = 0; codes != NULL && i < codes->size(); ++i) {
    bool named = false;
    for (size_t j = 0; j < r.codes.size(); ++j)
      if (r.codes[j].name == (*codes)[i]) named = true;
    if (named) continue;
    Code c;
    c.name = (*codes)[i];
    r.codes.push_back(c);
  }
  delete codes;
  delete machine;

  const QueueManager* manager = QueueManager::lookup(r.name);
  const ESQHDict* queues = manager == NULL ? NULL : manager->queues();
  if (queues == NULL || queues->empty() ||
      (r.queueManager != "None" &&
       lower(r.queueManager) != lower(manager->queueMgrName())))
    return;
  r.queueManager = manager->queueMgrName();
  for (ESQHDict::const_iterator it = queues->begin(); it != queues->end(); ++it) {
    if (it->second == NULL) continue;
    bool named = false;
    for (size_t j = 0; j < r.queues.size(); ++j)
      if (r.queues[j].name == it->second->name()) named = true;
    if (!named) r.queues.push_back(queueOf(*it->second));
  }
}

// The user's machine files as they were, for when one of them can't be written.
class FilesBefore
{
public:
  bool read(const Profile& profile, string& error)
  {
    const string dir = Ecce::realUserPrefPath();
    vector<string> paths = { dir + "MyMachines", dir + "Queues" };
    for (size_t i = 0; i < profile.computeResources.size(); ++i) {
      paths.push_back(dir + profile.computeResources[i].name + ".Q");
      paths.push_back(dir + "CONFIG." + profile.computeResources[i].name);
    }
    for (size_t i = 0; i < paths.size(); ++i) {
      File f;
      f.path = paths[i];
      if (!content(f.path, f.there, f.text)) {
        error = "Could not read " + f.path + ". Nothing was changed.";
        return false;
      }
      p_files.push_back(f);
    }
    return true;
  }

  bool restore() const
  {
    bool ok = true;
    for (size_t i = 0; i < p_files.size(); ++i) {
      const File& f = p_files[i];
      bool there = false;
      string text;
      if (content(f.path, there, text) && there == f.there && text == f.text)
        continue;
      if (!f.there) {
        ok = std::remove(f.path.c_str()) == 0 && ok;
        continue;
      }
      std::ofstream out(f.path.c_str(), std::ios::binary | std::ios::trunc);
      out << f.text;
      out.close();
      ok = !out.fail() && ok;
    }
    return ok;
  }

private:
  struct File { string path, text; bool there; };

  static bool content(const string& path, bool& there, string& text)
  {
    std::error_code none;
    there = std::filesystem::exists(path, none);
    text.clear();
    if (!there) return !none;
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    text.assign(std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>());
    return !in.bad();
  }

  vector<File> p_files;
};

// The CONFIG key of a machine setting; "" when it has none here.
string machineKey(const ComputeResource& r, const string& name)
{
  if (name == "requestLines" &&
      (r.queueManager == "None" || lower(r.queueManager) == "shell"))
    return "";
  return name == "requestLines" ? r.queueManager : name;
}

// remove(), not clear(): "key: -" would also hide the defaults of submit.site,
// the request lines of every job among them.
bool put(ConfigFile& config, const string& key, const string& value,
         bool drop, string& error)
{
  if (key.empty()) return true;
  if (!value.empty()) return config.set(key, value, &error);
  if (drop) config.remove(key);
  return true;
}

string valueOf(const vector<Setting>& settings, const string& name)
{
  for (size_t i = 0; i < settings.size(); ++i)
    if (lower(settings[i].name) == lower(name)) return settings[i].value;
  return "";
}

bool isWordAt(const string& s, size_t at, size_t n)
{
  return (at == 0 || !wordChar(s[at - 1])) &&
      (at + n == s.size() || !wordChar(s[at + n]));
}

string swapWord(string s, const string& from, const string& to)
{
  if (from.empty()) return s;
  const string word = lower(from);
  for (size_t at = lower(s).find(word); at != string::npos;
       at = lower(s).find(word, at)) {
    if (!isWordAt(s, at, from.size())) { ++at; continue; }
    s.replace(at, from.size(), to);
    at += to.size();
  }
  return s;
}

// USER and PROJECT of a pattern, in capitals: "/scratch/user" is a folder.
bool hasSlot(const string& pattern, const string& slot)
{
  for (size_t at = pattern.find(slot); at != string::npos;
       at = pattern.find(slot, at + 1))
    if (isWordAt(pattern, at, slot.size())) return true;
  return false;
}

string fillSlots(const string& pattern, const string& username,
                 const string& account)
{
  string out;
  for (size_t at = 0; at < pattern.size(); ) {
    const bool user = pattern.compare(at, 4, "USER") == 0 && isWordAt(pattern, at, 4);
    const bool project =
        pattern.compare(at, 7, "PROJECT") == 0 && isWordAt(pattern, at, 7);
    if (user) out += username;
    else if (project) out += account;
    else out += pattern[at];
    at += user ? 4 : project ? 7 : 1;
  }
  return out;
}

} // namespace

namespace SharedConfiguration {

string pattern(const string& directory, const string& localUser,
               const Personal& own)
{
  string s = swapWord(directory, own.username, "USER");
  s = swapWord(s, own.account, "PROJECT");
  return swapWord(s, localUser, "USER");
}

string fill(const string& pattern, const string& username,
            const string& account)
{
  if ((hasSlot(pattern, "USER") && username.empty()) ||
      (hasSlot(pattern, "PROJECT") && account.empty()))
    return "";
  return fillSlots(pattern, username, account);
}

bool collect(const string& name, const vector<string>& codes,
             const string& localUser, const Personal& own,
             ComputeResource& out, vector<string>& leftOut)
{
  RefMachine* machine = RefMachine::refLookup(name);
  if (machine == NULL) return false;
  Filter filter;
  filter.localUser = localUser;
  filter.own = own;
  filter.machine = name;
  filter.leftOut = &leftOut;

  ComputeResource r;
  r.name = machine->refname();
  r.host = machine->fullname();
  r.vendor = orUnspecified(filter.take("vendor", machine->vendor()));
  r.model = orUnspecified(filter.take("model", machine->model()));
  r.processor = orUnspecified(filter.take("processor", machine->proctype()));
  r.processors = machine->proccount();
  r.nodes = machine->nodes();
  r.allocationAccounts = machine->launchOptions().find("AA") != string::npos;
  r.queueManager = "None";
  const QueueManager* manager = QueueManager::lookup(r.name);
  if (manager != NULL) {
    r.queueManager = manager->queueMgrName();
    const ESQHDict* queues = manager->queues();
    if (queues != NULL)
      for (ESQHDict::const_iterator it = queues->begin(); it != queues->end();
           ++it) {
        const Queue* source = it->second;
        if (source == NULL) continue;
        JsonConfigurationProfile::Queue q = queueOf(*source);
        q.requestLines = filter.lines("request lines of queue " + q.name,
                                      q.requestLines);
        q.gpuRequest = filter.take("GPU request of queue " + q.name,
                                   q.gpuRequest);
        q.gpuTypes = filter.take("GPU types of queue " + q.name, q.gpuTypes);
        r.queues.push_back(q);
      }
  }

  const map<string,string> config = RefMachine::config(r.name);
  const vector<string>& settings = JsonConfigurationProfile::machineSettings();
  for (size_t i = 0; i < settings.size(); ++i) {
    Setting s;
    s.name = settings[i];
    const string value = get(config, machineKey(r, s.name));
    s.value = s.name == "requestLines" ? filter.lines("request lines", value)
                                       : filter.take(s.name, value);
    if (!s.value.empty()) r.settings.push_back(s);
  }

  for (size_t i = 0; i < codes.size(); ++i) {
    if (!machine->offersCode(codes[i])) continue;
    Code c;
    c.name = codes[i];
    c.program = filter.take(c.name + ", program",
        RefMachine::exePath(c.name, r.name, machine->vendor(),
                            machine->model()));
    std::istringstream modules(get(config, c.name + "modules"));
    for (string word; modules >> word; )
      if (!filter.take(c.name + ", a module", word).empty())
        c.modules.push_back(word);
    c.setup = filter.take(c.name + ", commands before the program",
                          get(config, c.name + "_setup"));
    c.command = filter.take(c.name + ", command line",
                            get(config, c.name + "command"));
    c.environment = filter.take(c.name + ", environment variables",
                                get(config, c.name + "environment"));
    const vector<string>& more = JsonConfigurationProfile::codeSettings();
    for (size_t k = 0; k < more.size(); ++k) {
      Setting s;
      s.name = more[k];
      s.value = filter.take(c.name + ", " + s.name,
                            get(config, c.name + s.name));
      if (!s.value.empty()) c.settings.push_back(s);
    }
    r.codes.push_back(c);
  }
  delete machine;

  r.runDirectory = pattern(own.runDirectory, localUser, own);
  Filter others = filter;    // its own words are USER and PROJECT now
  others.localUser = "";
  others.own.username = others.own.account = "";
  r.runDirectory = others.take("run directory", r.runDirectory);
  out = r;
  return true;
}

bool apply(const Profile& profile, bool replace, string& error)
{
  // ConfigFile updates only the keys of the file in the user's layer, so site
  // definitions and other settings stay.  Every file is made before any is
  // written, the registration included.
  vector<ConfigFile> staged;
  for (size_t i = 0; i < profile.computeResources.size(); ++i) {
    const ComputeResource& r = profile.computeResources[i];
    ConfigFile config;
    if (!config.load(string(Ecce::realUserPrefPath()) + "CONFIG." + r.name)) {
      error = "Could not read the settings of the machine '" + r.name + "'.";
      return false;
    }
    // A file from before a setting was carried says nothing about it.
    const bool dropMore = replace && profile.revision >= 4;
    const vector<string>& keys = JsonConfigurationProfile::machineSettings();
    for (size_t j = 0; j < keys.size(); ++j) {
      const bool old = JsonConfigurationProfile::inFirstRevision(keys[j]);
      if (!put(config, machineKey(r, keys[j]), valueOf(r.settings, keys[j]),
               old ? replace && profile.version >= 2 : dropMore, error))
        return false;
    }
    for (size_t j = 0; j < r.codes.size(); ++j) {
      const Code& c = r.codes[j];
      if (!put(config, c.name, c.program == "EMSL" ? "" : c.program, replace,
               error) ||
          !put(config, c.name + "Modules", words(c.modules), replace, error) ||
          !put(config, c.name + "_setup", c.setup, replace, error) ||
          !put(config, c.name + "Command", c.command, replace, error) ||
          !put(config, c.name + "Environment", c.environment, replace, error))
        return false;
      const vector<string>& more = JsonConfigurationProfile::codeSettings();
      for (size_t k = 0; k < more.size(); ++k)
        if (!put(config, c.name + more[k], valueOf(c.settings, more[k]),
                 dropMore, error))
          return false;
    }
    staged.push_back(config);
  }
  FilesBefore before;
  if (!before.read(profile, error)) return false;
  bool ok = true;
  if (profile.version >= 2)
    for (size_t i = 0; ok && i < profile.computeResources.size(); ++i) {
      ComputeResource r = profile.computeResources[i];
      if (!replace) keepRegistered(r);
      ok = ProcessMachine::run(registration(r)) == 0;
      if (!ok) error = "Could not register the machine '" + r.name + "'.";
    }
  for (size_t i = 0; ok && i < staged.size(); ++i)
    ok = !staged[i].modified() || staged[i].save(&error);
  if (!ok)
    error += before.restore() ? " No machine was changed."
        : " Some machine settings may be changed; check them in Register Machines.";

  if (profile.version >= 2) {
    RefMachine::markUpdateUserPrefs();
    QueueManager::finalize();
  }
  return ok;
}

} // namespace SharedConfiguration
