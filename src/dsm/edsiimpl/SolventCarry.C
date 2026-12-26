// SPDX-License-Identifier: ECL-2.0
#include "dsm/SolventCarry.H"

#include <strings.h>

#include "tdat/GUIValues.H"

using std::string;
using std::vector;

namespace SolventCarry {
namespace {
// Names from the code editors' solvent lists; an empty entry is not in the
// list.  ECCE-QM and ECCE-SE share the solvents of src/qm/cavity.cpp.
struct Row { const char *name, *xtb, *orca, *g16, *ecce; };
const Row rows[] = {
  {"water", "water", "water", "Water", "Water"},
  {"methanol", "methanol", "methanol", "Methanol", "Methanol"},
  {"ethanol", "", "ethanol", "Ethanol", "Ethanol"},
  {"acetonitrile", "acetonitrile", "acetonitrile", "Acetonitrile", "Acetonitrile"},
  {"DMSO", "dmso", "DMSO", "Dimethylsulfoxide", "DMSO"},
  {"chloroform", "chcl3", "chloroform", "Chloroform", "Chloroform"},
  {"toluene", "toluene", "toluene", "Toluene", "Toluene"},
  {"hexane", "hexane", "hexane", "", "Hexane"},
  {"acetone", "acetone", "acetone", "Acetone", ""},
  {"benzene", "benzene", "benzene", "Benzene", ""},
  {"dichloromethane", "ch2cl2", "CH2Cl2", "Dichloromethane", ""},
  {"THF", "thf", "THF", "Tetrahydrofuran", ""},
  {"DMF", "dmf", "DMF", "n,n-dimethylformamide", ""},
  {"nitromethane", "nitromethane", "nitromethane", "Nitromethane", ""},
  {"octanol", "octanol", "octanol", "n-Octanol", ""}
};

enum Kind { NONE, XTB, ORCA, G16, QM, SE };

bool same(const string& a, const char *b) { return strcasecmp(a.c_str(), b) == 0; }

Kind kindOf(const string& code)
{
  if (same(code, "CREST") || same(code, "xTB")) return XTB;
  if (same(code, "ORCA")) return ORCA;
  if (same(code, "G16") || same(code, "Gaussian-16")) return G16;
  if (same(code, "ECCE-QM")) return QM;
  if (same(code, "ECCE-SE")) return SE;
  return NONE;
}

const char *spelled(const Row& r, Kind k)
{
  switch (k) {
    case XTB: return r.xtb;
    case ORCA: return r.orca;
    case G16: return r.g16;
    case QM: case SE: return r.ecce;
    default: return "";
  }
}

string prefix(Kind k) { return k == QM ? "ES.Theory.ECCEQM." : "ES.Theory.ECCESE."; }

string valueOf(const GUIValues& g, const string& key)
{
  GUIValue *v = g.get(key);
  return v ? v->getValueAsString() : string();
}

void put(GUIValues& g, const string& key, const string& value, const char *type)
{
  GUIValue *v = g.get(key);
  if (!v) {
    v = new GUIValue();
    v->m_key = key;
    v->m_sensitive = true;
    v->m_write = true;
    g.set(key, v);
  }
  v->m_type = type;    // The editor restores a check box by its type.
  v->setValue(value);
}

string carryTo(const string& fromCode, const GUIValues& from,
               const string& toCode, GUIValues *to)
{
  const Choice had = read(fromCode, from);
  if (had.model.empty() || had.model == "None") return "";
  const Kind k = kindOf(toCode);
  const string what = had.epsilon.empty() ? "solvent " + had.name
                                          : "solvent of dielectric constant " + had.epsilon;
  if (k == NONE)
    return "The " + what + " is not taken over: choose it in the Calculation Editor.";
  if (!had.epsilon.empty()) {
    if (k != QM && k != SE)
      return "The " + what + " is not taken over to " + toCode +
             ": the new calculation is in the gas phase until a solvent is chosen "
             "in the Calculation Editor.";
    if (to) {
      put(*to, prefix(k) + "Solvent", "Custom", "menu_input");
      put(*to, prefix(k) + "Epsilon", had.epsilon, "float_input");
    }
  } else {
    if (nameIn(toCode, had.name).empty())
      return toCode + " does not have the " + what +
             ": the new calculation is in the gas phase until a solvent is chosen "
             "in the Calculation Editor.";
    if (to)
      for (const auto& kv : settings(toCode, had.name))
        put(*to, kv.first, kv.second,
            kv.first.find(".Use") != string::npos ? "toggle_input" : "menu_input");
  }
  return "The " + what + " is taken over (" + model(toCode) + ").";
}
}


vector<string> names()
{
  vector<string> out;
  for (const Row& r : rows) out.push_back(r.name);
  return out;
}


string nameIn(const string& code, const string& shared)
{
  for (const Row& r : rows) if (shared == r.name) return spelled(r, kindOf(code));
  return "";
}


string model(const string& code)
{
  switch (kindOf(code)) {
    case XTB: return "ALPB";
    case G16: return "PCM";
    case ORCA: case QM: case SE: return "CPCM";
    default: return "";
  }
}


vector<std::pair<string, string> > settings(const string& code, const string& shared)
{
  const bool gas = shared == "none";
  const string name = nameIn(code, shared);
  if (!gas && name.empty()) return {};
  const Kind k = kindOf(code);
  switch (k) {
    case XTB:
      return {{"ES.Theory.Solvent.Model", gas ? "None" : "ALPB"},
              {"ES.Theory.Solvent.Name", gas ? "water" : name}};
    case ORCA:
      return {{"ES.Theory.SCF.UseSolvation", gas ? "0" : "1"},
              {"ES.Theory.SCF.SolvationModel", "CPCM"},
              {"ES.Theory.SCF.Solvent", gas ? "water" : name}};
    case G16:
      return {{"ES.Theory.SCF.UseSCRF", gas ? "0" : "1"},
              {"ES.Theory.SCF.SCRF", "PCM"},
              {"ES.Theory.SCF.Solvent", gas ? "Water" : name}};
    case QM: case SE:
      return {{prefix(k) + "Solvent", gas ? "None" : name}};
    default:
      return {};
  }
}


Choice read(const string& code, const GUIValues& g)
{
  Choice c;
  const Kind k = kindOf(code);
  string said, epsilonKey;
  switch (k) {
    case NONE:
      return c;
    case XTB:
      c.model = valueOf(g, "ES.Theory.Solvent.Model");
      said = valueOf(g, "ES.Theory.Solvent.Name");
      break;
    case ORCA:
      if (valueOf(g, "ES.Theory.SCF.UseSolvation") == "1") {
        c.model = valueOf(g, "ES.Theory.SCF.SolvationModel");
        if (c.model.empty()) c.model = "CPCM";
      }
      said = valueOf(g, "ES.Theory.SCF.Solvent");
      epsilonKey = "ES.Theory.SCF.Dielectric";
      break;
    case G16:
      if (valueOf(g, "ES.Theory.SCF.UseSCRF") == "1") {
        c.model = valueOf(g, "ES.Theory.SCF.SCRF");
        if (c.model.empty()) c.model = "PCM";
      }
      said = valueOf(g, "ES.Theory.SCF.Solvent");
      epsilonKey = "ES.Theory.SCF.Dielectric";
      break;
    case QM: case SE:
      said = valueOf(g, prefix(k) + "Solvent");
      if (!said.empty() && !same(said, "None")) c.model = "CPCM";
      epsilonKey = prefix(k) + "Epsilon";
      break;
  }
  if (c.model.empty()) c.model = "None";
  if (c.model == "None") return c;
  // An untouched list is not stored: each of them starts with water.
  if (said.empty()) said = "water";
  if (same(said, "Custom")) {
    c.epsilon = valueOf(g, epsilonKey);
    if (c.epsilon.empty()) c.epsilon = k == ORCA ? "30" : "78.4";
    c.name = "Custom";
    return c;
  }
  c.name = said;
  for (const Row& r : rows)
    if (*spelled(r, k) && same(said, spelled(r, k))) c.name = r.name;
  return c;
}


string carry(const string& fromCode, const GUIValues& from,
             const string& toCode, GUIValues& to)
{
  return carryTo(fromCode, from, toCode, &to);
}


string note(const string& fromCode, const GUIValues& from, const string& toCode)
{
  return carryTo(fromCode, from, toCode, 0);
}
}
