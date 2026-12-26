#include "util/SecretMask.H"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <deque>
#include <functional>
#include <set>

using std::string;

static const char* const MASKED = "<masked>";

// A key has far fewer lines; more lines of one word are not kept back.
static const size_t KEY_LINES = 2000;

static char low(char c) { return std::tolower((unsigned char)c); }

static bool alnum(char c) { return std::isalnum((unsigned char)c); }

static bool wordChar(char c) { return alnum(c) || c == '_' || c == '-'; }

static bool blank(char c) { return c == ' ' || c == '\t'; }

static string lower(const string& s, size_t from, size_t to)
{
  string word = s.substr(from, to - from);
  for (char& c : word) c = low(c);
  return word;
}

static bool endsWith(const string& s, const string& end)
{
  return s.size() >= end.size() &&
         s.compare(s.size() - end.size(), end.size(), end) == 0;
}

// Ordinary words that hold one of the parts secretName() looks for
static bool harmless(const string& letters)
{
  static const std::set<string> words = {
    "author", "authors", "authored", "authoring", "authority", "authorities",
    "authoritative", "bypass", "bypassed", "bypasses", "bypassing", "compass",
    "passed", "passes", "passing", "passive", "passively", "passage",
    "passages", "passivated", "passivation", "monkey", "donkey", "turkey",
    "hockey", "jockey", "npw", "apw", "lapw", "flapw",
    "passwordauthentication", "passwordauthentications",
    "pubkeyauthentication", "pubkeyauthentications",
    "preferredauthentication", "preferredauthentications"};
  return words.count(letters) > 0;
}

static bool secretName(string word)
{
  word.erase(0, std::min(word.find_first_not_of('-'), word.size()));
  if (word == "pwd" || word == "oldpwd") return false;   // folders
  // Apache's modules, [authz_core:error], in front of its messages
  static const std::set<string> modules = {
    "basic", "core", "digest", "file", "groupfile", "host", "user"};
  for (const char* part : {"auth_", "authn_", "authz_"})
    if (word.rfind(part, 0) == 0 && modules.count(word.substr(strlen(part))))
      return false;
  for (size_t i = 0; i < word.size(); i++) {
    size_t end = i;
    while (end < word.size() && std::isalpha((unsigned char)word[end])) end++;
    if (end > i && harmless(word.substr(i, end - i)))
      std::fill(word.begin() + i, word.begin() + end, '_');
    i = end;
  }
  for (const char* part : {"pass", "secret", "token", "credential", "cookie",
                           "auth"})
    if (word.find(part) != string::npos) return true;
  return endsWith(word, "key") || endsWith(word, "pw") ||
         endsWith(word, "pwd");
}

static bool passwordWord(const string& word)
{
  return word == "password" || word == "passwd" || word == "passphrase";
}

// "password for joe": what follows is no password
static bool ordinaryWord(const string& word)
{
  static const std::set<string> words = {
    "is", "are", "was", "were", "has", "have", "had", "for", "of", "on", "in",
    "to", "or", "and", "not", "no", "from", "with", "by", "at", "as", "if",
    "the", "must", "may", "can", "cannot", "will", "should", "needs",
    "required", "incorrect", "wrong", "invalid", "expired", "changed",
    "accepted", "rejected", "failed", "missing", "empty", "protected",
    "authentication", "auth", "file", "files", "prompt", "dialog", "field",
    "entry", "login"};
  return words.count(word) > 0;
}

static size_t skipBlanks(const string& line, size_t at)
{
  while (at < line.size() && blank(line[at])) at++;
  return at;
}

static size_t skipWord(const string& line, size_t at)
{
  while (at < line.size() && wordChar(line[at])) at++;
  return at;
}

// Each rule reads the line once from left to right and writes a new one:
// changing it in place takes minutes on a line of many megabytes.

//  scheme://user:password@host
static void maskUrls(string& line)
{
  size_t at = 0, copied = 0;
  string out;
  while ((at = line.find("://", at)) != string::npos) {
    at += 3;
    size_t colon = string::npos, host = string::npos, end = at;
    for (; end < line.size() && line[end] != '/' && !blank(line[end]); end++) {
      if (line[end] == ':' && colon == string::npos) colon = end;
      if (line[end] == '@') host = end;
    }
    if (colon != string::npos && host != string::npos && colon + 1 < host) {
      out.append(line, copied, colon + 1 - copied).append(MASKED);
      copied = host;
    }
    at = end;
  }
  if (copied) line = out.append(line, copied, string::npos);
}

