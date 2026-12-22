/*
 * ecce-exclude-nodes <machine>                 show the list
 * ecce-exclude-nodes <machine> <list>          set it, e.g. 'b-cn[1706-1708],b-cn1801'
 * ecce-exclude-nodes <machine> --none          exclude no node
 * ecce-exclude-nodes <machine> --site          drop the user's own list; the
 *                                              site's applies again, if any
 *
 * The compute nodes jobs on a machine must not run on (#1401): the
 * excludeNodes line of the user's CONFIG.<machine>, as Register Machines
 * writes it.  Slurm only.  Prints "<machine>: <list>" or "<machine>: none".
 *
 * Exit 0: done; 1: refused or not written; 2: no such machine; 64: usage.
 */
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "tdat/ConfigFile.H"
#include "tdat/ExcludeNodes.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "util/Ecce.H"

using std::string;

namespace {

const char *USAGE =
    "usage: ecce-exclude-nodes <machine> [<list> | --none | --site]\n"
    "  <list>: node names separated by commas, e.g. 'b-cn[1706-1708],b-cn1801'\n";

int fail(int rc, const string& why)
{
  std::cerr << "ecce-exclude-nodes: " << why << std::endl;
  return rc;
}

}  // namespace

int main(int argc, char **argv)
{
  Ecce::commandEnvironment();
  if (!getenv("ECCE_REALUSERHOME")) {
    const char *h = getenv("HOME");
    if (h) setenv("ECCE_REALUSERHOME", h, 0);
  }
  std::vector<string> a(argv + 1, argv + argc);
  if (a.empty() || a.size() > 2 || a[0].empty() || a[0][0] == '-') {
    std::cerr << USAGE;
    return 64;
  }
  const string& name = a[0];
  if (RefMachine::refLookup(name) == NULL)
    return fail(2, "no machine named '" + name + "' is registered");
  const QueueManager* qm = QueueManager::lookup(name);
  const string mgr = qm == NULL ? string() : qm->queueMgrName();
  const string key = ExcludeNodes::key();

  if (a.size() == 2) {
    ConfigFile f;
    if (!f.load(Ecce::userRegistrationDir() + "CONFIG." + name))
      return fail(1, "cannot read " + f.path());
    string list, err;
    bool ok = true;
    if (a[1] == "--site")
      f.remove(key);
    else if (a[1] == "--none") {
      // "key: -" only where there is a site list to switch off.
      f.remove(key);
      string site;
      const string siteFile = Ecce::siteConfigFile("CONFIG." + name, name);
      ConfigFile s;
      if (!siteFile.empty() && s.load(siteFile) && s.get(key, site))
        f.clear(key);
    }
    else if (a[1].compare(0, 1, "-") == 0) {
      std::cerr << USAGE;
      return 64;
    }
    else if (!ExcludeNodes::supported(mgr))
      return fail(1, "nodes can be excluded on Slurm machines only; " + name +
                     (mgr.empty() ? " has no queue manager" : " uses " + mgr));
    else if (!ExcludeNodes::parse(a[1], list))
      return fail(1, ExcludeNodes::error());
    else
      ok = f.set(key, list, &err);
    if (!ok || (f.modified() && !f.save(&err)))
      return fail(1, "not written: " + err);
  }

  const std::map<string,string> cfg = RefMachine::config(name);
  bool bad;
  const string now = ExcludeNodes::list(cfg, mgr, bad);
  std::cout << name << ": " << (now.empty() ? "none" : now) << std::endl;
  if (bad)
    return fail(1, ExcludeNodes::warning(cfg, mgr));
  if (cfg.count("excludenodes") && !ExcludeNodes::supported(mgr))
    std::cerr << "ecce-exclude-nodes: " << name << " has a list, but it is "
                 "used on Slurm machines only" << std::endl;
  return 0;
}
