// ECCE's own reading of a <CodeEntry> (CodeEntry.H), for code_entry_test.py.
// stdin, one type a line, tab-separated: type, code, content type, 1 or 0 for
// "has the element", then name=value.  Prints what the lists would show.
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>

#include "dsm/CodeEntry.H"

int main()
{
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string type, code, content, given, pair;
    std::getline(in, type, '\t');
    std::getline(in, code, '\t');
    std::getline(in, content, '\t');
    std::getline(in, given, '\t');
    std::map<std::string, std::string> have;
    while (std::getline(in, pair, '\t'))
      have[pair.substr(0, pair.find('='))] = pair.substr(pair.find('=') + 1);
    const CodeEntry e = CodeEntry::read(code, type, given == "1",
        [&](const char *name) { return have[name]; });
    char colour[8];
    std::snprintf(colour, sizeof colour, "#%02x%02x%02x", e.r, e.g, e.b);
    std::cout << type << '\t'
              << (e.workflowStep(content) ? e.shortLabel + " " + colour : "-") << '\t'
              << (e.preferencesRow(content) ? e.label + "|" + e.text + "|" +
                  (e.experimental ? "experimental" : "") : "-") << '\t'
              << e.title << std::endl;
  }
  return 0;
}
