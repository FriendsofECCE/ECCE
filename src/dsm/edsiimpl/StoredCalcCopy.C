#include <dirent.h>
#include <zlib.h>
#include <sys/stat.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <vector>

#include "dsm/StoredCalcCopy.H"
#include "dsm/EDSI.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "dsm/VDoc.H"
#include "util/EcceURL.H"

using std::map;
using std::string;
using std::vector;

namespace {

// Bump when the stored layout or what is copied changes; it is part of the
// stamp, so older copies fall back to a parse.
const char *const kFormatId = "1";

// Properties that say who or where the original import ran, or when.  The
// copying session sets its own.
const char *const kSkip[] = {"owner", "creationdate", "createdWith",
  "currentVersion", "startdate", "completiondate", "job_path", "job_jobid",
  "job_clienthost", "job_clientid", "launch_user", "launch_machine",
  "launch_remoteShell", "launch_rundir", "launch_account", "launch_profile",
  "launch_allocleft",
  "version"};

bool skipped(const string& name)
{
  // the order of a calculation in the session it is copied into
  if (name == VDoc::getDcQualifierNamespace() + ":taskIndex") return true;
  const string ns = VDoc::getEcceNamespace() + ":";
  if (name.compare(0, ns.size(), ns) != 0) return false;
  const string tail = name.substr(ns.size());
  for (const char *s : kSkip)
    if (tail == s) return true;
  return false;
}

string unesc(const string& in)
{
  string out;
  for (size_t i = 0; i < in.size(); i++) {
    if (in[i] == '\\' && i + 1 < in.size()) {
      char c = in[++i];
      out += (c == 'n') ? '\n' : (c == 'r') ? '\r' : (c == 't') ? '\t' : c;
    } else {
      out += in[i];
    }
  }
  return out;
}

// "resource TAB name TAB type TAB value" per line, as FileEDSI writes it;
// the directory itself is ".".
typedef map<string, vector<MetaDataResult> > Records;

Records readSidecar(const string& dir)
{
  Records recs;
  std::ifstream in((dir + "/.ecce-meta").c_str());
  string line;
  while (std::getline(in, line)) {
    size_t a = line.find('\t');
    size_t b = a == string::npos ? a : line.find('\t', a + 1);
    size_t c = b == string::npos ? b : line.find('\t', b + 1);
    if (c == string::npos) continue;
    MetaDataResult m;
    m.name = unesc(line.substr(a + 1, b - a - 1));
    m.type = unesc(line.substr(b + 1, c - b - 1));
    m.value = unesc(line.substr(c + 1));
    if (!skipped(m.name)) recs[unesc(line.substr(0, a))].push_back(m);
  }
  return recs;
}

bool isDir(const string& p)
{
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

vector<string> names(const string& dir)
{
  vector<string> out;
  if (DIR *d = opendir(dir.c_str())) {
    while (struct dirent *e = readdir(d)) {
      string n = e->d_name;
      if (n != "." && n != ".." && n.compare(0, 10, ".ecce-meta") != 0)
        out.push_back(n);
    }
    closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}

string prop(const vector<MetaDataResult>& v, const string& key)
{
  const string full = VDoc::getEcceNamespace() + ":" + key;
  for (const MetaDataResult& m : v)
    if (m.name == full) return m.value;
  return "";
}

bool endsGz(const string& n)
{
  return n.size() > 3 && n.compare(n.size() - 3, 3, ".gz") == 0;
}

// Copy what is below srcDir into the collection at url.
bool copyTree(const EcceURL& url, const string& srcDir, string& why)
{
  Records recs = readSidecar(srcDir);
  for (const string& name : names(srcDir)) {
    const string src = srcDir + "/" + name;
    const bool gz = !isDir(src) && endsGz(name);
    const string target = gz ? name.substr(0, name.size() - 3) : name;
    EcceURL child = url.getChild(target);
    if (isDir(src)) {
      if (!EDSIFactory::getEDSI(child)->exists()) {
        EcceURL *made = EDSIFactory::getEDSI(url)->makeCollection(name);
        if (!made) { why = "cannot create " + name; return false; }
        child = *made;
        delete made;
      }
      Records self = readSidecar(src);
      if (!self["."].empty() &&
          !EDSIFactory::getEDSI(child)->putMetaData(self["."])) {
        why = "cannot write the properties of " + name;
        return false;
      }
      if (!copyTree(child, src, why)) return false;
    } else {
      EDSI *edsi = EDSIFactory::getEDSI(child);
      bool ok;
      if (gz) {
        string text;
        std::istringstream in;
        ok = StoredCalcCopy::gunzip(src, text);
        if (ok) {
          in.str(text);
          ok = edsi->putDataSet(in);
        }
      } else {
        std::ifstream ifs(src.c_str(), std::ios::binary);
        ok = ifs && edsi->putDataSet(ifs);
      }
      if (!ok) {
        why = "cannot write " + target;
        return false;
      }
      if (!recs[target].empty() && !edsi->putMetaData(recs[target])) {
        why = "cannot write the properties of " + name;
        return false;
      }
    }
  }
  return true;
}

const char *const kUnfinished = "exampleUnfinished";

string ecceKey(const string& tail)
{
  return VDoc::getEcceNamespace() + ":" + tail;
}

// What ECCE itself writes beside a stored copy, or what tells of the import
// and not of the calculation.
bool notTheUsers(const string& name)
{
  if (skipped(name) || name.find(':') == string::npos ||
      name.compare(0, 4, "DAV:") == 0)
    return true;
  const string ns = VDoc::getEcceNamespace() + ":";
  if (name.compare(0, ns.size(), ns) != 0)
    return name.size() > 18 &&
           name.compare(name.size() - 18, 18, ":hasConfigurations") == 0;
  const string tail = name.substr(ns.size());
  static const char *const own[] = {"exampleStamp", kUnfinished, "annotation",
    "submitdate", "progress", "hasProperties", "recipe.key", "recipe.thermo",
    "thumbnail", "thumbnailDocument"};
  for (const char *o : own)
    if (tail == o) return true;
  return false;
}

bool startsWith(const string& text, const char *head)
{
  return text.compare(0, string(head).size(), head) == 0;
}

bool plain(const string& src, string& text)
{
  std::ifstream in(src.c_str(), std::ios::binary);
  text.assign(std::istreambuf_iterator<char>(in),
              std::istreambuf_iterator<char>());
  return in.is_open() && !in.bad();
}

// True if every file below url is the shipped one. Results made by a newer
// parser may differ, but a property the shipped copy lacks is the user's.
bool sameFiles(const EcceURL& url, const string& srcDir, bool results,
               string& why)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<ResourceResult> found;
  if (!edsi || !edsi->listCollection(found)) {
    why = "cannot be read";
    return false;
  }
  const vector<string> shipped = names(srcDir);
  auto have = [&](const string& n) {
    return std::find(shipped.begin(), shipped.end(), n) != shipped.end();
  };
  for (const ResourceResult& r : found) {
    string name = r.url.getFilePathTail();
    while (!name.empty() && name.back() == '/') name.pop_back();
    if (r.resourcetype == ResourceDescriptor::RT_COLLECTION) {
      if (!sameFiles(r.url, srcDir + "/" + name, name == "Props", why))
        return false;
      continue;
    }
    if (startsWith(name, "Thumbnail") || startsWith(name, "eccejobstorelog") ||
        name == "results.h5")
      continue;
    const bool gz = !have(name) && have(name + ".gz");
    if (!gz && !have(name)) {
      why = name + " was added";
      return false;
    }
    if (results) continue;
    const string src = srcDir + "/" + name;
    string text;
    std::ostringstream mine;
    std::unique_ptr<EDSI> file(EDSIFactory::getEDSI(r.url));
    if (!(gz ? StoredCalcCopy::gunzip(src + ".gz", text)
             : plain(src, text)) ||
        !file || !file->getDataSet(mine) || mine.str() != text) {
      why = name + " differs";
      return false;
    }
  }
  return true;
}

bool setMark(const EcceURL& url, bool on)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  if (!edsi) return false;
  if (!on) {
    vector<MetaDataRequest> gone(1);
    gone[0].name = ecceKey(kUnfinished);
    return edsi->removeMetaData(gone);
  }
  vector<MetaDataResult> mark(1);
  mark[0].name = ecceKey(kUnfinished);
  mark[0].value = "1";
  return edsi->putMetaData(mark);
}

bool exists(const EcceURL& url)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  return edsi && edsi->exists();
}

