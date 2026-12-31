#include "util/Seed.H"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "util/Ecce.H"
#include "util/PreferenceLabels.H"
#include "util/Preferences.H"

using std::string;
using std::vector;

namespace Seed {

static const char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static const char* const kKey = "Seed";

static string where(const string& path, int line)
{
  return path + ":" + std::to_string(line) + ": ";
}

static void chomp(string& line)
{
  if (!line.empty() && line.back() == '\r') line.pop_back();
}

bool readGroups(const string& path, vector<Group>& out, string& error)
{
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot read " + path; return false; }
  out.clear();
  string line;
  int number = 0;
  while (std::getline(in, line)) {
    number++;
    chomp(line);
    std::istringstream words(line);
    string kind;
    if (!(words >> kind) || kind[0] == '#') continue;
    string rest;
    std::getline(words >> std::ws, rest);
    if (kind == "group") {
      Group g;
      std::istringstream head(rest);
      if (!(head >> g.number >> g.key >> g.section) ||
          g.number != (int)out.size()) {
        error = where(path, number) + "groups must be numbered 0, 1, 2, ...";
        return false;
      }
      std::getline(head >> std::ws, g.label);
      out.push_back(g);
    } else if (out.empty() || rest.empty()) {
      error = where(path, number) + "no group for this line";
      return false;
    } else if (kind == "code") {
      out.back().codes.push_back(rest);
    } else if (kind == "panel") {
      out.back().panels.push_back(rest);
    } else if (kind == "menu") {
      out.back().menus.push_back(rest);
    } else {
      error = where(path, number) + "unknown word " + kind;
      return false;
    }
  }
  return true;
}

const vector<Group>& groups()
{
  static vector<Group> table;
  static bool read = false;
  if (!read) {
    read = true;
    string error;
    if (!readGroups(string(Ecce::ecceDataPath()) + "/client/config/seeds.txt",
                    table, error))
      table.clear();
  }
  return table;
}

// GF(32) with x^5 + x^2 + 1: the check is Damm's over x*y = 2x + y.
static int times2(int r)
{
  r <<= 1;
  return r & 32 ? (r ^ 0x25) : r;
}

static int valueOf(char c)
{
  for (int i = 0; i < 32; i++)
    if (kAlphabet[i] == c) return i;
  return -1;
}

string normalise(const string& id)
{
  string out;
  for (char c : id) {
    if (c == '-' || isspace((unsigned char)c)) continue;
    c = (char)toupper((unsigned char)c);
    if (c == 'O') c = '0';
    if (c == 'I' || c == 'L') c = '1';
    out += c;
  }
  return out;
}

char checkChar(const string& four)
{
  int r = 0;
  for (char c : four) {
    int v = valueOf(c);
    if (v < 0) return 0;
    r = times2(r) ^ v;
  }
  return kAlphabet[times2(r)];
}

string checkId(const string& id)
{
  const string n = normalise(id);
  if (n.size() != 5)
    return "A seed has 4 characters and a check character, such as 0001-2.";
  for (char c : n)
    if (valueOf(c) < 0)
      return string("A seed has no letter ") + c + ".";
  if (checkChar(n.substr(0, 4)) != n[4])
    return "This is not a seed: a character is wrong or two are swapped.";
  return "";
}

string pretty(const string& id)
{
  const string n = normalise(id);
  return checkId(n).empty() ? n.substr(0, 4) + "-" + n.substr(4) : id;
}

static bool readItem(std::istringstream& words, Item& item)
{
  if (!(words >> item.kind)) return false;
  std::getline(words >> std::ws, item.pattern);
  return (item.kind == "code" || item.kind == "panel" || item.kind == "menu")
         && !item.pattern.empty();
}

bool readSeeds(const string& path, bool shipped, vector<Entry>& out,
               string& error)
{
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot read " + path; return false; }
  string line;
  int number = 0;
  vector<Entry> read;
  while (std::getline(in, line)) {
    number++;
    chomp(line);
    std::istringstream words(line);
    string kind;
    if (!(words >> kind) || kind[0] == '#') continue;
    if (kind == "seed") {
      Entry e;
      words >> e.id;
      const string bad = checkId(e.id);
      if (!bad.empty()) { error = where(path, number) + bad; return false; }
      e.id = pretty(e.id);
      if ((e.id[0] == 'Z') == shipped) {
        error = where(path, number) + (shipped ?
            "ids beginning with Z are for local seeds" :
            "a local seed's id begins with Z");
        return false;
      }
      e.file = path;
      read.push_back(e);
      continue;
    }
    if (read.empty()) { error = where(path, number) + "no seed line"; return false; }
    Entry& e = read.back();
    string rest;
    if (kind == "name" || kind == "about") {
      std::getline(words >> std::ws, rest);
      (kind == "name" ? e.name : e.about) = rest;
    } else if (kind == "show") {
      string key;
      while (words >> key) e.show.push_back(key);
    } else if (kind == "add" || kind == "remove") {
      Item item;
      if (!readItem(words, item)) {
        error = where(path, number) + kind + " needs code, panel or menu and a name";
        return false;
      }
      (kind == "add" ? e.add : e.remove).push_back(item);
    } else {
      error = where(path, number) + "unknown word " + kind;
      return false;
    }
  }
  out.insert(out.end(), read.begin(), read.end());
  return true;
}

string localDir()
{
  return string(Ecce::realUserPrefPath()) + "seeds/";
}

static vector<string> localDirs()
{
  vector<string> dirs(1, localDir());
  // A data server's seeds folder can be listed here (a mount or a copy).
  if (const char* more = getenv("ECCE_SEED_PATH")) {
    std::stringstream list(more);
    string dir;
    while (std::getline(list, dir, ':'))
      if (!dir.empty()) dirs.push_back(dir);
  }
  return dirs;
}

static vector<Entry> g_seeds;
static bool g_read = false;

void reload()
{
  g_read = false;
}

const vector<Entry>& seeds()
{
  if (g_read) return g_seeds;
  g_read = true;
  g_seeds.clear();
  string error;
  readSeeds(string(Ecce::ecceDataPath()) + "/client/config/seed-table.txt",
            true, g_seeds, error);
  namespace fs = std::filesystem;
  for (const string& dir : localDirs()) {
    std::error_code ec;
    vector<string> files;
    for (fs::directory_iterator i(dir, ec), end; !ec && i != end; i.increment(ec))
      if (i->path().extension() == ".seed") files.push_back(i->path().string());
    std::sort(files.begin(), files.end());
    for (const string& f : files) {
      vector<Entry> one;
      if (readSeeds(f, false, one, error))
        g_seeds.insert(g_seeds.end(), one.begin(), one.end());
    }
  }
  return g_seeds;
}

const Entry* find(const string& id, string& error)
{
  error = checkId(id);
  if (!error.empty()) return NULL;
  const string p = pretty(id);
  for (const Entry& e : seeds())
    if (e.id == p) return &e;
  error = p[0] == 'Z' ?
      "No local seed " + p + " on this computer (" + localDir() + ")." :
      "No seed " + p + " in this version of ECCE.";
  return NULL;
}

string format(const Entry& e)
{
  string s = "seed " + e.id + "\n  name " + e.name + "\n";
  if (!e.about.empty()) s += "  about " + e.about + "\n";
  s += "  show";
  for (const string& k : e.show) s += " " + k;
  s += "\n";
  for (const Item& i : e.add) s += "  add " + i.kind + " " + i.pattern + "\n";
  for (const Item& i : e.remove) s += "  remove " + i.kind + " " + i.pattern + "\n";
  return s;
}

string saveLocal(Entry entry, string& error)
{
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::create_directories(localDir(), ec);
  reload();
  seeds();
  // Z, then three characters counted up; the check makes the fifth.
  for (int n = 1; n < 32 * 32 * 32; n++) {
    string four = "Z";
    four += kAlphabet[n / 1024];
    four += kAlphabet[(n / 32) % 32];
    four += kAlphabet[n % 32];
    const string id = four + "-" + checkChar(four);
    bool used = false;
    for (const Entry& e : g_seeds) used = used || e.id == id;
    const string path = localDir() + four + checkChar(four) + ".seed";
    if (used || fs::exists(path)) continue;
    entry.id = id;
    std::ofstream out(path.c_str());
    out << "# A local ECCE seed, made with Tools > Seed Editor.\n" << format(entry);
    out.close();
    if (!out) { error = "cannot write " + path; return ""; }
    reload();
    return id;
  }
  error = "no free local seed id";
  return "";
}

// EcceGlobal is read once per process, and again after store().
static bool g_haveStored = false;
static string g_stored;

string current()
{
  const char* env = getenv("ECCE_SEED");
  if (env) return env;
  if (!g_haveStored) {
    g_haveStored = true;
    g_stored.clear();
    Preferences(PrefLabels::GLOBALPREFFILE).getString(kKey, g_stored);
  }
  return g_stored;
}

bool store(const string& id, string& error)
{
  string value;
  if (!id.empty()) {
    if (!find(id, error)) return false;
    value = pretty(id);
  }
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  pref.setString(kKey, value);
  pref.saveFile();
  g_haveStored = false;
  return true;
}

bool match(const string& pattern, const string& text)
{
  size_t p = 0, t = 0, star = string::npos, mark = 0;
  while (t < text.size()) {
    if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      mark = t;
    } else if (p < pattern.size() && pattern[p] == text[t]) {
      p++;
      t++;
    } else if (star != string::npos) {
      p = star + 1;
      t = ++mark;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') p++;
  return p == pattern.size();
}

string plainLabel(const string& label)
{
  string out;
  for (size_t i = 0; i < label.size(); i++) {
    if (label[i] == '\t') break;
    if (label[i] == '&') {
      if (i + 1 < label.size() && label[i + 1] == '&') out += label[++i];
      continue;
    }
    out += label[i];
  }
  while (!out.empty() && (out.back() == '.' || out.back() == ' ' ||
                          (unsigned char)out.back() == 0xa6))
    out.pop_back();
  // "…" is three bytes in UTF-8; the loop above took its last one.
  if (out.size() >= 2 && (unsigned char)out[out.size() - 1] == 0x80 &&
      (unsigned char)out[out.size() - 2] == 0xe2)
    out.erase(out.size() - 2);
  return out;
}


static const vector<string>& field(const Group& g, const string& kind)
{
  return kind == "code" ? g.codes : kind == "panel" ? g.panels : g.menus;
}

static bool listed(const vector<Item>& items, const string& kind,
                   const string& text)
{
  for (const Item& i : items)
    if (i.kind == kind && match(i.pattern, text)) return true;
  return false;
}

bool hides(const Entry* e, const string& kind, const string& text)
{
  if (!e || text.empty()) return false;
  if (listed(e->remove, kind, text)) return true;
  if (listed(e->add, kind, text)) return false;
  // Hidden when a group the seed does not show names it and no group the
  // seed shows does; what no group names is always shown.
  bool inHidden = false;
  for (const Group& g : groups()) {
    bool named = false;
    for (const string& p : field(g, kind)) named = named || match(p, text);
    if (!named) continue;
    if (std::find(e->show.begin(), e->show.end(), g.key) != e->show.end())
      return false;
    inHidden = true;
  }
  return inHidden;
}

// The seed in use; looked up again when the stored id changes.
static const Entry* inUse()
{
  const string id = current();
  if (id.empty()) return NULL;
  string error;
  return find(id, error);
}

bool hidesCode(const string& applicationType)
{
  return hides(inUse(), "code", applicationType);
}

bool hidesPanel(const string& name)
{
  return hides(inUse(), "panel", name);
}

bool hidesMenu(const string& label)
{
  return hides(inUse(), "menu", plainLabel(label));
}

}  // namespace Seed
