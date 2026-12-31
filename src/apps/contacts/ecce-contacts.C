// ecce-contacts: coordination shells, hydrogen bonds and pattern keys for a
// structure or an ensemble (#693, #708).  The rules are in util/Contacts.

#include "util/Contacts.H"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using std::string;
using std::vector;
using Contacts::Atom;

struct Frame {
  vector<Atom> atoms;
  bool hasEnergy = false, hasRel = false;
  double energy = 0., rel = 0.;
};

static double number(const string& s)
{
  char *end = 0;
  const double v = strtod(s.c_str(), &end);
  if (end == s.c_str() || *end) throw std::runtime_error("not a number: '" + s + "'");
  return v;
}

static string trim(const string& s)
{
  const size_t a = s.find_first_not_of(" \t\r");
  return a == string::npos ? "" : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

static vector<Frame> readXyz(const vector<string>& lines)
{
  static const std::regex both("energy:\\s*(\\S+)\\s+relative:\\s*(\\S+)");
  static const std::regex first("^\\s*(-?\\d+\\.\\d+)");
  vector<Frame> frames;
  for (size_t i = 0; i < lines.size();) {
    if (trim(lines[i]).empty()) { i++; continue; }
    std::istringstream count(lines[i]);
    string word;
    count >> word;
    const double n = number(word);
    if (n < 0 || n != std::floor(n) || n > INT_MAX)
      throw std::runtime_error("not a number of atoms: '" + word + "'");
    const string comment = i + 1 < lines.size() ? lines[i + 1] : "";
    Frame f;
    for (size_t k = i + 2; k < i + 2 + (size_t)n && k < lines.size(); k++) {
      std::istringstream in(lines[k]);
      string el, x, y, z;
      if (!(in >> el >> x >> y >> z))
        throw std::runtime_error("line " + std::to_string(k + 1) + " is not an atom");
      f.atoms.push_back(Atom{Contacts::element(el), number(x), number(y), number(z)});
    }
    std::smatch m;
    if (std::regex_search(comment, m, both)) {
      f.hasEnergy = f.hasRel = true;
      f.energy = number(m[1]);
      f.rel = number(m[2]);
    } else if (std::regex_search(comment, m, first)) {
      f.hasEnergy = true;
      f.energy = number(m[1]);
    }
    frames.push_back(f);
    i += 2 + (size_t)n;
  }
  // Relative energy (kcal/mol) from Eh where the file gave only energies.
  bool any = false;
  double low = 0.;
  for (const Frame& f : frames)
    if (f.hasEnergy && (!any || f.energy < low)) { low = f.energy; any = true; }
  for (Frame& f : frames)
    if (f.hasEnergy && !f.hasRel) {
      f.rel = (f.energy - low) * 627.5095;
      f.hasRel = true;
    }
  return frames;
}

static vector<Frame> readPdb(const vector<string>& lines)
{
  vector<Frame> frames;
  Frame cur;
  auto cut = [](const string& l, size_t a, size_t n)
  { return a < l.size() ? trim(l.substr(a, n)) : string(); };
  for (const string& l : lines) {
    if (l.compare(0, 4, "ATOM") == 0 || l.compare(0, 6, "HETATM") == 0) {
      string el = cut(l, 76, 2);
      if (el.empty()) el = cut(l, 12, 4);
      cur.atoms.push_back(Atom{Contacts::element(el), number(cut(l, 30, 8)),
                               number(cut(l, 38, 8)), number(cut(l, 46, 8))});
    } else if (l.compare(0, 6, "ENDMDL") == 0 && !cur.atoms.empty()) {
      frames.push_back(cur);
      cur = Frame();
    }
  }
  if (!cur.atoms.empty()) frames.push_back(cur);
  return frames;
}

/// A cell of the output: a list of numbers, a string, a number, or nothing.
struct Cell {
  enum Type { NONE, STRING, NUMBER, LIST } type = NONE;
  string s;
  vector<int> list;
  Cell() {}
  Cell(const string& t) : type(STRING), s(t) {}
  Cell(int n) : type(NUMBER), s(std::to_string(n)) {}
  Cell(const vector<int>& l) : type(LIST), list(l) {}
  /// The shortest text that reads back as the same number, with a ".0" on
  /// whole numbers.
  Cell(double v) : type(NUMBER)
  {
    char b[64];
    int digits = 0;
    do snprintf(b, sizeof b, "%.*e", digits, v);
    while (strtod(b, 0) != v && ++digits < 17);
    const int exponent = atoi(strchr(b, 'e') + 1);
    if (exponent < -4 || exponent >= 16) { s = b; return; }
    snprintf(b, sizeof b, "%.*f", std::max(1, digits - exponent), v);
    s = b;
  }
};

typedef vector<vector<Cell>> Rows;

static string jsonString(const string& s)
{
  string out = "\"";
  for (size_t i = 0; i < s.size(); i++) {
    const unsigned char c = (unsigned char)s[i];
    char b[8];
    if (c == '"' || c == '\\') { out += '\\'; out += s[i]; }
    else if (c < 0x20) { snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else if (c >= 0xc0 && c < 0xe0 && i + 1 < s.size()) {
      snprintf(b, sizeof b, "\\u%04x", ((c & 0x1f) << 6) | (s[++i] & 0x3f));
      out += b;
    } else out += s[i];
  }
  return out + "\"";
}

/// Python's json.dumps(rows, indent=1), `depth` levels in.
static string json(const vector<string>& cols, const Rows& rows, int depth = 0)
{
  if (rows.empty()) return "[]";
  const string in(depth + 1, ' ');
  string out = "[\n";
  for (size_t r = 0; r < rows.size(); r++) {
    out += in + "{\n";
    for (size_t c = 0; c < cols.size(); c++) {
      const Cell& v = rows[r][c];
      out += in + " " + jsonString(cols[c]) + ": ";
      if (v.type == Cell::NONE) out += "null";
      else if (v.type == Cell::STRING) out += jsonString(v.s);
      else if (v.type == Cell::NUMBER) out += v.s;
      else {
        out += "[\n";
        for (size_t k = 0; k < v.list.size(); k++)
          out += in + "  " + std::to_string(v.list[k]) +
                 (k + 1 < v.list.size() ? ",\n" : "\n");
        out += in + " ]";
      }
      out += c + 1 < cols.size() ? ",\n" : "\n";
    }
    out += in + (r + 1 < rows.size() ? "},\n" : "}\n");
  }
  return out + string(depth, ' ') + "]";
}

static string format(const vector<string>& cols, const Rows& rows, const string& fmt)
{
  if (fmt == "json") return json(cols, rows);
  const bool csv = fmt == "csv";
  string out;
  for (size_t c = 0; c < cols.size(); c++) out += (c ? (csv ? "," : "\t") : "") + cols[c];
  for (const vector<Cell>& row : rows) {
    out += '\n';
    for (size_t c = 0; c < row.size(); c++) {
      string s = row[c].s;
      for (size_t k = 0; k < row[c].list.size(); k++)
        s += (k ? (csv ? " " : ",") : "") + std::to_string(row[c].list[k]);
      if (c) out += csv ? ',' : '\t';
      out += csv ? Contacts::csvField(s) : s;
    }
  }
  return out;
}

static void ensemble(const vector<Frame>& frames, const string& fmt, bool hb, bool group,
                     const Contacts::HBondOptions& opt)
{
  vector<string> keys;
  vector<double> rel;
  vector<bool> has;
  for (const Frame& f : frames) {
    keys.push_back(Contacts::patternKey(f.atoms, hb, opt));
    has.push_back(f.hasRel);
    char b[64];
    snprintf(b, sizeof b, "%.3f", f.rel);
    rel.push_back(strtod(b, 0));
  }
  Rows rows;
  if (!group) {
    for (size_t i = 0; i < frames.size(); i++)
      rows.push_back({Cell((int)i + 1),
                      frames[i].hasEnergy ? Cell(frames[i].energy) : Cell(),
                      frames[i].hasRel ? Cell(rel[i]) : Cell(), Cell(keys[i])});
    std::cout << format({"index", "energy_Eh", "relative_kcal", "pattern"}, rows, fmt)
              << "\n";
    return;
  }
  for (const Contacts::Group& g : Contacts::group(keys, rel, has)) {
    vector<int> members;
    for (int m : g.members) members.push_back(m + 1);
    rows.push_back({Cell(g.pattern), Cell((int)members.size()), Cell(g.lowest + 1),
                    has[g.lowest] ? Cell(rel[g.lowest]) : Cell(), Cell(members)});
  }
  std::cout << format({"pattern", "count", "representative", "relative_kcal", "members"},
                      rows, fmt) << "\n";
}

static void single(const vector<Atom>& atoms, const string& fmt, bool hb, double extra,
                   const Contacts::HBondOptions& opt)
{
  const vector<string> cols = {"ion", "ligand", "denticity", "donor", "distance", "pattern"};
  Rows rows, bonds;
  for (const Contacts::Shell& s : Contacts::shells(atoms, extra)) {
    const string key = Contacts::shellKey(atoms, s);
    for (const Contacts::Ligand& l : s.ligands)
      for (const Contacts::Donor& d : l.donors)
        rows.push_back({Cell(Contacts::label(atoms, s.ion)), Cell(l.formula),
                        Cell((int)l.donors.size()), Cell(Contacts::label(atoms, d.index)),
                        Cell(d.distance), Cell(key)});
  }
  const vector<string> hcols = {"donor", "h", "acceptor", "dist_HA", "dist_DA", "angle_HDA"};
  if (hb)
    for (const Contacts::HBond& b : Contacts::hbonds(atoms, opt)) {
      // The JSON has atom indices from 0, the tables have labels.
      const bool js = fmt == "json";
      auto who = [&](int i) { return js ? Cell(i) : Cell(Contacts::label(atoms, i)); };
      bonds.push_back({who(b.donor), who(b.h), who(b.acceptor), Cell(b.distHA),
                       Cell(b.distDA), Cell(b.angle)});
    }
  if (fmt == "json") {
    std::cout << "{\n \"shells\": " << json(cols, rows, 1) << ",\n \"pattern\": "
              << jsonString(Contacts::patternKey(atoms));
    if (hb) std::cout << ",\n \"hbonds\": " << json(hcols, bonds, 1);
    std::cout << "\n}\n";
    return;
  }
  std::cout << format(cols, rows, fmt) << "\n";
  if (hb) std::cout << "\n" << format(hcols, bonds, fmt) << "\n";
}

static const char *kUsage =
  "usage: ecce-contacts [-h] [--format {text,csv,json}] [--hbonds] [--group]\n"
  "                     [--cutoff-extra CUTOFF_EXTRA] [--hbond-distance A]\n"
  "                     [--hbond-angle DEG]\n"
  "                     file\n";

static int refuse(const string& why)
{
  std::cerr << kUsage << "ecce-contacts: error: " << why << "\n";
  return 2;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  const vector<string> known = {"--format", "--hbonds", "--group", "--cutoff-extra",
                                "--hbond-distance", "--hbond-angle", "--help"};
  string file, fmt = "text";
  bool hb = false, group = false, onlyFiles = false;
  double extra = 0.;
  Contacts::HBondOptions opt;
  for (int i = 1; i < argc; i++) {
    string a = argv[i], value;
    if (a == "--" && !onlyFiles) { onlyFiles = true; continue; }
    if (onlyFiles || a.size() < 2 || a[0] != '-') {
      if (!file.empty()) return refuse("unrecognized arguments: " + a);
      file = a;
      continue;
    }
    if (a == "-h") a = "--help";
    const size_t eq = a.find('=');
    const bool given = eq != string::npos;
    if (given) { value = a.substr(eq + 1); a.resize(eq); }
    // A unique beginning is enough, as it always was.
    vector<string> hits;
    if (a.size() > 2)
      for (const string& k : known) if (k.compare(0, a.size(), a) == 0) hits.push_back(k);
    if (hits.size() != 1) return refuse("unrecognized arguments: " + string(argv[i]));
    a = hits[0];
    if (a == "--help") {
      std::cout << kUsage <<
        "\nCoordination shells, hydrogen bonds and pattern keys for a structure or an\n"
        "ensemble (xyz or pdb).\n\n"
        "  --format              text (default), csv or json\n"
        "  --hbonds              list hydrogen bonds; in an ensemble add them to the key\n"
        "  --group               ensemble: one representative per pattern with its count\n"
        "  --cutoff-extra        Angstrom added to the ion-donor cutoff\n"
        "  --hbond-distance      largest donor-acceptor distance of a hydrogen bond (A,\n"
        "                        default 3.5)\n"
        "  --hbond-angle         largest angle H-D...A of a hydrogen bond (degrees,\n"
        "                        default 30)\n";
      return 0;
    }
    if (a == "--hbonds" || a == "--group") {
      if (given) return refuse("argument " + a + ": ignored explicit argument '" + value + "'");
      (a == "--group" ? group : hb) = true;
      continue;
    }
    if (!given) {
      if (++i >= argc) return refuse("argument " + a + ": expected one argument");
      value = argv[i];
    }
    if (a == "--format") {
      if (value != "text" && value != "csv" && value != "json")
        return refuse("argument --format: invalid choice: '" + value +
                      "' (choose from text, csv, json)");
      fmt = value;
    } else {
      double v;
      try { v = number(value); }
      catch (const std::exception&) {
        return refuse("argument " + a + ": invalid float value: '" + value + "'");
      }
      if (a == "--cutoff-extra") extra = v;
      else if (a == "--hbond-distance") opt.maxDistance = v;
      else opt.maxAngle = v;
    }
  }
  if (file.empty()) return refuse("the following arguments are required: file");

  std::ifstream in(file, std::ios::binary);
  if (!in) {
    std::cerr << "ecce-contacts: cannot read " << file << "\n";
    return 1;
  }
  vector<string> lines;
  for (string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    lines.push_back(l);
  }
  string end = file.size() > 4 ? file.substr(file.size() - 4) : "";
  for (char& c : end) c = (char)tolower((unsigned char)c);
  try {
    const vector<Frame> frames = end == ".pdb" ? readPdb(lines) : readXyz(lines);
    if (frames.empty()) {
      std::cerr << "no structure in " << file << "\n";
      return 1;
    }
    if (frames.size() > 1 || group) ensemble(frames, fmt, hb, group, opt);
    else single(frames[0].atoms, fmt, hb, extra, opt);
  } catch (const std::exception& e) {
    std::cerr << "ecce-contacts: " << file << ": " << e.what() << "\n";
    return 1;
  }
  return 0;
}