bool removeTree(const EcceURL& url)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  const bool ok = edsi && edsi->removeResource();
  EDSIFactory::removePoolResource(url);
  return ok;
}

bool moveTree(const EcceURL& from, const EcceURL& to)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(from));
  EcceURL target = to;
  return edsi && edsi->moveResource(target, EDSI::NO);
}

// A free name beside the calculation; what an interrupted copy left under
// that name (it carries the mark) is cleared away.
string besideName(const EcceURL& parent, const string& base)
{
  for (int i = 0; i < 100; i++) {
    const string name = base + (i ? std::to_string(i) : "");
    const EcceURL url = parent.getChild(name);
    if (!exists(url)) return name;
    std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
    vector<MetaDataResult> props;
    if (edsi && edsi->describeMetaData(props) &&
        std::any_of(props.begin(), props.end(), [](const MetaDataResult& m) {
          return m.name == ecceKey(kUnfinished) && m.value == "1";
        }) && removeTree(url))
      return name;
  }
  return "";
}

}  // namespace

namespace StoredCalcCopy {

bool untouched(const EcceURL& calc, const string& srcDir, const string& note,
               string& why)
{
  // A file system that ignores case finds the user's "Water" for "water".
  const string name = calc.getFilePathTail();
  std::unique_ptr<EDSI> parent(EDSIFactory::getEDSI(calc.getParent()));
  vector<ResourceResult> beside;
  if (!parent || !parent->listCollection(beside)) {
    why = "cannot be read";
    return false;
  }
  if (std::none_of(beside.begin(), beside.end(), [&](const ResourceResult& r) {
        string n = r.url.getFilePathTail();
        while (!n.empty() && n.back() == '/') n.pop_back();
        return n == name;
      })) {
    why = "the name is written differently";
    return false;
  }

  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(calc));
  vector<MetaDataResult> mine;
  if (!edsi || !edsi->describeMetaData(mine)) {
    why = "cannot be read";
    return false;
  }
  Records recs = readSidecar(srcDir);
  map<string, string> shipped;
  for (const MetaDataResult& m : recs["."]) shipped[m.name] = m.value;
  // A stored copy never brings these along: a launch wrote them.
  static const char *const launched[] = {"job_jobid", "job_path", "startdate",
    "completiondate", "launch_rundir", "launch_machine", "launch_user"};
  bool stamped = false;
  string text;
  for (const MetaDataResult& m : mine) {
    if (m.name == ecceKey("exampleStamp")) stamped = !m.value.empty();
    if (m.name == ecceKey("annotation")) text = m.value;
    for (const char *l : launched)
      if (m.name == ecceKey(l) && !m.value.empty()) {
        why = "it was run";
        return false;
      }
    if (notTheUsers(m.name)) continue;
    auto it = shipped.find(m.name);
    if (it == shipped.end() ? !m.value.empty() : it->second != m.value) {
      why = m.name.substr(m.name.rfind(':') + 1) + " differs";
      return false;
    }
  }
  if (!stamped) { why = "not a copy ECCE made"; return false; }
  if (text != shipped[ecceKey("annotation")] && (note.empty() || text != note)) {
    why = "annotation changed";
    return false;
  }
  return sameFiles(calc, srcDir, false, why);
}

