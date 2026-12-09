#include "tdat/MmcifIO.H"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using std::istream;
using std::ostream;
using std::string;
using std::vector;

namespace {

// A CIF value is a bare word, a quoted string (an atom name may be C1' or
// "N1'"), or a semicolon text block.  Only the first two occur in _atom_site,
// but a stray text block must not be read as several values.
void tokenize(const string& line, vector<string>& out)
{
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
    if (i >= line.size()) break;
    if (line[i] == '#') break;
    if (line[i] == '\'' || line[i] == '"') {
      const char q = line[i++];
      string v;
      // A quote ends the value only when a blank follows it, so O5' and
      // 5'-end survive inside a quoted value.
      while (i < line.size() &&
             !(line[i] == q && (i + 1 == line.size() || line[i + 1] == ' ' ||
                                line[i + 1] == '\t')))
        v += line[i++];
      if (i < line.size()) i++;
      out.push_back(v);
    } else {
      string v;
      while (i < line.size() && line[i] != ' ' && line[i] != '\t') v += line[i++];
      out.push_back(v);
    }
  }
}

// "." and "?" are CIF's "not applicable" and "unknown": both are blank here.
bool isBlank(const string& v) { return v.empty() || v == "." || v == "?"; }

string value(const vector<string>& row, int col)
{
  if (col < 0 || col >= (int)row.size()) return "";
  return isBlank(row[col]) ? string() : row[col];
}

double number(const string& v, double dflt)
{
  if (v.empty()) return dflt;
  char *end = 0;
  const double d = strtod(v.c_str(), &end);
  return end == v.c_str() ? dflt : d;
}

void place(string& rec, size_t col, const string& text)   // col is 1-based
{
  if (rec.size() < col - 1 + text.size()) rec.resize(col - 1 + text.size(), ' ');
  for (size_t i = 0; i < text.size(); i++) rec[col - 1 + i] = text[i];
}

string right(const string& s, size_t w)
{
  if (s.size() >= w) return s.substr(s.size() - w);
  return string(w - s.size(), ' ') + s;
}

string fixed(double v, int w, int prec)
{
  char buf[64];
  snprintf(buf, sizeof buf, "%*.*f", w, prec, v);
  return buf;
}

// A TER record carries a serial of its own, as it does in the entry's own PDB
// file, so that the atoms after it keep the entry's numbering.
void writeTer(ostream& out, string& ter, int& serial)
{
  if (ter.empty()) return;
  if (ter.size() < 11) ter.resize(11, ' ');
  const string s = right(std::to_string(++serial % 100000), 5);
  for (size_t i = 0; i < 5; i++) ter[6 + i] = s[i];
  out << ter << "\n";
  ter.clear();
}

struct Columns
{
  std::map<string, int> index;
  int of(const char *name) const
  {
    std::map<string, int>::const_iterator i = index.find(name);
    return i == index.end() ? -1 : i->second;
  }
  // The auth_* names are what the published entry uses and what a user reads
  // off the structure; label_* is the internal numbering.
  int either(const char *auth, const char *label) const
  {
    const int a = of(auth);
    return a >= 0 ? a : of(label);
  }
};

}

bool MmcifIO::isMmcif(istream& in)
{
  const std::streampos start = in.tellg();
  in.clear();
  in.seekg(0);
  string line;
  bool found = false;
  while (!found && std::getline(in, line))
    if (line.compare(0, 11, "_atom_site.") == 0) found = true;
  in.clear();
  in.seekg(start == std::streampos(-1) ? std::streampos(0) : start);
  return found;
}

