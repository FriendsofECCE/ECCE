#include "util/SecretMask.H"

#include <algorithm>
#include <cctype>
#include <vector>

using std::string;

static const char* const MASKED = "<masked>";

static string lower(string s)
{
  for (char& c : s) c = std::tolower((unsigned char)c);
  return s;
}

static bool wordChar(char c)
{
  return std::isalnum((unsigned char)c) || c == '_' || c == '-';
}

static bool blank(char c) { return c == ' ' || c == '\t'; }

static bool endsWith(const string& s, const string& end)
{
  return s.size() >= end.size() &&
         s.compare(s.size() - end.size(), end.size(), end) == 0;
}

static bool secretName(const string& word)
{
  for (const char* part : {"pass", "secret", "token", "credential", "cookie",
                           "auth"})
    if (word.find(part) != string::npos) return true;
  //  PWD and OLDPWD are folders
  return endsWith(word, "key") || endsWith(word, "pw") ||
         (endsWith(word, "pwd") && word != "pwd" && word != "oldpwd");
}

static bool passwordWord(const string& word)
{
  return word == "password" || word == "passwd" || word == "passphrase";
}

//  "name = value", "name: value", "name": "value": the rest of the line.
static void maskAssignment(string& line)
{
  for (size_t i = 0; i < line.size(); i++) {
    if (line[i] != '=' && line[i] != ':') continue;
    size_t end = i;
    while (end > 0 && blank(line[end - 1])) end--;
    if (end > 0 && (line[end - 1] == '"' || line[end - 1] == '\'')) end--;
    size_t start = end;
    while (start > 0 && wordChar(line[start - 1])) start--;
    if (!secretName(lower(line.substr(start, end - start)))) continue;
    size_t value = i + 1;
    while (value < line.size() && blank(line[value])) value++;
    if (value < line.size()) line = line.substr(0, value) + MASKED;
    return;
  }
}

//  scheme://user:password@host
static void maskUrls(string& line)
{
  size_t at = 0;
  while ((at = line.find("://", at)) != string::npos) {
    at += 3;
    const size_t end = line.find_first_of("/ \t", at);
    const string who = line.substr(at, end == string::npos ? end : end - at);
    const size_t colon = who.find(':'), host = who.rfind('@');
    if (colon != string::npos && host != string::npos && colon < host)
      line.replace(at + colon + 1, host - colon - 1, MASKED);
  }
}

//  --password VALUE, Bearer VALUE, and a line that starts with password VALUE
static void maskArguments(string& line)
{
  bool first = true;
  for (size_t i = 0; i < line.size(); i++) {
    if (!wordChar(line[i])) continue;
    const size_t start = i;
    while (i < line.size() && wordChar(line[i])) i++;
    const string word = lower(line.substr(start, i - start));
    const string name = word.substr(std::min(word.find_first_not_of('-'),
                                             word.size()));
    const bool option = name.size() < word.size() &&
        (passwordWord(name) || name == "token" || name == "secret" ||
         name == "api-key");
    const bool wanted = option || word == "bearer" ||
                        (first && passwordWord(word));
    first = false;
    size_t value = i;
    while (value < line.size() && blank(line[value])) value++;
    if (!wanted || value == i || value == line.size()) continue;
    const bool quoted = line[value] == '"' || line[value] == '\'';
    size_t end = quoted ? line.find(line[value], value + 1)
                        : line.find_first_of(" \t", value);
    end = end == string::npos ? line.size() : end + quoted;
    line.replace(value, end - value, MASKED);
    i = value + string(MASKED).size();
  }
}

static void maskKnownTokens(string& line)
{
  for (const char* prefix : {"sk-", "hf_", "ghp_", "gho_", "ghs_", "ghu_",
                             "ghr_", "github_pat_", "glpat-", "xox", "AKIA",
                             "eyJ"}) {
    size_t at = 0;
    while ((at = line.find(prefix, at)) != string::npos) {
      size_t end = at;
      while (end < line.size() && (wordChar(line[end]) || line[end] == '.'))
        end++;
      const bool start = at == 0 || !std::isalnum((unsigned char)line[at - 1]);
      if (start && end - at >= string(prefix).size() + 8)
        line.replace(at, end - at, MASKED);
      at++;
    }
  }
}

static bool keyData(const string& line)
{
  return line.size() > 1 &&
         line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrst"
                                "uvwxyz0123456789+/=\r") == string::npos;
}

string SecretMask::mask(const string& text)
{
  std::vector<string> lines;
  bool inKey = false;
  for (size_t at = 0; at <= text.size();) {
    size_t end = text.find('\n', at);
    if (end == string::npos) end = text.size();
    string line = text.substr(at, end - at);
    at = end + 1;
    const bool key = line.find("PRIVATE KEY") != string::npos;
    if (key && line.find("BEGIN") != string::npos) inKey = true;
    const bool last = key && line.find("END") != string::npos;
    if (last && !inKey)   // the end of a log may start inside a key
      for (size_t i = lines.size(); i-- > 0 && keyData(lines[i]);)
        lines[i] = MASKED;
    if (inKey || last) {
      line = MASKED;
    } else {
      maskUrls(line);
      maskArguments(line);
      maskKnownTokens(line);
      maskAssignment(line);
    }
    if (last) inKey = false;
    lines.push_back(line);
  }
  string out;
  for (size_t i = 0; i < lines.size(); i++) out += (i ? "\n" : "") + lines[i];
  return out;
}
