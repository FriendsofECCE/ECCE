#include <zlib.h>

#include <algorithm>
#include <functional>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <vector>

#include "dsm/StoredCalcCopy.H"
#include "dsm/StoredFiles.H"
#include "dsm/EDSI.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "dsm/VDoc.H"
#include "util/EcceURL.H"
#include "util/Filesystem.H"

using std::map;
using std::string;
using std::vector;
using StoredFiles::isDir;
using StoredFiles::names;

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
  "launch_allocleft", "launch_gpus", "launch_gputype",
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

// A folder without a sidecar is fine (no records); one that is there but
// cannot be read is damage, and why says so.
bool readSidecar(const string& dir, Records& recs, string& why)
{
  recs.clear();
  string text, line;
  const string file = dir + "/.ecce-meta";
  if (!StoredFiles::read(file, text) && StoredFiles::exists(file)) {
    why = "damaged properties in " + dir;
    return false;
  }
  std::istringstream in(text);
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
  return true;
}

string prop(const vector<MetaDataResult>& v, const string& key)
{
  const string full = VDoc::getEcceNamespace() + ":" + key;
  for (const MetaDataResult& m : v)
    if (m.name == full) return m.value;
  return "";
}

// Every property with its value.  describeMetaData gives only the names when
// the calculation is on a data server.
bool allProperties(EDSI& edsi, vector<MetaDataResult>& props)
{
  props.clear();
  return edsi.getMetaData(vector<MetaDataRequest>(), props, false);
}

bool endsGz(const string& n)
{
  return n.size() > 3 && n.compare(n.size() - 3, 3, ".gz") == 0;
}

