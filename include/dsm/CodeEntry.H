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
#include <cctype>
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
  // Heading of the code's group in Preferences > Codes, from the type's
  // <Category> element (a retired pack gets "Older versions"); "" for none.
  std::string category;
  bool experimental = false;
  // The code stores an MD trajectory (GEOMTRACE and LATTICEVEC frames): a
  // workflow step may take its last frame, or a cluster round an atom.
  bool mdTrajectory = false;
  // The code has a run type that refines a stored conformer ensemble
  // (Follow-up Calculations > Refine Ensemble).
  bool refinesEnsemble = false;
  // A command line for a quick geometry optimisation of one molecule, with
  // the words {xyz} {out} {charge} {uhf} (the Builder's Refine button);
  // empty: the code offers none.  The program's first word is a name in
  // $ECCE_HOME/bin.  Elements above quickOptimiserMaxZ (0: no limit) have no
  // parameters in it.
  std::string quickOptimiser;
  std::string quickOptimiserName;
  int quickOptimiserMaxZ = 0;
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
    e.refinesEnsemble = text("refinesEnsemble", "") == "true";
    e.quickOptimiser = text("quickOptimiser", "");
    e.quickOptimiserName = text("quickOptimiserName", "");
    e.quickOptimiserMaxZ = std::atoi(text("quickOptimiserMaxZ", "0").c_str());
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

  // Preferences > Codes: ECCE's own groups in this order, then a category
  // only a pack brings, then retired codes, then codes without a category.
  static int categoryRank(const std::string& c)
  {
    static const char *const own[] = {
      "Molecular quantum chemistry", "Semi-empirical and tight binding",
      "Periodic (solids and surfaces)", "Molecular dynamics",
      "Machine-learned potentials", "Conformer search", "Docking"};
    const int n = sizeof(own) / sizeof(own[0]);
    for (int i = 0; i < n; ++i)
      if (c == own[i]) return i;
    if (c == "Older versions") return n + 1;
    return c.empty() ? n + 2 : n;
  }
  std::string heading() const { return category.empty() ? "Other" : category; }
  // Grouped as above, alphabetical by the shown name within a group.
  static bool preferencesBefore(const CodeEntry& a, const CodeEntry& b)
  {
    const int ra = categoryRank(a.category), rb = categoryRank(b.category);
    if (ra != rb) return ra < rb;
    if (a.category != b.category) return a.category < b.category;
    auto lower = [](const std::string& s) {
      std::string t(s);
      for (char& c : t) c = (char)std::tolower((unsigned char)c);
      return t;
    };
    const std::string la = lower(a.label), lb = lower(b.label);
    return la != lb ? la < lb : a.code < b.code;
  }
  bool preferencesRow(const std::string& contentType) const
  {
    return (given || contentType == "ecceCalculation") && noPreferences.empty();
  }
};

#endif
