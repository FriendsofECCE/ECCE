/**
 * @file
 *
 * See InputMark.H.
 */
#include <cstdint>
#include <cstdio>
#include <istream>
#include <iterator>
#include <memory>
#include <regex>

#include "dsm/InputMark.H"
#include "dsm/JCode.H"
#include "dsm/TaskJob.H"

using std::string;


namespace {

bool storedText(TaskJob *task, string& text)
{
  std::unique_ptr<std::istream> is(task->getDataFile(JCode::PRIMARY_INPUT));
  if (!is) return false;
  text.assign(std::istreambuf_iterator<char>(*is),
              std::istreambuf_iterator<char>());
  return !text.empty();
}

string unixEnds(const string& text)
{
  string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++)
    if (text[i] != '\r' || i + 1 == text.size() || text[i + 1] != '\n')
      out += text[i];
  return out;
}

// An editor that only opened and saved the file may change the line ends and
// the last empty lines.
string plain(const string& text)
{
  string out = unixEnds(text);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
    out.pop_back();
  return out;
}

}


// FNV-1a 64 over the text, with its length: stable across platforms.
string InputMark::raw(const string& text)
{
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < text.size(); i++) {
    h ^= (unsigned char)text[i];
    h *= 1099511628211ULL;
  }
  char buf[48];
  snprintf(buf, sizeof buf, "%zu:%016llx", text.size(), (unsigned long long)h);
  return buf;
}


string InputMark::full(const string& text)
{
  return raw(text) + " " + raw(plain(text));
}


string InputMark::withoutLaunchText(const string& text, const string& launchAdds)
{
  if (launchAdds.empty()) return text;
  try {
    const std::regex adds(launchAdds, std::regex::ECMAScript | std::regex::icase);
    string out;
    size_t pos = 0;
    while (pos < text.size()) {
      size_t eol = text.find('\n', pos);
      const bool ended = eol != string::npos;
      if (!ended) eol = text.size();
      const string line = text.substr(pos, eol - pos);
      // std::regex recurses per character; no launch line is this long.
      const string kept = line.size() > 2000 ? line : std::regex_replace(line, adds, "$1");
      if (!kept.empty() || line.empty()) {
        out += kept;
        if (ended) out += '\n';
      }
      pos = eol + 1;
    }
    return out;
  } catch (const std::regex_error&) {
    return text;
  }
}


InputMark::State InputMark::compare(const string& rawMark, const string& fullMark,
                                    const string& text, const string& launchAdds)
{
  if (rawMark.empty() || text.empty() || raw(text) == rawMark) return UNTOUCHED;
  const size_t gap = fullMark.find(' ');
  if (gap != string::npos && fullMark.compare(0, gap, rawMark) == 0)
    return raw(plain(text)) == fullMark.substr(gap + 1) ? UNTOUCHED : EDITED;
  const string lf = unixEnds(text);
  const string own = withoutLaunchText(lf, launchAdds);
  if (raw(lf) == rawMark || raw(own) == rawMark) return UNTOUCHED;
  // The launch ends the last line, which the generator may have left open.
  if (!own.empty() && own.back() == '\n' &&
      raw(own.substr(0, own.size() - 1)) == rawMark)
    return UNTOUCHED;
  return UNSURE;
}


InputMark::State InputMark::state(TaskJob *task)
{
  if (!task) return UNTOUCHED;
  const string mark = task->getProp(TaskJob::inputFingerprintProp());
  string text;
  if (mark.empty() || !storedText(task, text)) return UNTOUCHED;
  string adds;
  if (const JCode *code = task->application()) code->get_string("LaunchAdds", adds);
  return compare(mark, task->getProp(TaskJob::inputMarkProp()), text, adds);
}


bool InputMark::holds(TaskJob *task)
{
  return task && !task->getProp(TaskJob::inputFingerprintProp()).empty() &&
         state(task) == UNTOUCHED;
}


void InputMark::store(TaskJob *task)
{
  string text;
  if (!task || !storedText(task, text)) return;
  task->addProp(TaskJob::inputFingerprintProp(), raw(text));
  task->addProp(TaskJob::inputMarkProp(), full(text));
}
