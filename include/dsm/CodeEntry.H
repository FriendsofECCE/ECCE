#ifndef CODEENTRY_HH
#define CODEENTRY_HH
/////////////////////////////////////////////////////////////////////////////
// Class: CodeEntry
//
// What ECCE's lists say about a code (#475), from the <CodeEntry> element of
// its <ResourceType>, so that ECCE needs no code names for it:
//   <CodeEntry label="Gaussian 16" short="G16" colour="#b35c00" state="core"
//              text="Molecular quantum chemistry."/>
// Every attribute may be left out.  Where the code stands is its ListPlace.
// Header only and free of XML and wx, so a test can compile the rule alone.
/////////////////////////////////////////////////////////////////////////////
#include <cstdlib>
#include <string>

struct CodeEntry
{
  std::string code;      // the applicationType
  std::string typeName;  // name of the <ResourceType>
  bool given = false;    // the element is there

  std::string label;     // Preferences > Codes; the code's name
  std::string shortLabel;  // workflow buttons, step names and recipe files
  std::string title;     // editor and Register Machines; the code's name
  std::string text;      // one line on what the code does
  bool experimental = false;
  // The code stores an MD trajectory (GEOMTRACE and LATTICEVEC frames): a
  // workflow step may take its last frame, or a cluster round an atom.
  bool mdTrajectory = false;
  unsigned char r = 0x86, g = 0x8e, b = 0x96;  // a step without a colour

  // Not empty: why the code has no workflow button or no row in Preferences.
  std::string noWorkflow;
  std::string noPreferences;

  // attribute(name) is the element's value, "" for none.
  template <class F>
  static CodeEntry read(const std::string& code, const std::string& typeName,
                        bool given, F attribute)
  {
    auto text = [&](const char *name, const std::string& otherwise) {
      const std::string v = given ? std::string(attribute(name)) : std::string();
      return v.empty() ? otherwise : v;
    };
    CodeEntry e;
    e.code = code;
    e.typeName = typeName;
    e.given = given;
    e.label = text("label", code);
    e.shortLabel = text("short", code);
    e.title = text("title", code);
    e.text = text("text", "");
    e.experimental = text("state", "") == "experimental";
    e.mdTrajectory = text("mdTrajectory", "") == "true";
    e.noWorkflow = text("noWorkflow", "");
    e.noPreferences = text("noPreferences", "");
    const std::string c = text("colour", "");
    if (c.size() == 7 && c[0] == '#' &&
        c.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) {
      const long rgb = std::strtol(c.c_str() + 1, 0, 16);
      e.r = (rgb >> 16) & 0xff;
      e.g = (rgb >> 8) & 0xff;
      e.b = rgb & 0xff;
    }
    return e;
  }

  // Only a calculation, or a single run made from files, is a workflow
  // step; an MD study is a session.
  bool workflowStep(const std::string& contentType) const
  {
    return (contentType == "ecceCalculation" || contentType == "ecceMdRun") &&
           noWorkflow.empty();
  }

  bool preferencesRow(const std::string& contentType) const
  {
    return (given || contentType == "ecceCalculation") && noPreferences.empty();
  }
};

#endif