// Copy what is below srcDir into the collection at url.
bool copyTree(const EcceURL& url, const string& srcDir, string& why)
{
  Records recs;
  if (!readSidecar(srcDir, recs, why)) return false;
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
      Records self;
      if (!readSidecar(src, self, why)) return false;
      if (!self["."].empty() &&
          !EDSIFactory::getEDSI(child)->putMetaData(self["."])) {
        why = "cannot write the properties of " + name;
        return false;
      }
      if (!copyTree(child, src, why)) return false;
    } else {
      EDSI *edsi = EDSIFactory::getEDSI(child);
      string text;
      bool ok = gz ? StoredCalcCopy::gunzip(src, text)
                   : StoredFiles::read(src, text);
      if (ok) {
        std::istringstream in(text);
        ok = edsi->putDataSet(in);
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
  static const char *const own[] = {"exampleStamp", "exampleFingerprint",
    "exampleKept", kUnfinished, "annotation", "reviewed", "reviewedDate",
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

// True if the structures differ only in the one bond of a molecule of two
// atoms: H2, Li2 and LiH were shipped without it, and a copy from then is
// still ECCE's.
bool onlyBondMissing(const string& mine, const string& shipped)
{
  const string types = "atom_type_list:", none = "num_bonds: 0\n";
  const size_t at = shipped.find(types);
  return at != string::npos && mine.compare(0, at + types.size(), shipped, 0,
                                            at + types.size()) == 0 &&
         shipped.find("num_atoms: 2\n") < at &&
         shipped.find("num_bonds: 1\n", at) != string::npos &&
         mine.size() > none.size() &&
         mine.compare(mine.size() - none.size(), none.size(), none) == 0;
}

// The properties of a resource below the calculation that are the user's.
std::set<string> usersProps(const vector<MetaDataResult>& props)
{
  std::set<string> out;
  for (const MetaDataResult& m : props)
    if (!m.value.empty() &&
        (!notTheUsers(m.name) || m.name == ecceKey("annotation")))
      out.insert(m.name + "\t" + m.value);
  return out;
}

bool sameProps(const EcceURL& url, const vector<MetaDataResult>& shipped)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<MetaDataResult> mine;
  return edsi && allProperties(*edsi, mine) &&
         usersProps(mine) == usersProps(shipped);
}

// True if the folder holds no file and no property of the user's: every
// calculation is made with Inputs and the like, which a stored copy lacks.
bool emptyFolder(const EcceURL& url)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<ResourceResult> found;
  return edsi && edsi->listCollection(found) && found.empty() &&
         sameProps(url, vector<MetaDataResult>());
}

// The picture the viewer renders after the copy, not the user's: it is
// written to the configuration folder (ChemistryTask::setThumbnail), so
// every copy that was ever shown has Parameters/Thumbnail.jpeg.
bool thumbnail(const string& rel, const string& name)
{
  return name == "Thumbnail.jpeg" && (rel.empty() || rel == "Parameters/");
}

// True if every file below url (rel below the calculation) is the shipped
// one, its content and its properties; a file the shipped copy lacks is the
// user's.  Only the rendered picture may be there besides.
bool sameFiles(const EcceURL& url, const string& srcDir, const string& rel,
               string& why)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<ResourceResult> found;
  Records recs;
  if (!edsi || !edsi->listCollection(found) || !readSidecar(srcDir, recs, why)) {
    if (why.empty()) why = "cannot be read";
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
      Records self;
      if (!have(name) && emptyFolder(r.url)) continue;
      if (!have(name) || !isDir(srcDir + "/" + name)) {
        why = name + " was added";
        return false;
      }
      if (!readSidecar(srcDir + "/" + name, self, why)) return false;
      if (!sameProps(r.url, self["."])) {
        why = "the properties of " + name + " differ";
        return false;
      }
      if (!sameFiles(r.url, srcDir + "/" + name, rel + name + "/", why))
        return false;
      continue;
    }
    if (thumbnail(rel, name)) continue;
    const bool gz = !have(name) && have(name + ".gz");
    if (!gz && !have(name)) {
      why = name + " was added";
      return false;
    }
    const string src = srcDir + "/" + name;
    string text;
    std::ostringstream mine;
    std::unique_ptr<EDSI> file(EDSIFactory::getEDSI(r.url));
    if (!(gz ? StoredCalcCopy::gunzip(src + ".gz", text)
             : StoredFiles::read(src, text)) ||
        !file || !file->getDataSet(mine) ||
        (mine.str() != text &&
         !(name == "chemsys.mvm" && onlyBondMissing(mine.str(), text)))) {
      why = name + " differs";
      return false;
    }
    if (!sameProps(r.url, recs[name])) {
      why = "the properties of " + name + " differ";
      return false;
    }
  }
  return true;
}

string fnvHex(const string& text)
{
  unsigned long long h = 1469598103934665603ULL;
  for (unsigned char c : text) { h ^= c; h *= 1099511628211ULL; }
  std::ostringstream out;
  out << std::hex << h;
  return out.str();
}

// zlib's CRC-32 and the size: Python's zlib gives the same, fast, to
// tools/examples/earlier_copies.py.
string crcOf(const string& data)
{
  uLong crc = crc32(0L, Z_NULL, 0);
  for (size_t at = 0; at < data.size(); at += 1u << 30)
    crc = crc32(crc, reinterpret_cast<const Bytef*>(data.data()) + at,
                (uInt)std::min<size_t>(data.size() - at, 1u << 30));
  std::ostringstream out;
  out << std::hex << crc << std::dec << ":" << data.size();
  return out.str();
}

// The properties of one resource below the calculation that are the
// user's, its annotation among them.
void propLines(const EcceURL& url, const string& rel, vector<string>& lines,
               bool& ok)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<MetaDataResult> props;
  if (!edsi || !allProperties(*edsi, props)) { ok = false; return; }
  for (const string& p : usersProps(props))
    lines.push_back("p\t" + rel + "\t" + p);
}