bool gunzip(const string& src, string& out)
{
  out.clear();
  gzFile f = gzopen(src.c_str(), "rb");
  if (!f) return false;
  char buf[65536];
  int n;
  while ((n = gzread(f, buf, sizeof buf)) > 0) out.append(buf, n);
  const bool ok = n == 0;
  gzclose(f);
  return ok;
}

string stampOf(const string& file)
{
  std::ifstream in(file.c_str(), std::ios::binary);
  if (!in) return "";
  unsigned long long h = 1469598103934665603ULL, size = 0;
  char buf[65536];
  while (in.read(buf, sizeof buf) || in.gcount() > 0) {
    const std::streamsize n = in.gcount();
    for (std::streamsize i = 0; i < n; i++) {
      h ^= (unsigned char)buf[i];
      h *= 1099511628211ULL;
    }
    size += n;
  }
  std::ostringstream out;
  out << kFormatId << " " << std::hex << h << std::dec << " " << size;
  return out.str();
}

string storedStamp(const string& dir)
{
  std::ifstream in((dir + "/stamp").c_str());
  string have;
  std::getline(in, have);
  return have;
}

bool isCurrent(const string& dir, const string& outputFile)
{
  const string have = storedStamp(dir);
  const string want = stampOf(outputFile);
  return !want.empty() && (have == want || have.compare(0, want.size() + 1, want + " ") == 0);
}

