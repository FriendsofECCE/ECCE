/*
 * umbrellaMoveTest setup <dir> | rename <dir> <study> <old> <new> |
 *                  again <dir> <study> <pull> <tag> |
 *                  windows <dir> <study> <pull> <expected>     (#762)
 *
 * "setup" makes proj/Study with Prepare, the pull run Pull and two windows
 * (Pull-w01 with the pull run's name, Pull-w02 with its full address, as
 * older studies have), and Pull2 with one window.
 * "again" makes another pull run with one window.
 * "windows" checks which production windows a pull run finds.
 */
#include <iostream>
#include <string>
#include <vector>
using namespace std;

#include "dsm/EDSIFactory.H"
#include "dsm/MdTask.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "dsm/UmbrellaWindows.H"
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

static Resource *add(Session *study, const string& name, const string& type,
                     Resource *from)
{
  Resource *made = study->createChild(name, typeNamed(type));
  check(made != 0, name + " made");
  if (made) study->addMemberAsTarget(made, from);
  return made;
}

static void window(Session *study, Resource *pull, const string& tag,
                   const string& number, const string& stored)
{
  const string base = pull->getURL().getFilePathTail() + tag;
  Resource *from = pull;
  for (const string role : { "eq", "prod" }) {
    from = add(study, role == "eq" ? base + "-eq" : base,
               role == "eq" ? "gromacs_md_equilibrate" : "gromacs_md_dynamics", from);
    if (!from) return;
    from->addProp(UmbrellaWindows::propName("pull"), stored);
    from->addProp(UmbrellaWindows::propName("role"), role);
    from->addProp(UmbrellaWindows::propName("window"), number);
  }
}

int main(int argc, char **argv)
{
  if (argc < 3) return 2;
  const string mode = argv[1];
  EcceURL projUrl("file://" + string(argv[2]) + "/proj");

  if (mode == "setup") {
    Resource *top = EDSIFactory::getResource(projUrl.getParent());
    ResourceType *projType = ResourceDescriptor::getResourceDescriptor()
        .getResourceType("collection", "ecceProject", "");
    Resource *proj = top && projType ? top->createChild("proj", projType) : 0;
    Session *study = proj ? dynamic_cast<Session*>(
        proj->createChild("Study", typeNamed("gromacs_md_study"))) : 0;
    check(study != 0, "study created");
    if (!study) return 1;
    Resource *prep = add(study, "Prepare", "gromacs_md_prepare", 0);
    Resource *pull = add(study, "Pull", "gromacs_md_dynamics", prep);
    Resource *pull2 = add(study, "Pull2", "gromacs_md_dynamics", prep);
    if (!pull || !pull2) return 1;
    window(study, pull, "-w01", "1", "Pull");
    window(study, pull, "-w02", "2", pull->getURL().toString());
    window(study, pull2, "-w01", "1", pull2->getURL().toString());
    study->saveLinkbase();
    return failures ? 1 : 0;
  }

  if (argc < 6) return 2;
  const EcceURL studyUrl = projUrl.getChild(argv[3]);
  Session *study = dynamic_cast<Session*>(EDSIFactory::getResource(studyUrl));
  if (mode == "again" && study) {
    Resource *made = add(study, argv[4], "gromacs_md_dynamics", 0);
    if (made) window(study, made, argv[5], "1", argv[4]);
    study->saveLinkbase();
    return failures ? 1 : 0;
  }
  MdTask *pull = dynamic_cast<MdTask*>(
      EDSIFactory::getResource(studyUrl.getChild(argv[4])));
  check(study && pull, string(argv[3]) + "/" + argv[4] + " opened");
  if (!study || !pull) return 1;

  if (mode == "rename") {
    EcceURL target = studyUrl.getChild(argv[5]);
    check(pull->move(target), string("renamed to ") + argv[5], pull->messages());
    return failures ? 1 : 0;
  }

  if (mode == "windows") {
    string found;
    for (Resource *r : UmbrellaWindows::tasks(pull, "prod")) {
      check(r->getURL().getParent() == studyUrl, r->getName() + " is in this study",
            r->getURL().toString());
      found += (found.empty() ? "" : ",") + r->getName();
    }
    check(found == argv[5], string(argv[3]) + "/" + argv[4] + " finds " + argv[5],
          found.empty() ? "nothing" : found);
    return failures ? 1 : 0;
  }
  return 2;
}
