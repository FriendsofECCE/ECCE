/*
 * ecce-dock-compare [--window KCAL] [--hbond-distance A] [--hbond-angle DEG] [--csv] [--json]
 *                   <folder or calculation>  (#1373)
 *
 * One row per ligand of a docking series: best affinity, how many poses fall
 * within a window of it, what the best pose touches, and any measured value
 * the batch table carried.  The folder is the one a docking series was made
 * in; a calculation names its folder.
 *
 * The same library backs the Organizer's comparison view, so what the command
 * prints and what the window shows cannot drift apart.
 *
 * Exit 0: a table was printed; 1: nothing to compare; 2: no such folder;
 * 64: usage.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "dsm/DockSeries.H"
#include "util/Ecce.H"
#include "util/EcceURL.H"
#include "util/LocalData.H"

using std::string;
using std::vector;

namespace {

void usage()
{
  std::cerr <<
    "usage: ecce-dock-compare [--window KCAL] [--hbond-distance A] [--hbond-angle DEG]\n"
    "                         [--csv | --json] <folder or calculation>\n"
    "\n"
    "  --window KCAL  poses within this much of the best are counted (default 1)\n"
    "  --hbond-distance A  largest donor-acceptor distance of a hydrogen bond (default 3.5)\n"
    "  --hbond-angle DEG   largest angle H-D...A of a hydrogen bond (default 30)\n"
    "  --csv          one comma-separated line per ligand, header first\n"
    "  --json         the whole report as JSON\n";
}

string quote(const string& s)
{
  string o = "\"";
  for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
  return o + "\"";
}

string joined(const vector<string>& v, const char *sep)
{
  string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}

string measuredOf(const DockSeries::Row& row, const string& key)
{
  for (const auto& m : row.measured) if (m.first == key) return m.second;
  return "";
}

void printText(const DockSeries::Report& rep)
{
  size_t wide = 6;
  for (const DockSeries::Row& r : rep.rows) wide = std::max(wide, r.name.size());
  printf("%-*s  %8s  %6s  %7s  %s\n", (int)wide, "ligand", "best", "within", "poses",
         "contacts of the best pose");
  for (const DockSeries::Row& r : rep.rows) {
    if (!r.scored) {
      printf("%-*s  %8s  %6s  %7d  %s\n", (int)wide, r.name.c_str(), "-", "-", r.poses,
             r.note.c_str());
      continue;
    }
    string what = joined(r.residues, " ");
    if (r.hbonds) what += "  (" + std::to_string(r.hbonds) + " H-bond" +
                          (r.hbonds > 1 ? "s" : "") + ")";
    if (r.saltBridges) what += "  (" + std::to_string(r.saltBridges) + " salt bridge" +
                               (r.saltBridges > 1 ? "s" : "") + ")";
    if (r.ligandGuessed) what += "  [ligand guessed]";
    printf("%-*s  %8.2f  %6d  %7d  %s%s\n", (int)wide, r.name.c_str(), r.best,
           r.within, r.poses, what.c_str(), r.sameBox ? "" : "  [a different box]");
  }
  //  The box is a property of the whole table, not of a row, so it is named
  //  only when every member really shares it.
  if (!rep.boxShared) printf("\nsearch box: the members do not share one\n");
  else if (!rep.box.empty()) printf("\nsearch box: %s\n", rep.box.c_str());
  printf("affinities in kcal/mol; within = poses no more than %g kcal/mol above the best;\n"
         "hydrogen bonds and salt bridges are counted on the residues listed\n", rep.window);
  printf("%s\n", DockSeries::caveat());
  if (!rep.boxShared) printf("WARNING: %s\n", rep.message.c_str());
}

void printCsv(const DockSeries::Report& rep)
{
  printf("name,state,best_kcal_per_mol,within,poses,spread,hbonds,salt_bridges,"
         "contacts,residues,same_box,ligand_guessed");
  for (const string& m : rep.measuredColumns) printf(",%s", quote(m).c_str());
  printf("\n");
  for (const DockSeries::Row& r : rep.rows) {
    printf("%s,%s,", quote(r.name).c_str(), quote(r.state).c_str());
    if (r.scored) printf("%.2f,%d,%d,%.2f,", r.best, r.within, r.poses, r.spread);
    else printf(",,%d,,", r.poses);
    printf("%d,%d,%d,%s,%s,%s", r.hbonds, r.saltBridges, r.contacts,
           quote(joined(r.residues, " ")).c_str(), r.sameBox ? "yes" : "no",
           r.ligandGuessed ? "yes" : "no");
    for (const string& m : rep.measuredColumns)
      printf(",%s", quote(measuredOf(r, m)).c_str());
    printf("\n");
  }
}

void printJson(const DockSeries::Report& rep)
{
  printf("{\n  \"folder\": %s,\n  \"box\": %s,\n  \"box_shared\": %s,\n"
         "  \"window\": %g,\n  \"caveat\": %s,\n  \"ligands\": [\n",
         quote(rep.folderUrl).c_str(), quote(rep.box).c_str(),
         rep.boxShared ? "true" : "false", rep.window,
         quote(DockSeries::caveat()).c_str());
  for (size_t i = 0; i < rep.rows.size(); i++) {
    const DockSeries::Row& r = rep.rows[i];
    printf("    {\"name\": %s, \"url\": %s, \"state\": %s, \"poses\": %d",
           quote(r.name).c_str(), quote(r.url).c_str(), quote(r.state).c_str(), r.poses);
    if (r.scored)
      printf(", \"best\": %.2f, \"within\": %d, \"spread\": %.2f", r.best, r.within, r.spread);
    else
      printf(", \"best\": null, \"note\": %s", quote(r.note).c_str());
    printf(", \"hbonds\": %d, \"salt_bridges\": %d, \"contacts\": %d, \"same_box\": %s"
           ", \"ligand_guessed\": %s, \"contacts_judged\": %s",
           r.hbonds, r.saltBridges, r.contacts, r.sameBox ? "true" : "false",
           r.ligandGuessed ? "true" : "false", r.contactsJudged ? "true" : "false");
    printf(", \"residues\": [");
    for (size_t k = 0; k < r.residues.size(); k++)
      printf("%s%s", k ? ", " : "", quote(r.residues[k]).c_str());
    printf("]");
    if (!r.measured.empty()) {
      printf(", \"measured\": {");
      for (size_t k = 0; k < r.measured.size(); k++)
        printf("%s%s: %s", k ? ", " : "", quote(r.measured[k].first).c_str(),
               quote(r.measured[k].second).c_str());
      printf("}");
    }
    printf("}%s\n", i + 1 < rep.rows.size() ? "," : "");
  }
  printf("  ]\n}\n");
}

}  // namespace


int main(int argc, char **argv)
{
  if (!getenv("ECCE_REALUSERHOME")) {
    const char *h = getenv("HOME");
    if (h) setenv("ECCE_REALUSERHOME", h, 0);
  }
  double window = 1.0, hbDistance = 3.5, hbAngle = 30.0;
  bool csv = false, json = false;
  vector<string> args;
  for (int i = 1; i < argc; i++) {
    const string a = argv[i];
    if (a == "--window" && i + 1 < argc) window = atof(argv[++i]);
    else if (a == "--hbond-distance" && i + 1 < argc) hbDistance = atof(argv[++i]);
    else if (a == "--hbond-angle" && i + 1 < argc) hbAngle = atof(argv[++i]);
    else if (a == "--csv") csv = true;
    else if (a == "--json") json = true;
    else if (a == "-h" || a == "--help") { usage(); return 0; }
    else args.push_back(a);
  }
  if (args.size() != 1 || window <= 0 || hbDistance <= 0 || hbAngle <= 0) { usage(); return 64; }
  Ecce::initialize();
  string url, why;
  if (!LocalData::toUrl(args[0], url, why)) {
    if (why == "no such folder") why = "no such calculation or folder";
    else if (LocalData::dir().empty()) why = "this session uses a data server: give a URL";
    std::cout << args[0] << ": " << why << std::endl;
    return 2;
  }
  const DockSeries::Report rep = DockSeries::compare(EcceURL(url), window, hbDistance, hbAngle);
  if (!rep.ok) { std::cout << rep.message << std::endl; return 1; }
  if (json) printJson(rep);
  else if (csv) printCsv(rep);
  else printText(rep);
  return 0;
}
