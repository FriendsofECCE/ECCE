// ECCE's own reading of a <CodeEntry> (CodeEntry.H), for code_entry_test.py.
// stdin, one type a line, tab-separated: type, code, content type, 1 or 0 for
// "has the element", then name=value.  Prints what the lists would show.
// A pair category=TEXT stands for the type's <Category> element.
// With the argument "order": the Preferences > Codes rows, "heading<TAB>label".
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>

#include "dsm/CodeEntry.H"

int main(int argc, char **argv)
{
  const bool order = argc > 1 && std::string(argv[1]) == "order";
  std::vector<CodeEntry> rows;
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
    CodeEntry e = CodeEntry::read(code, type, given == "1",
        [&](const char *name) { return have[name]; });
    e.category = have["category"];
    if (order) {
      if (e.preferencesRow(content)) rows.push_back(e);
      continue;
    }
    char colour[8];
    std::snprintf(colour, sizeof colour, "#%02x%02x%02x", e.r, e.g, e.b);
    std::cout << type << '\t'
              << (e.workflowStep(content) ? e.shortLabel + " " + colour : "-") << '\t'
              << (e.preferencesRow(content) ? e.label + "|" + e.text + "|" +
                  (e.experimental ? "experimental" : "") : "-") << '\t'
              << e.title << std::endl;
  }
  std::stable_sort(rows.begin(), rows.end(), CodeEntry::preferencesBefore);
  for (const CodeEntry& e : rows)
    std::cout << e.heading() << '\t' << e.label << std::endl;
  return 0;
}