string annotation(const string& calcDir)
{
  Records recs = readSidecar(calcDir);
  return prop(recs["."], "annotation");
}

string calcName(const string& dir)
{
  string found;
  for (const string& n : names(dir))
    if (isDir(dir + "/" + n)) found = found.empty() ? n : "";
  return found;
}

bool copy(Resource *project, const string& srcDir, const string& calcName,
          string& why, bool replace)
{
  Records top = readSidecar(srcDir);
  const vector<MetaDataResult>& self = top["."];
  if (self.empty()) { why = "no properties in " + srcDir; return false; }

  ResourceType *type = ResourceDescriptor::getResourceDescriptor().
      getResourceType(prop(self, "resourcetype"), prop(self, "contenttype"),
                      prop(self, "application"));
  if (!type) { why = "unknown calculation type"; return false; }
  const EcceURL folder = project->getURL();
  const EcceURL place = folder.getChild(calcName);
  const bool taken = exists(place);
  if (taken && !replace) { why = calcName + " exists"; return false; }

  // Made complete under another name first, so that a full disk or a crash
  // leaves neither half a calculation nor a hole in the old one's place.
  const string stage = besideName(folder, calcName + "-example-new");
  Resource *calc = stage.empty() ? 0 : project->createChild(stage, type);
  if (!calc) { why = "cannot create " + calcName; return false; }
  const EcceURL made = calc->getURL();
  vector<MetaDataResult> stamp(1);
  stamp[0].name = ecceKey("exampleStamp");
  stamp[0].value = storedStamp(srcDir.substr(0, srcDir.rfind('/')));

  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(made));
  if (!setMark(made, true) || !edsi->putMetaData(self) ||
      !copyTree(made, srcDir, why) || !edsi->putMetaData(stamp)) {
    if (why.empty()) why = "cannot write the properties of " + calcName;
    removeTree(made);
    return false;
  }

  EcceURL aside = folder;
  if (taken) {
    const string old = besideName(folder, calcName + "-example-old");
    aside = folder.getChild(old);
    if (old.empty() || !setMark(place, true) || !moveTree(place, aside)) {
      setMark(place, false);
      why = "cannot move the old " + calcName;
      removeTree(made);
      return false;
    }
  }
  if (!moveTree(made, place)) {
    why = "cannot rename the new " + calcName;
    if (taken && moveTree(aside, place)) setMark(place, false);
    removeTree(made);
    return false;
  }
  setMark(place, false);
  if (taken) removeTree(aside);
  EDSIFactory::removePoolResource(made);
  EDSIFactory::removePoolResource(place);
  EDSIFactory::createPoolResource(place);
  // A workflow holds pointers to its steps, the replaced one among them.
  if (taken)
    if (Session *session = dynamic_cast<Session*>(project))
      session->loadLinkbase();
  return true;
}

}  // namespace StoredCalcCopy