static size_t tokenPrefix(const string& line, size_t at)
{
  const char* s = line.c_str() + at;
  if (!strchr("shgxAe", *s)) return 0;
  for (const char* prefix : {"sk-", "hf_", "github_pat_", "glpat-", "AKIA",
                             "eyJ"})
    if (!strncmp(s, prefix, strlen(prefix))) return strlen(prefix);
  if (s[0] == 'g' && s[1] == 'h' && s[2] >= 'a' && s[2] <= 'z' && s[3] == '_')
    return 4;
  if (!strncmp(s, "xox", 3) && s[3] >= 'a' && s[3] <= 'z' && s[4] == '-')
    return 5;
  return 0;
}

static void maskKnownTokens(string& line)
{
  size_t copied = 0;
  string out;
  for (size_t i = 0; i < line.size(); i++) {
    if (i > 0 && alnum(line[i - 1])) continue;
    const size_t prefix = tokenPrefix(line, i);
    if (!prefix) continue;
    size_t end = i + prefix;
    while (end < line.size() && (wordChar(line[end]) || line[end] == '.' ||
                                 line[end] == '/' || line[end] == '+'))
      end++;
    if (end - i < prefix + 8) continue;
    out.append(line, copied, i - copied).append(MASKED);
    copied = end;
    i = end - 1;
  }
  if (copied) line = out.append(line, copied, string::npos);
}

//  A line that starts with password VALUE: all of it, it may be several words
static bool maskPasswordLine(string& line)
{
  size_t start = 0;
  while (start < line.size() && !wordChar(line[start])) start++;
  const size_t end = skipWord(line, start), value = skipBlanks(line, end);
  if (value == end || value == line.size() || line[value] == '=' ||
      line[value] == ':' || !passwordWord(lower(line, start, end)))
    return false;
  line.replace(value, string::npos, MASKED);
  return true;
}

//  "AuthCache::read(" in the stack of a crash is no assignment.
static bool methodName(const string& line, size_t colons)
{
  if (line.compare(colons, 2, "::") != 0) return false;
  size_t at = colons + 2;
  if (at < line.size() && line[at] == '~') at++;
  const size_t start = at;
  while (at < line.size() && (alnum(line[at]) || line[at] == '_')) at++;
  return at > start && at < line.size() && line[at] == '(';
}

//  "name = value", "name: value", "name": "value", also with \" for ": the
//  rest of the line.
static void maskAssignment(string& line)
{
  for (size_t i = 0; i < line.size(); i++) {
    if (line[i] != '=' && line[i] != ':') continue;
    size_t end = i;
    while (end > 0 && blank(line[end - 1])) end--;
    if (end > 0 && (line[end - 1] == '"' || line[end - 1] == '\'')) end--;
    while (end > 0 && line[end - 1] == '\\') end--;
    size_t start = end;
    while (start > 0 && wordChar(line[start - 1])) start--;
    if (start == end || !secretName(lower(line, start, end)) ||
        (end == i && methodName(line, i)))
      continue;
    const size_t value = skipBlanks(line, i + 1);
    if (value < line.size()) line.replace(value, string::npos, MASKED);
    return;
  }
}

//  One argument as a shell reads it; a quote left open runs to the end.
static size_t skipArgument(const string& line, size_t at)
{
  while (at < line.size() && !blank(line[at])) {
    const char c = line[at++];
    if (c == '\\' && at < line.size() && blank(line[at])) at++;
    if (c != '"' && c != '\'') continue;
    while (at < line.size() && line[at] != c)
      at += c == '"' && line[at] == '\\' ? 2 : 1;
    at = std::min(at + 1, line.size());
  }
  return at;
}