// One line per file below url with its content's CRC and size, and one per
// property of each file and folder.  Every file counts but the picture the
// viewer renders after the copy: one the user added must keep the copy.
bool fileLines(const EcceURL& url, const string& rel, vector<string>& lines)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(url));
  vector<ResourceResult> found;
  if (!edsi || !edsi->listCollection(found)) return false;
  bool ok = true;
  for (const ResourceResult& r : found) {
    string name = r.url.getFilePathTail();
    while (!name.empty() && name.back() == '/') name.pop_back();
    if (r.resourcetype == ResourceDescriptor::RT_COLLECTION) {
      propLines(r.url, rel + name + "/", lines, ok);
      if (!ok || !fileLines(r.url, rel + name + "/", lines)) return false;
      continue;
    }
    if (thumbnail(rel, name)) continue;
    std::ostringstream mine;
    std::unique_ptr<EDSI> file(EDSIFactory::getEDSI(r.url));
    if (!file || !file->getDataSet(mine)) return false;
    lines.push_back("f\t" + rel + name + "\t" + crcOf(mine.str()));
    propLines(r.url, rel + name, lines, ok);
    if (!ok) return false;
  }
  return true;
}

// A file the local data layer does not list (a name with a leading dot,
// other than its own side files) would go with the copy unseen.
bool hiddenFiles(const EcceURL& calc)
{
  if (calc.getProtocol() != "file") return false;
  std::error_code ec;
  ecce::fs::recursive_directory_iterator it(ecce::fs::u8path(calc.getPath()),
                                            ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    const string n = it->path().filename().u8string();
    if (!n.empty() && n[0] == '.' && !startsWith(n, ".ecce-meta")) return true;
  }
  return !!ec;
}

MetaDataResult markOn()
{
  MetaDataResult mark;
  mark.name = ecceKey(kUnfinished);
  mark.value = "1";
  return mark;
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
  return edsi->putMetaData(vector<MetaDataResult>(1, markOn()));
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
    if (edsi && allProperties(*edsi, props) &&
        std::any_of(props.begin(), props.end(), [](const MetaDataResult& m) {
          return m.name == ecceKey(kUnfinished) && m.value == "1";
        }) && removeTree(url))
      return name;
  }
  return "";
}

}  // namespace

namespace StoredCalcCopy {

string fingerprint(const EcceURL& calc, const string& identity)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(calc));
  vector<MetaDataResult> props;
  // which example it is, so a renamed copy is not taken for another one
  vector<string> lines(1, "i\t" + identity);
  if (!edsi || hiddenFiles(calc) || !allProperties(*edsi, props) ||
      !fileLines(calc, "", lines))
    return "";
  string text;
  for (const MetaDataResult& m : props) {
    if (m.name == ecceKey("annotation")) text = m.value;
    if (!m.value.empty() && !notTheUsers(m.name))
      lines.push_back("m\t" + m.name + "\t" + m.value);
  }
  std::sort(lines.begin(), lines.end());
  string all;
  for (const string& l : lines) all += l + "\n";
  return fnvHex(all) + " " + fnvHex(text);
}

