/*
 * sessionReloadTest setup|hold|add <scratch-dir>   (#1463)
 *
 * "setup" makes proj/Study, a GROMACS study holding Prepare.
 * "hold" opens the study, reads its members, prints "READY" and waits for a
 * line on stdin; meanwhile a SEPARATE process ("add") makes Dyn, linked to
 * Prepare, and saves the linkbase. "hold" must then see Dyn's link, and a
 * task it adds itself must not drop Dyn from the saved linkbase.
 * Prints "PASS name" / "FAIL name: why"; exit 1 on any FAIL.
 */
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "util/EcceURL.H"

static int failures = 0;
static void check(bool ok, const string& name, const string& why = "")
{
  if (ok) cout << "PASS " << name << endl;
  else { cout << "FAIL " << name << ": " << why << endl; failures++; }
}

static ResourceType *typeNamed(const string& name)
{
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == name) return types[i];
  return 0;
}

static string names(const vector<Resource*>& v)
{
  string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + v[i]->getName();
  return s.empty() ? "(none)" : s;
}

// Makes <name> in the study as the target of <from>, as UmbrellaWindows does.
static bool addTask(Session *study, const string& name, const string& from)
{
  Resource *src = EDSIFactory::getResource(study->getURL().getChild(from));
  Resource *made = study->createChild(name, typeNamed("gromacs_md_equilibrate"));
  if (!src || !made) return false;
  study->addMemberAsTarget(made, src);
  return true;
}

int main(int argc, char **argv)
{
  if (argc < 3) return 2;
  string mode = argv[1];
  EcceURL projUrl("file://" + string(argv[2]) + "/proj");
  EcceURL studyUrl = projUrl.getChild("Study");

  if (mode == "setup") {
    Resource *top = EDSIFactory::getResource(projUrl.getParent());
    ResourceType *projType = ResourceDescriptor::getResourceDescriptor()
        .getResourceType("collection", "ecceProject", "");
    Resource *proj = top && projType ? top->createChild("proj", projType) : 0;
    Session *study = proj ? dynamic_cast<Session*>(
        proj->createChild("Study", typeNamed("gromacs_md_study"))) : 0;
    check(study != 0, "study created");
    if (!study) return 1;
    Resource *prep = study->createChild("Prepare", typeNamed("gromacs_md_prepare"));
    check(prep != 0, "Prepare created");
    if (!prep) return 1;
    study->addMemberAsTarget(prep, 0);
    return failures ? 1 : 0;
  }

  Session *study = dynamic_cast<Session*>(EDSIFactory::getResource(studyUrl));
  check(study != 0, mode + ": study opened");
  if (!study) return 1;

  if (mode == "add") {
    check(addTask(study, "Dyn", "Prepare"), "add: Dyn made and linked");
    return failures ? 1 : 0;
  }

  if (mode == "hold") {
    check(names(study->getMembers()) == "Prepare", "hold: one member at first",
          names(study->getMembers()));
    cout << "READY" << endl;
    string line;
    getline(cin, line);
    Resource *dyn = EDSIFactory::getResource(studyUrl.getChild("Dyn"));
    check(dyn != 0, "hold: Dyn exists");
    if (!dyn) return 1;
    vector<Resource*> src = study->getSources(dyn, Session::INPUT_PROVIDER);
    check(names(src) == "Prepare", "hold: Dyn's input provider is Prepare",
          names(src));
    Resource *prov = dyn->getInputProvider(study);
    check(prov && prov->getName() == "Prepare",
          "hold: Resource::getInputProvider finds Prepare",
          prov ? prov->getName() : "none");
    // Saving here must keep the other process's member.
    check(addTask(study, "Mine", "Prepare"), "hold: Mine made and linked");
    ifstream in((studyUrl.getPath() + "/linkbase.xml").c_str());
    stringstream ss;
    ss << in.rdbuf();
    const string xml = ss.str();
    check(xml.find("\"Dyn\"") != string::npos && xml.find("\"Mine\"") != string::npos,
          "hold: saved linkbase has Dyn and Mine", xml);
    return failures ? 1 : 0;
  }
  return 2;
}