//  --password VALUE, --db-token VALUE, Bearer VALUE, login joe password VALUE
static void maskArguments(string& line)
{
  size_t copied = 0;
  string out;
  for (size_t i = 0; i < line.size(); i++) {
    if (!wordChar(line[i])) continue;
    const size_t start = i;
    i = skipWord(line, i);
    const size_t value = skipBlanks(line, i);
    if (value == i || value == line.size() || line[value] == '=' ||
        line[value] == ':' || !strchr("-bBpP", line[start]))
      continue;
    const string word = lower(line, start, i);
    if (!(word[0] == '-' ? secretName(word) : word == "bearer" ||
          (passwordWord(word) &&
           !ordinaryWord(lower(line, value, skipWord(line, value))))))
      continue;
    out.append(line, copied, value - copied).append(MASKED);
    copied = skipArgument(line, value);
    i = copied - 1;
  }
  if (copied) line = out.append(line, copied, string::npos);
}

static bool keyData(const string& line)
{
  const size_t start = skipBlanks(line, 0);
  size_t end = line.size();
  while (end > start && (blank(line[end - 1]) || line[end - 1] == '\r')) end--;
  if (end - start < 2 || line.size() >= 200) return false;
  for (size_t i = start; i < end; i++)
    if (!alnum(line[i]) && line[i] != '+' && line[i] != '/' && line[i] != '=')
      return false;
  return true;
}

static size_t keyMark(const string& line, const char* word)
{
  for (const char* dash : {"-----", "---- "}) {
    const size_t at = line.find(dash + string(word) + " ");
    if (at != string::npos && line.find("PRIVATE KEY", at) != string::npos)
      return at;
  }
  return string::npos;
}

namespace {

class Masker
{
public:
  explicit Masker(std::function<void(const string&)> write) : p_write(write) {}

  //  One line, with its line feed when it has one
  void add(string line)
  {
    const bool feed = !line.empty() && line.back() == '\n';
    if (feed) line.pop_back();
    const string end = feed ? "\n" : "";
    const size_t first = keyMark(line, "BEGIN"), last = keyMark(line, "END");
    if (p_inKey || first != string::npos) {
      release(false);
      p_inKey = last == string::npos ||
                (!p_inKey && last < first);
      p_write(MASKED + end);
    } else if (last != string::npos) {
      release(true);   // the end of a log may start inside a key
      p_write(MASKED + end);
    } else if (keyData(line)) {
      maskLine(line);
      p_held.push_back(line + end);
      if (p_held.size() > KEY_LINES) {
        p_write(p_held.front());
        p_held.pop_front();
      }
    } else {
      release(false);
      maskLine(line);
      p_write(line + end);
    }
  }

  void finish() { release(false); }

private:
  static void maskLine(string& line)
  {
    maskUrls(line);
    maskKnownTokens(line);
    if (maskPasswordLine(line)) return;
    maskAssignment(line);
    maskArguments(line);
  }

  void release(bool key)
  {
    for (const string& line : p_held)
      p_write(!key ? line : line.back() == '\n' ? string(MASKED) + "\n"
                                                : MASKED);
    p_held.clear();
  }

  std::function<void(const string&)> p_write;
  std::deque<string> p_held;   // may turn out to be the end of a key
  bool p_inKey = false;
};

}  // namespace

string SecretMask::mask(const string& text)
{
  string out;
  Masker masker([&out](const string& s) { out += s; });
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size() - 1) + 1;
    masker.add(text.substr(at, end - at));
    at = end;
  }
  masker.finish();
  return out;
}

bool SecretMask::mask(std::FILE* in, std::FILE* out)
{
  bool written = true;
  Masker masker([&](const string& s) {
    written = written && std::fwrite(s.data(), 1, s.size(), out) == s.size();
  });
  char buf[65536];
  string line;
  size_t n;
  while (written && (n = std::fread(buf, 1, sizeof buf, in)) > 0)
    for (size_t at = 0; at < n;) {
      const void* feed = std::memchr(buf + at, '\n', n - at);
      const size_t end = feed ? (const char*)feed - buf + 1 : n;
      line.append(buf + at, end - at);
      at = end;
      if (!feed) break;
      masker.add(std::move(line));
      line.clear();
    }
  if (!line.empty()) masker.add(std::move(line));
  masker.finish();
  return written && !std::ferror(in);
}