bool untouched(const EcceURL& calc, const string& srcDir,
               const string& identity, const string& note, string& why,
               const std::set<string>* earlier)
{
  // A file system that ignores case finds the user's "Water" for "water".
  // Asked first: the folder may not exist as spelled, which the look for
  // hidden files would report as one.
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
  if (hiddenFiles(calc)) {
    why = "a hidden file is in it";
    return false;
  }

  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(calc));
  vector<MetaDataResult> mine;
  if (!edsi || !allProperties(*edsi, mine)) {
    why = "cannot be read";
    return false;
  }
  Records recs;
  if (!readSidecar(srcDir, recs, why)) return false;
  map<string, string> shipped;
  for (const MetaDataResult& m : recs["."]) shipped[m.name] = m.value;
  // A stored copy never brings these along: a launch wrote them.
  static const char *const launched[] = {"job_jobid", "job_path", "startdate",
    "completiondate", "launch_rundir", "launch_machine", "launch_user"};
  bool stamped = false;
  string text, made;
  for (const MetaDataResult& m : mine) {
    if (m.name == ecceKey("exampleStamp")) stamped = !m.value.empty();
    if (m.name == ecceKey("exampleFingerprint")) made = m.value;
    if (m.name == ecceKey("annotation")) text = m.value;
    for (const char *l : launched)
      if (m.name == ecceKey(l) && !m.value.empty()) {
        why = "it was run";
        return false;
      }
  }
  // Still what it was copied from, whatever the shipped example is now:
  // the fingerprint taken at the copy, or one of a copy an earlier release
  // made (data/client/examples/earlier-copies.txt).  A copy that recorded
  // its fingerprint is decided by it alone: what a user removed is not seen
  // by the comparison with the shipped example below.
  if ((stamped && !made.empty()) || (earlier && !earlier->empty())) {
    const string now = fingerprint(calc, identity);
    const string files = now.substr(0, now.find(' ') + 1);
    // The recorded one was taken after ECCE gave its note (seal): a note
    // the user cleared or changed differs from it.
    if (stamped && !made.empty()) {
      if (!now.empty() && now == made) return true;
      why = "changed since it was copied";
      return false;
    }
    // An earlier release gave its note after the copy, over the shipped
    // annotation.  Its stored copies carry that same note, so a copy with
    // the note of then matches the line whole; one with today's note
    // (a note that did not change since) matches it by its files.
    auto same = [&](const string& then) {
      return !now.empty() && then.compare(0, files.size(), files) == 0 &&
             (then == now || (!note.empty() && text == note));
    };
    if (earlier) {
      const string key = identity.substr(identity.rfind('/') + 1) + " " + files;
      for (auto it = earlier->lower_bound(key);
           it != earlier->end() && it->compare(0, key.size(), key) == 0; ++it)
        if (same(it->substr(key.size() - files.size()))) return true;
    }
  }
  for (const MetaDataResult& m : mine) {
    if (notTheUsers(m.name)) continue;
    auto it = shipped.find(m.name);
    if (it == shipped.end() ? !m.value.empty() : it->second != m.value) {
      why = m.name.substr(m.name.rfind(':') + 1) + " differs";
      return false;
    }
  }
  if (!stamped) { why = "not a copy ECCE made"; return false; }
  if (text != (note.empty() ? shipped[ecceKey("annotation")] : note)) {
    why = "annotation changed";
    return false;
  }
  return sameFiles(calc, srcDir, "", why);
}

bool unchangedSinceCopied(const EcceURL& calc, const string& identity,
                          string& why, const std::set<string>* earlier)
{
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(calc));
  vector<MetaDataResult> mine;
  if (!edsi || !allProperties(*edsi, mine)) {
    why = "cannot be read";
    return false;
  }
  bool stamped = false;
  string made;
  static const char *const launched[] = {"job_jobid", "job_path", "startdate",
    "completiondate", "launch_rundir", "launch_machine", "launch_user"};
  for (const MetaDataResult& m : mine) {
    if (m.name == ecceKey("exampleStamp")) stamped = !m.value.empty();
    if (m.name == ecceKey("exampleFingerprint")) made = m.value;
    for (const char *l : launched)
      if (m.name == ecceKey(l) && !m.value.empty()) {
        why = "it was run";
        return false;
      }
  }
  // "" when a hidden file is in it or it cannot be read: kept
  const string now = fingerprint(calc, identity);
  if (now.empty()) {
    why = "cannot be compared";
    return false;
  }
  if (stamped && !made.empty()) {
    if (now == made) return true;
    why = "changed since it was copied";
    return false;
  }
  // No note of then to allow for: only the whole line of an earlier release
  const string key = identity.substr(identity.rfind('/') + 1) + " ";
  if (earlier && earlier->count(key + now)) return true;
  why = "not known as a copy ECCE made";
  return false;
}

