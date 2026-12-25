/**
* @file
*
*
*/
#ifndef JCODE_HH
#define JCODE_HH



#include <map>
#include <set>
#include <vector>
#include <string>
  using std::vector;
  using std::set;
  using std::string;
  using std::multimap;
  using std::map;

#include <xercesc/dom/DOMDocument.hpp>
  using namespace xercesc;

#include "util/CompareOps.H"

#include "tdat/TTheory.H"
#include "tdat/TRunType.H"
#include "tdat/TGBSAngFunc.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/GeomConstraintUse.H"

#include "dsm/TGaussianBasisSet.H"


class TypedFile;
class TTheory;
class TRunType;
class SummaryIterator;

struct lttheory {
  bool operator()(const TTheory& t1, const TTheory& t2) const {
    if (t1.category() == t2.category())
      return (t1.name() <= t2.name());
    else
      return (t1.category() < t2.category());
  }
};





/**
 * Interface to Applications Descriptor data.
 * Application descriptor files (formerly known as cap or CodeCap files
 * are now structured XMLi (.edml files).  There is currently no DTD.
 * To keep the interface as much the same as possible, the get_<type>
 * methods still work as long under the important assumption that the
 * first element of the specified name will be returned.
 * For more structured data, there are convenience methods or you can
 * ask for the Element by path.
 */
class JCode 
{

  public:

  ~JCode(void);

  int operator==(const JCode& code) const;

  // Get name of code
  string                     name(void) const;

  /// The code pack to install when this code's .edml is missing and only the
  /// read-side stand-in was found (#475); "" for a code that is there.
  string missingPack(void) const;
  /// The sentence the editor, Launch and the Organizer show for that case.
  string missingPackMessage(void) const;

  // Use these for getting basisset rules.  They are here for
  // compatability and return the first match (XML document order) for
  // the specified key
  bool exists(const string& key) const;
  bool get_bool(const string& key, bool& value) const;

  /// What the code does with the Builder's constraints.
  GeomConstraintUse constraintUse() const;
  bool get_int(const string& key, int& value) const;
  bool get_float(const string& key, float& value) const;
  bool get_string(const string& key, string& value) const;
  bool get_string_list(const string& key,
                       vector<string>& value) const;
  bool get_float_list(const string& key,
                      vector<float>& value) const;
  bool get_bool_list(const string& key,
                     vector<bool>& value) const;
  bool get_int_list(const string& key,
                    vector<int>& value) const;


  string getCodeName() const;
  string parseDescriptor() const;
  string parseScript(const string& key) const;
  // Batch=yes in the .desc: the script takes several blocks in one input.
  bool parseBatch(const string& key) const;
  // Replace=yes: a File= block, or a followed file read from its start, takes
  // the place of the steps stored so far instead of adding to them.
  bool parseReplace(const string& key) const;
  string launchPPScript() const;
  // The check of the input that runs on the compute machine before the
  // submission, and the script that reads its output here; "" for none.
  string remoteCheckScript() const;
  string remoteCheckReader() const;
  string getScript(const string& what) const;


  vector<TTheory>  *theories() const;
  vector<TRunType> *runTypes(const TTheory* theory=0) const;
  // The programs of the Details dialogs, each a list for Spawn: program and
  // script, to which the editor adds the dialog's arguments.
  bool getTheoryRunTypeEditorNames(vector<string>& theory,
                                   vector<string>& runtype) const;
  bool getIrreducibleFragmentSupported(void) const;
  bool getBasisSetQuickListSupported(void) const;

  /// An attribute of the <Editor> element, "" when absent.
  string getEditorAttribute(const string& name) const;
  /// Basis sets the Calculation Editor offers in its quick-pick menu, from
  /// the Editor attribute basisSetPicks (comma separated); empty = the
  /// editor's built-in list.
  vector<string> getBasisSetPicks(void) const;
  /// Editor attribute basisSetDefault: the basis a new calculation starts with.
  string getBasisSetDefault(void) const;
  /// Editor attribute basisSetToolHidden="true": the code is not used with
  /// the Basis Set Tool, only with the quick picks.
  bool getBasisSetToolHidden(void) const;
  /// Element SupportsMODiagram; true unless the code says false.
  bool supportsMODiagram(void) const;
  /// Element SupportsDummyAtoms; true unless the code says false.
  bool supportsDummyAtoms(void) const;

  /// Element SupportsBeads: the code takes a structure made of beads (#1202);
  /// false unless the code says true.
  bool supportsBeads(void) const;
  /// Element SupportsThreadsPerProcess: a job may run OpenMP threads in each
  /// MPI process (#806); false unless the code says true.
  bool supportsThreadsPerProcess(void) const;
  /// Element Periodic; false unless the code says true (crystal codes).
  bool isPeriodic(void) const;
  bool usesChargeAndSpin(void) const;
  bool usesSymmetry(void) const;
  /// False when no theory of the code needs a basis set (semi-empirical,
  /// plane-wave and Quickstep codes), so basis set displays can be dropped.
  bool usesBasisSet() const;
  bool theoryNeedsBasis(const TTheory& theory) const;
  bool theoryCategoryNeedsBasis(const string& theorycat) const;

  SummaryIterator *getSummaryIterator(const string& kind) const;

  /**
   * Input/Output Code Application Data Files
   * These are the raw data files produced/consumed 
   * by/for a particular code.
   */
  enum CodeFileType
  {
    INPUT,
    PRIMARY_INPUT,
    AUXILIARY_INPUT,
    OUTPUT,
    PRIMARY_OUTPUT,
    PARSE_OUTPUT,
    AUXILIARY_OUTPUT,
    PROPERTY_OUTPUT,
    FRAGMENT_OUTPUT,
    RESTART_OUTPUT,
    TOPOLOGY_OUTPUT,
    ESP_OUTPUT,
    MD_PROPERTIES_OUTPUT,
    MD_OUTPUT
  };
  vector<TypedFile> getCodeFiles(JCode::CodeFileType type) const;
  TypedFile getCodeFile(JCode::CodeFileType type) const;
  static string codeFileTypeToStr(JCode::CodeFileType type);
  string getParseVerifyPattern() const;
  map<string, string> getSuffixMapping() const;


  // functions for MO computation
  TGBSAngFunc *getAngFunc(TGaussianBasisSet::CoordinateSystem type) const;


  // Geometry constraint rules
  GeomConstraintRules *getGeomConstraintRules() const;


  protected:

  JCode(const string& name);
  string getValue(const string& key) const;

  private:
  string parseEntry(const string& key, const string& what) const;
  void cacheTheories();

  
  vector<TTheory>                             *p_theories; // preserve order
  map<TTheory,vector<TRunType>,lttheory>      *p_theoryRuntypes;
  string                                       p_name;
  string                                       p_missingPack;
  DOMDocument                                 *p_doc;

  friend class CodeFactory;

};

#endif // JCODE_HH
