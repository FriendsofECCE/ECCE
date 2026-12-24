#include "util/ThermoRun.H"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "util/Spawn.H"

using std::string;
using std::vector;

const ThermoValue *ThermoRunResult::find(const string& cli) const
{
  for (size_t i = 0; i < treatments.size(); i++)
    if (treatments[i] == cli) return &values[i];
  return 0;
}

const vector<ThermoTreatmentInfo>& thermoTreatments()
{
  static const vector<ThermoTreatmentInfo> t = {
    {"rrho", "RRHO"},
    {"qrrho-grimme:50", "Grimme qRRHO, \xCF\x89" "0 = 50 cm\xE2\x81\xBB\xC2\xB9"},
    {"qrrho-grimme:100", "Grimme qRRHO, \xCF\x89" "0 = 100 cm\xE2\x81\xBB\xC2\xB9"},
    {"qrrho-grimme:200", "Grimme qRRHO, \xCF\x89" "0 = 200 cm\xE2\x81\xBB\xC2\xB9"},
    {"truhlar", "Truhlar (modes raised to 100 cm\xE2\x81\xBB\xC2\xB9)"},
    {"head-gordon", "Head-Gordon qRRHO (enthalpy and entropy)"}};
  return t;
}

int thermoTreatmentIndex(const string& cli)
{
  const vector<ThermoTreatmentInfo>& t = thermoTreatments();
  for (size_t i = 0; i < t.size(); i++)
    if (cli == t[i].cli) return (int)i;
  return -1;
}

string thermoTreatmentLabel(const string& cli)
{
  const int i = thermoTreatmentIndex(cli);
  return i < 0 ? cli : string(thermoTreatments()[i].label);
}

double thermoHartreeToKJ(double hartree)
{
  return hartree * 4.3597447222071e-18 * 6.02214076e23 / 1000.0;
}

namespace {
Spawn::Result thermo(vector<string> argv)
{
  const char *home = getenv("ECCE_HOME");
  string exe = (home && *home ? string(home) + "/bin/" : string()) + "ecce-thermo";
  Spawn::Options o;
#ifdef _WIN32
  exe += ".exe";
#else
  o.err = Spawn::DISCARD;
#endif
  argv.insert(argv.begin(), exe);
  return Spawn::run(argv, o);
}

// The notes array holds JSON strings; only \" and \\ are unescaped.
vector<string> notesOf(const string& text)
{
  vector<string> out;
  size_t p = text.find("\"notes\"");
  if (p == string::npos) return out;
  p = text.find('[', p);
  const size_t end = text.find(']', p == string::npos ? 0 : p);
  while (p != string::npos && end != string::npos) {
    p = text.find('"', p + 1);
    if (p == string::npos || p > end) break;
    string s;
    for (++p; p < text.size() && text[p] != '"'; p++) {
      if (text[p] == '\\' && p + 1 < text.size()) p++;
      s += text[p];
    }
    out.push_back(s);
  }
  return out;
}

string stringField(const string& text, const char *key)
{
  size_t p = text.find(string("\"") + key + "\": \"");
  if (p == string::npos) return string();
  p += string(key).size() + 5;
  const size_t e = text.find('"', p);
  return e == string::npos ? string() : text.substr(p, e - p);
}
}

ThermoRunResult runThermo(const string& url, double kelvin, bool oneMolar,
                          int sigma, int rotor)
{
  ThermoRunResult r;
  char tbuf[32];
  snprintf(tbuf, sizeof tbuf, "%.4f", kelvin);
  vector<string> argv = {url, "--T", tbuf, "--standard-state", oneMolar ? "1M" : "1atm",
                         "--json"};
  if (sigma > 0) argv.insert(argv.end(), {"--symmetry-number", std::to_string(sigma)});
  if (rotor == 1 || rotor == 2)
    argv.insert(argv.end(), {"--rotor", rotor == 1 ? "linear" : "nonlinear"});
  const Spawn::Result run = thermo(argv);
  const int status = run.status;
  const string& text = run.out;
  if (status != 0 || text.find("\"treatments\"") == string::npos) {
    // ecce-thermo says why in a line "error: ..." (after any partial JSON).
    const size_t e = text.find("error: ");
    if (e == string::npos) r.error = "ecce-thermo could not be run.";
    else {
      r.error = text.substr(e + 7, text.find('\n', e) - e - 7);
    }
    return r;
  }
  r.name = stringField(text, "name");
  r.symmetry = stringField(text, "symmetry");
  const size_t tp = text.find("\"T\": ");
  if (tp != string::npos) r.T = atof(text.c_str() + tp + 5);
  const size_t from = text.find("\"treatments\"");
  for (const ThermoTreatmentInfo& t : thermoTreatments()) {
    const size_t p = text.find(string("\"") + t.cli + "\": {", from);
    ThermoValue v;
    if (p == string::npos ||
        sscanf(text.c_str() + p + string(t.cli).size() + 5,
               "\"H\": %lf, \"S\": %lf, \"G\": %lf", &v.H, &v.S, &v.G) != 3)
      continue;
    const size_t end = text.find('}', p + string(t.cli).size() + 5);
    const string seg = text.substr(p, end == string::npos ? string::npos : end - p);
    auto field = [&seg](const char *key, double *out) {
      const size_t q = seg.find(string("\"") + key + "\": ");
      if (q == string::npos) return false;
      *out = atof(seg.c_str() + q + strlen(key) + 4);
      return true;
    };
    static const char *const part[4] = {"trans", "rot", "vib", "elec"};
    bool all = field("ZPE", &v.zpe) && field("Cv", &v.cv) && field("Cp", &v.cp);
    for (int i = 0; i < 4 && all; i++)
      all = field(("U_" + string(part[i])).c_str(), &v.U[i]) &&
            field(("S_" + string(part[i])).c_str(), &v.Sc[i]) &&
            field(("Cv_" + string(part[i])).c_str(), &v.Cv[i]);
    v.haveContrib = all;
    r.treatments.push_back(t.cli);
    r.values.push_back(v);
  }
  r.notes = notesOf(text.substr(from));
  r.ok = !r.treatments.empty();
  if (!r.ok) r.error = "ecce-thermo gave no values.";
  return r;
}

bool runThermoReactions(const string& file, const string& treatment, string& csv,
                        string& error, double kelvin)
{
  char tbuf[32];
  snprintf(tbuf, sizeof tbuf, "%.4f", kelvin);
  const Spawn::Result run = thermo({"--reactions", file, "--chosen", treatment,
                                    "--format", "csv", "--T", tbuf});
  const int status = run.status;
  csv = run.out;
  if (status != 0 || csv.compare(0, 8, "reaction") != 0) {
    const size_t e = csv.find("error: ");
    error = e == string::npos ? "ecce-thermo could not be run."
                              : csv.substr(e + 7, csv.find('\n', e) - e - 7);
    return false;
  }
  return true;
}

bool thermoGibbs(const vector<string>& urls, const vector<double>& kelvin,
                 const string& treatment, vector<double>& G)
{
  vector<double> out;
  for (size_t i = 0; i < urls.size(); i++) {
    const ThermoRunResult r = runThermo(urls[i], kelvin[i] > 0 ? kelvin[i] : 298.15, false);
    const ThermoValue *v = r.ok ? r.find(treatment) : 0;
    if (!v) return false;
    out.push_back(v->G);
  }
  G = out;
  return !G.empty();
}
