#include "xml.hpp"

#include <algorithm>
#include <cctype>

namespace pw {

const XmlNode* XmlNode::child(const std::string& tag) const {
  for (const XmlNode& c : children)
    if (c.name == tag) return &c;
  return nullptr;
}

namespace {

class Parser {
 public:
  explicit Parser(const std::string& s) : s_(s) {}

  XmlNode document() {
    misc();
    if (p_ >= s_.size()) fail("no XML element");
    XmlNode root = element(0);
    misc();
    if (p_ < s_.size()) fail("text after the closing tag </" + root.name + ">");
    return root;
  }

 private:
  const std::string& s_;
  std::size_t p_ = 0;
  std::size_t counted_ = 0;
  int line_ = 1;

  int line() {
    line_ += static_cast<int>(std::count(s_.begin() + counted_, s_.begin() + p_, '\n'));
    counted_ = p_;
    return line_;
  }
  [[noreturn]] void fail(const std::string& what) {
    p_ = std::min(p_, s_.size());
    throw Error("line " + std::to_string(line()) + ": " + what);
  }
  bool at(const char* t) const { return s_.compare(p_, std::char_traits<char>::length(t), t) == 0; }
  static bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
  static bool nameChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-' || c == ':';
  }
  void spaces() { while (p_ < s_.size() && space(s_[p_])) ++p_; }
  void past(const std::string& end) {
    const std::size_t e = s_.find(end, p_);
    if (e == std::string::npos) fail("'" + end + "' is missing; the file is cut off");
    p_ = e + end.size();
  }
  // Space, comments, <?xml ...?> and <!DOCTYPE ...> outside the root element.
  void misc() {
    for (;;) {
      spaces();
      if (at("<!--")) past("-->");
      else if (at("<?")) past("?>");
      else if (at("<!")) past(">");
      else return;
    }
  }
  std::string name() {
    const std::size_t b = p_;
    while (p_ < s_.size() && nameChar(s_[p_])) ++p_;
    if (p_ == b) fail("a name is expected");
    return s_.substr(b, p_ - b);
  }

  XmlNode element(int depth) {
    if (depth > 16) fail("elements nested too deeply");
    if (p_ >= s_.size() || s_[p_] != '<') fail("'<' is expected");
    XmlNode n;
    n.line = line();
    ++p_;
    n.name = name();
    for (;;) {
      spaces();
      if (p_ >= s_.size()) fail("the file is cut off inside <" + n.name);
      if (at("/>")) { p_ += 2; return n; }
      if (s_[p_] == '>') { ++p_; break; }
      const std::string key = name();
      spaces();
      if (p_ >= s_.size() || s_[p_] != '=') fail("'=' is expected after " + key);
      ++p_;
      spaces();
      if (p_ >= s_.size() || (s_[p_] != '"' && s_[p_] != '\'')) fail("the value of " + key + " is not quoted");
      const char q = s_[p_++];
      const std::size_t e = s_.find(q, p_);
      if (e == std::string::npos) fail("the value of " + key + " has no closing quote");
      if (!n.attributes.emplace(key, s_.substr(p_, e - p_)).second) fail(key + " is given twice");
      p_ = e + 1;
    }
    if (n.name == "PP_INFO") { past("</PP_INFO>"); return n; }
    for (;;) {
      const std::size_t e = s_.find('<', p_);
      if (e == std::string::npos) { p_ = s_.size(); fail("</" + n.name + "> is missing; the file is cut off"); }
      n.text.append(s_, p_, e - p_);
      p_ = e;
      if (at("<!--")) { past("-->"); continue; }
      if (at("</")) {
        p_ += 2;
        const std::string end = name();
        if (end != n.name) fail("</" + end + "> closes <" + n.name + ">");
        spaces();
        if (p_ >= s_.size() || s_[p_] != '>') fail("'>' is expected");
        ++p_;
        return n;
      }
      n.children.push_back(element(depth + 1));
    }
  }
};

}  // namespace

XmlNode parseXml(const std::string& text) { return Parser(text).document(); }

}  // namespace pw