bool MmcifIO::toPdb(istream& in, ostream& out, string& err)
{
  err.clear();
  in.clear();
  in.seekg(0);

  Columns cols;
  string line;
  bool inLoop = false;
  vector< vector<string> > rows;
  vector<string> row;
  size_t ncol = 0;
  long badRow = 0, lineNo = 0;

  // A CIF loop is a stream of values, not a table of lines: blank lines and
  // comments may sit inside it and one row may be wrapped over several lines.
  // Values are therefore collected until a row is full, and the loop ends only
  // at a real CIF construct -- at a row boundary, since a bare word like
  // "loop_" could otherwise be an atom name.
  while (std::getline(in, line)) {
    lineNo++;
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    vector<string> t;
    tokenize(line, t);
    const bool tag = line.compare(0, 11, "_atom_site.") == 0;
    if (!inLoop) {
      if (!tag) continue;
      inLoop = true;
    }
    if (tag && row.empty()) {
      if (!rows.empty()) break;            // a second _atom_site loop; one is read
      if (!t.empty()) cols.index[t[0].substr(11)] = (int)cols.index.size();
      ncol = cols.index.size();
      continue;
    }
    if (t.empty()) continue;               // blank line, or a comment line
    if (row.empty() && ncol > 0 &&
        (t[0][0] == '_' || t[0] == "loop_" || t[0] == "stop_" ||
         t[0].compare(0, 5, "data_") == 0 || t[0].compare(0, 5, "save_") == 0))
      break;                               // the loop ends at the next block
    if (ncol == 0) continue;
    // A semicolon in the first column opens a value that runs to the next line
    // holding a semicolon alone.  Unheard of in _atom_site, but one would
    // otherwise be read as several values and shift every row after it.
    if (line[0] == ';') {
      string text = line.substr(1);
      while (std::getline(in, line)) {
        lineNo++;
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (!line.empty() && line[0] == ';') break;
        text += "\n" + line;
      }
      t.assign(1, text);
    }
    for (size_t i = 0; i < t.size(); i++) {
      row.push_back(t[i]);
      if (row.size() == ncol) { rows.push_back(row); row.clear(); }
    }
  }
  // A part of a row left over means the file holds fewer values than its
  // columns promise; atoms would go missing without a word.
  if (!row.empty()) badRow = lineNo;

  if (badRow != 0) {
    err = "line " + std::to_string(badRow) + " of the PDBx/mmCIF file does not "
          "hold one value per _atom_site column";
    return false;
  }

  const int cGroup = cols.of("group_PDB");
  const int cAtom  = cols.either("auth_atom_id", "label_atom_id");
  const int cAlt   = cols.of("label_alt_id");
  const int cComp  = cols.either("auth_comp_id", "label_comp_id");
  const int cAsym  = cols.either("auth_asym_id", "label_asym_id");
  const int cSeq   = cols.either("auth_seq_id", "label_seq_id");
  const int cIns   = cols.of("pdbx_PDB_ins_code");
  const int cX = cols.of("Cartn_x"), cY = cols.of("Cartn_y"), cZ = cols.of("Cartn_z");
  const int cOcc = cols.of("occupancy"), cB = cols.of("B_iso_or_equiv");
  const int cElem = cols.of("type_symbol");
  const int cCharge = cols.of("pdbx_formal_charge");
  const int cModel = cols.of("pdbx_PDB_model_num");
  // A polymer residue has a label_seq_id; a ligand, water or ion does not.
  // That, not ATOM/HETATM, is where the chain ends: a modified residue inside
  // a chain is a HETATM and must not be cut off by a TER.
  const int cLabelSeq = cols.of("label_seq_id");

  if (cX < 0 || cY < 0 || cZ < 0) {
    err = "the PDBx/mmCIF _atom_site records have no coordinates";
    return false;
  }

  // A PDB chain id is one character and an mmCIF one need not be: a large
  // assembly has L1, L2, ... and truncating would merge chains silently.  The
  // first character is kept where it is free, which leaves every ordinary
  // entry exactly as its own PDB file has it, and the rest take free ones.
  std::map<string, string> chainOf;
  {
    static const char *const kPool =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    std::map<char, bool> used;
    vector<string> ids;
    for (size_t i = 0; i < rows.size(); i++) {
      const string a = value(rows[i], cAsym);
      if (chainOf.count(a)) continue;
      chainOf[a] = "";
      ids.push_back(a);
    }
    for (size_t i = 0; i < ids.size(); i++)
      if (!ids[i].empty() && !used[ids[i][0]]) {
        used[ids[i][0]] = true;
        chainOf[ids[i]] = ids[i].substr(0, 1);
      }
    size_t next = 0;
    for (size_t i = 0; i < ids.size(); i++) {
      if (!chainOf[ids[i]].empty()) continue;
      while (kPool[next] && used[kPool[next]]) next++;
      // Past 62 chains the PDB format has run out; the entry has no PDB file
      // of its own either.  The atoms are still all there.
      if (!kPool[next]) { chainOf[ids[i]] = ids[i].substr(0, 1); continue; }
      used[kPool[next]] = true;
      chainOf[ids[i]] = string(1, kPool[next]);
    }
  }

  std::map<string, bool> models;
  for (size_t i = 0; i < rows.size(); i++) models[value(rows[i], cModel)] = true;
  const bool many = models.size() > 1;

  string model, chain;
  bool open = false, polymer = false;
  int serial = 0, written = 0;
  string lastTer;

  for (size_t i = 0; i < rows.size(); i++) {
    const vector<string>& r = rows[i];
    const string m = value(r, cModel);
    if (many && m != model) {
      if (open) { writeTer(out, lastTer, serial); out << "ENDMDL\n"; }
      out << "MODEL     " << right(m.empty() ? "1" : m, 4) << "\n";
      model = m;
      open = true;
      chain.clear();
      lastTer.clear();
      polymer = false;
    }
    const string group = value(r, cGroup);
    const bool het = group == "HETATM";
    const bool inChain = cLabelSeq >= 0 ? !value(r, cLabelSeq).empty() : !het;
    const string asym = value(r, cAsym);
    const string chainId = chainOf[asym];
    const string comp = value(r, cComp);
    const string seq = value(r, cSeq);
    // TER closes a polymer chain; restorePDB counts those to decide whether the
    // structure is one assembly or several.  The chain's ligands and waters
    // come after it, as in the entry's own PDB file.
    if (polymer && (!inChain || asym != chain)) {
      writeTer(out, lastTer, serial);
      polymer = false;
    }
    chain = asym;

    const string elem = value(r, cElem);
    string name = value(r, cAtom);
    if (name.size() > 4) name = name.substr(0, 4);
    string rec;
    place(rec, 1, het ? "HETATM" : "ATOM  ");
    // The serial is cosmetic here (nothing downstream reads it) but it must not
    // overflow its five columns and push the rest of the record sideways.
    place(rec, 7, right(std::to_string(++serial % 100000), 5));
    // A one-letter element leaves column 13 empty, as the PDB writes it, so
    // that CA (calcium) is not read as a C-alpha.
    place(rec, (name.size() == 4 || elem.size() > 1) ? 13 : 14, name);
    const string alt = value(r, cAlt);
    if (!alt.empty()) place(rec, 17, alt.substr(0, 1));
    place(rec, 18, right(comp.substr(0, 3), 3));
    // A PDB chain is one character; mmCIF allows more, and the first is what
    // the entry's own PDB file uses.
    if (!chainId.empty()) place(rec, 22, chainId);
    place(rec, 23, right(seq, 4));
    const string ins = value(r, cIns);
    if (!ins.empty()) place(rec, 27, ins.substr(0, 1));
    place(rec, 31, fixed(number(value(r, cX), 0.0), 8, 3));
    place(rec, 39, fixed(number(value(r, cY), 0.0), 8, 3));
    place(rec, 47, fixed(number(value(r, cZ), 0.0), 8, 3));
    place(rec, 55, fixed(number(value(r, cOcc), 1.0), 6, 2));
    place(rec, 61, fixed(number(value(r, cB), 0.0), 6, 2));
    place(rec, 77, right(elem.substr(0, 2), 2));
    const string q = value(r, cCharge);
    if (!q.empty() && q != "0") {
      // PDB writes the sign last: "1-", not "-1".
      const string sign = q[0] == '-' ? "-" : "+";
      const string digits = (q[0] == '-' || q[0] == '+') ? q.substr(1) : q;
      place(rec, 79, digits.substr(0, 1) + sign);
    }
    out << rec << "\n";
    written++;
    if (inChain) {
      polymer = true;
      string ter;
      place(ter, 1, "TER   ");
      place(ter, 18, right(comp.substr(0, 3), 3));
      if (!chainId.empty()) place(ter, 22, chainId);
      place(ter, 23, right(seq, 4));
      lastTer = ter;
    }
  }
  if (polymer) writeTer(out, lastTer, serial);
  if (open) out << "ENDMDL\n";
  out << "END\n";

  if (written == 0) {
    err = "the PDBx/mmCIF file holds no atoms";
    return false;
  }
  return true;
}