bool seal(const EcceURL& calc, const string& identity)
{
  vector<MetaDataResult> stamp(1);
  stamp[0].name = ecceKey("exampleFingerprint");
  stamp[0].value = fingerprint(calc, identity);
  // One that matches nothing when it cannot be taken: the copy is kept.
  const bool ok = !stamp[0].value.empty();
  if (!ok) stamp[0].value = "-";
  std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(calc));
  return edsi && edsi->putMetaData(stamp) && ok;
}

bool gunzip(const string& src, string& out)
{
  out.clear();
  string packed;
  z_stream z = z_stream();
  if (!StoredFiles::read(src, packed) || inflateInit2(&z, 16 + MAX_WBITS) != Z_OK)
    return false;
  z.next_in = reinterpret_cast<Bytef*>(&packed[0]);
  z.avail_in = packed.size();
  char buf[65536];
  int state = Z_OK;
  while (state == Z_OK) {
    z.next_out = reinterpret_cast<Bytef*>(buf);
    z.avail_out = sizeof buf;
    state = inflate(&z, Z_NO_FLUSH);
    out.append(buf, sizeof buf - z.avail_out);
    // A file of several gzip members is all of them, as gzip and Python's
    // gzip.decompress read it (tools/examples/earlier_copies.py).
    if (state == Z_STREAM_END && z.avail_in > 0) state = inflateReset(&z);
  }
  inflateEnd(&z);
  return state == Z_STREAM_END;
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
  string have;
  StoredFiles::read(dir + "/stamp", have);
  return have.substr(0, have.find_first_of("\r\n"));
}

bool isCurrent(const string& dir, const string& outputFile)
{
  // A number behind the stamp marks a copy stored anew from the same output.
  const string have = storedStamp(dir) + " ";
  const string want = stampOf(outputFile);
  return !want.empty() && have.compare(0, want.size() + 1, want + " ") == 0;
}

string annotation(const string& calcDir)
{
  Records recs;
  string why;
  readSidecar(calcDir, recs, why);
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
          const string& identity, string& why, bool replace,
          const std::function<bool(const EcceURL&)>& stillUntouched)
{
  Records top;
  if (!readSidecar(srcDir, top, why)) return false;
  const vector<MetaDataResult>& self = top["."];
  if (self.empty()) {
    why = StoredFiles::refused(srcDir);
    if (why.empty()) why = "no properties in " + srcDir;
    return false;
  }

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
  // the mark with the first properties: each request costs a disk sync
  vector<MetaDataResult> first = self;
  first.push_back(markOn());
  bool ok = edsi->putMetaData(first) && copyTree(made, srcDir, why);
  if (ok) {
    // what untouched() compares a later top-up with
    stamp.resize(2);
    stamp[1].name = ecceKey("exampleFingerprint");
    stamp[1].value = fingerprint(made, identity);
    ok = !stamp[1].value.empty() && edsi->putMetaData(stamp);
  }
  if (!ok) {
    if (why.empty()) why = "cannot write the properties of " + calcName;
    removeTree(made);
    return false;
  }

  EcceURL aside = folder;
  if (taken) {
    // Asked again here, when the new one is ready, and once more when the
    // old one is aside: what was saved to it before the move is seen.
    if (stillUntouched && !stillUntouched(place)) {
      why = calcName + " was changed meanwhile";
      removeTree(made);
      return false;
    }
    const string old = besideName(folder, calcName + "-example-old");
    aside = folder.getChild(old);
    if (old.empty() || !setMark(place, true) || !moveTree(place, aside)) {
      setMark(place, false);
      why = "cannot move the old " + calcName;
      removeTree(made);
      return false;
    }
    if (stillUntouched && !stillUntouched(aside)) {
      // unmarked first: a marked one beside is cleared away later
      setMark(aside, false);
      why = calcName + " was changed meanwhile";
      if (!moveTree(aside, place)) why += "; it is kept as " + old;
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
