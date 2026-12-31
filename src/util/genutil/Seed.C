#include "util/Seed.H"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "util/Ecce.H"
#include "util/PreferenceLabels.H"
#include "util/Preferences.H"

using std::set;
using std::string;
using std::vector;

namespace Seed {

static const char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static const char* const kKey = "Seed";
static const int kVersionBits = 4;

bool readTable(const string& path, vector<Group>& out, string& error)
{
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot read " + path; return false; }
  out.clear();
  string line;
  int number = 0;
  while (std::getline(in, line)) {
    number++;
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    std::istringstream words(line);
    string kind;
    if (!(words >> kind) || kind[0] == '#') continue;
    string rest;
    std::getline(words >> std::ws, rest);
    if (kind == "group") {
      Group g;
      std::istringstream head(rest);
      if (!(head >> g.bit >> g.key >> g.section) || g.bit < 0 ||
          g.bit != (int)out.size()) {
        error = path + ":" + std::to_string(number) +
                ": groups must be numbered 0, 1, 2, ... in order";
        return false;
      }
      std::getline(head >> std::ws, g.label);
      out.push_back(g);
    } else if (out.empty() || rest.empty()) {
      error = path + ":" + std::to_string(number) + ": no group for this line";
      return false;
    } else if (kind == "code") {
      out.back().codes.push_back(rest);
    } else if (kind == "panel") {
      out.back().panels.push_back(rest);
    } else if (kind == "menu") {
      out.back().menus.push_back(rest);
    } else {
      error = path + ":" + std::to_string(number) + ": unknown word " + kind;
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
    if (!readTable(string(Ecce::ecceDataPath()) + "/client/config/seeds.txt",
                   table, error))
      table.clear();
  }
  return table;
}

// Luhn mod 32: catches every single wrong character and most swaps of two
// neighbours.
static int checkValue(const vector<int>& values)
{
  int factor = 2, sum = 0;
  for (size_t i = values.size(); i-- > 0;) {
    int addend = factor * values[i];
    factor = factor == 2 ? 1 : 2;
    sum += addend / 32 + addend % 32;
  }
  return (32 - sum % 32) % 32;
}

static int valueOf(char c)
{
  c = (char)toupper((unsigned char)c);
  if (c == 'O') c = '0';
  if (c == 'I' || c == 'L') c = '1';
  for (int i = 0; i < 32; i++)
    if (kAlphabet[i] == c) return i;
  return -1;
}

static string grouped(const string& plain)
{
  string out;
  for (size_t i = 0; i < plain.size(); i++) {
    if (i && i % 4 == 0) out += '-';
    out += plain[i];
  }
  return out;
}

string encode(const set<int>& hidden, const vector<Group>& table)
{
  int top = -1;
  for (const Group& g : table) top = std::max(top, g.bit);
  bool any = false;
  for (int b : hidden) any = any || (b >= 0 && b <= top);
  if (!any) return string();
  const int bits = kVersionBits + top + 1;
  vector<int> values((bits + 4) / 5, 0);
  auto put = [&](int at) { values[at / 5] |= 1 << (at % 5); };
  for (int i = 0; i < kVersionBits; i++)
    if (VERSION & (1 << i)) put(i);
  for (int b : hidden)
    if (b >= 0 && b <= top) put(kVersionBits + b);
  values.push_back(checkValue(values));
  string plain;
  for (int v : values) plain += kAlphabet[v];
  return grouped(plain);
}

string normalise(const string& seed)
{
  string plain;
  for (char c : seed) {
    if (c == '-' || isspace((unsigned char)c)) continue;
    int v = valueOf(c);
    plain += v < 0 ? c : kAlphabet[v];
  }
  return grouped(plain);
}

bool decode(const string& seed, set<int>& hidden, string& error)
{
  hidden.clear();
  vector<int> values;
  for (char c : seed) {
    if (c == '-' || isspace((unsigned char)c)) continue;
    const int v = valueOf(c);
    if (v < 0) {
      error = string("'") + c + "' is not a seed character";
      return false;
    }
    values.push_back(v);
  }
  if (values.empty()) return true;
  if (values.size() < 2) { error = "the seed is too short"; return false; }
  const int check = values.back();
  values.pop_back();
  if (checkValue(values) != check) {
    error = "the check character does not match: a character is mistyped";
    return false;
  }
  auto bit = [&](int at) { return (values[at / 5] >> (at % 5)) & 1; };
  int version = 0;
  for (int i = 0; i < kVersionBits; i++) version |= bit(i) << i;
  if (version != VERSION) {
    error = "this seed is for another version of ECCE (seed version " +
            std::to_string(version) + ")";
    return false;
  }
  for (int at = kVersionBits; at < (int)values.size() * 5; at++)
    if (bit(at)) hidden.insert(at - kVersionBits);
  return true;
}

string current()
{
  const char* env = getenv("ECCE_SEED");
  if (env) return env;
  string value;
  Preferences(PrefLabels::GLOBALPREFFILE).getString(kKey, value);
  return value;
}

// The hidden bits of the seed in use: EcceGlobal is read once per process,
// and again after store().
static bool g_known = false;
static set<int> g_hidden;

static const set<int>& hiddenNow()
{
  if (!g_known) {
    g_known = true;
    string error;
    if (!decode(current(), g_hidden, error)) g_hidden.clear();
  }
  return g_hidden;
}

bool store(const string& seed, string& error)
{
  set<int> bits;
  if (!decode(seed, bits, error)) return false;
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  pref.setString(kKey, encode(bits));
  pref.saveFile();
  g_known = false;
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

template <typename Field>
static bool hides(Field field, const string& text)
{
  const set<int>& hidden = hiddenNow();
  if (hidden.empty()) return false;
  for (const Group& g : groups()) {
    if (g.bit == 0 || !hidden.count(g.bit)) continue;
    for (const string& pattern : g.*field)
      if (match(pattern, text)) return true;
  }
  return false;
}

bool hidesCode(const string& applicationType)
{
  return !applicationType.empty() && hides(&Group::codes, applicationType);
}

bool hidesPanel(const string& name)
{
  return hides(&Group::panels, name);
}

bool hidesMenu(const string& label)
{
  const string plain = plainLabel(label);
  return !plain.empty() && hides(&Group::menus, plain);
}

}  // namespace Seed
