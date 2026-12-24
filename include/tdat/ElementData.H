// Per-element reference data for the Periodic Table window (#988), read from
// data/client/config/ElementData. No wx here, so the window, the Builder
// script and the tests all print the same text.
#ifndef ELEMENTDATA_HH
#define ELEMENTDATA_HH

#include <string>
#include <utility>
#include <vector>

struct IsotopeRecord {
  int a;                         // mass number
  double mass, percent;          // u; natural abundance in %
};

struct ElementRecord {
  int z;
  std::string symbol, name, config;
  std::string massText;          // "55.845" or "[262.11]" (mass number: no standard weight)
  double mass;
  int group, period;             // group 0 = f-block (La-Yb, Ac-No)
  std::vector<int> oxidation;
  double en, ie1, ea;            // Pauling, eV, eV; negative = not available
  double covalent, vdw;          // angstrom; negative = not available
  double ionic;                  // angstrom, six-coordinate
  int ionicCharge;
  std::vector<std::pair<std::string, std::string> > couples;  // half-reaction, E in V
  std::vector<IsotopeRecord> isotopes;   // those found in nature, by mass number
};

class ElementData {
public:
  // path empty: the installed data file.
  explicit ElementData(const std::string& path = "");
  bool loaded() const { return !p_rec.empty(); }
  int count() const { return (int)p_rec.size(); }
  const ElementRecord* get(int z) const;   // 0 if none
  // The text area's content: one "Label: value unit" line per kind of data,
  // a dash where a value is missing.
  std::string describe(int z) const;
  // "[Ar] 3d5 4s1" with superscript digits.
  static std::string prettyConfig(const std::string& config);
private:
  std::vector<ElementRecord> p_rec;       // index z-1
};

#endif
