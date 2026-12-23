// The small part of XML that UPF files use: elements, attributes, text,
// comments.  Pseudopotential files come from anywhere, so every error is an
// exception with a line number and never a guess.
#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace pw {

struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct XmlNode {
  std::string name;
  int line = 0;
  std::map<std::string, std::string> attributes;
  std::string text;
  std::vector<XmlNode> children;

  const XmlNode* child(const std::string& tag) const;
};

// The root element.  The content of PP_INFO is free text (generator input,
// often with bare '<' and '&'), so it is skipped unread.
XmlNode parseXml(const std::string& text);

}  // namespace pw
