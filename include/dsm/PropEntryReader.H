// Splits the output of a parse script into its "key: NAME ... END" entries,
// so that a broken one cannot take the next one's values.  Header only, no
// ECCE dependencies: tests/parsers compiles it with plain g++.
#ifndef PROPENTRYREADER_H
#define PROPENTRYREADER_H

#include <istream>
#include <sstream>
#include <string>

class PropEntryReader {
 public:
  explicit PropEntryReader(std::istream& in) : p_in(in)
  { while ((p_more = bool(std::getline(p_in, p_line))) && !isKey()) ; }

  // name is empty when the key: line has none.  text is what follows that
  // line, up to the next key: line.
  bool next(std::string& name, std::string& text)
  {
    name.clear();
    text.clear();
    if (!p_more) return false;
    std::istringstream line(p_line.substr(p_line.find("key:") + 4));
    line >> name;
    while ((p_more = bool(std::getline(p_in, p_line))) && !isKey()) {
      text += p_line;
      text += '\n';
    }
    return true;
  }

 private:
  bool isKey() const
  {
    const size_t p = p_line.find_first_not_of(" \t");
    return p != std::string::npos && p_line.compare(p, 4, "key:") == 0;
  }

  std::istream& p_in;
  std::string p_line;
  bool p_more;
};

#endif
