// RefMachine::memoryPerCoreMB on a fake machine CONFIG: the Slurm header's
// --mem-per-cpu, else a queue's memory limit shared by the cores.
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

#include "tdat/ConfigFile.H"
#include "tdat/RefMachine.H"

static int fails = 0;
static void check(bool ok, const std::string& what)
{
  std::cout << (ok ? "  ok   " : "  FAIL ") << what << std::endl;
  if (!ok) fails++;
}

static std::map<std::string, std::string> load(const std::string& text)
{
  const std::string path = "mem_per_core_test.CONFIG";
  { std::ofstream(path) << text; }
  std::map<std::string, std::string> cfg;
  ConfigFile::mergeFile(path, cfg);
  std::remove(path.c_str());
  return cfg;
}

int main()
{
  std::string from;
  auto cfg = load("ORCA: /opt/orca/orca\n"
                  "# a note: \"Slurm: #SBATCH --mem-per-cpu=9999M\" is not read\n"
                  "Slurm {\n#SBATCH --nodes=$nodes\n#SBATCH --mem-per-cpu=2500M\n}\n");
  unsigned long mb = RefMachine::memoryPerCoreMB(cfg, 8000, 4, from);
  check(mb == 2500 && from.find("--mem-per-cpu=2500M") != std::string::npos,
        "--mem-per-cpu=2500M gives 2500 MB (" + std::to_string(mb) + ", " + from + ")");
  cfg = load("Slurm {\n#SBATCH --mem-per-cpu=4G\n}\n");
  check(RefMachine::memoryPerCoreMB(cfg, 0, 1, from) == 4096, "4G is 4096 MB");
  cfg = load("Slurm {\n#SBATCH --mem-per-cpu 1800\n}\n");
  check(RefMachine::memoryPerCoreMB(cfg, 0, 1, from) == 1800, "a bare number is MB");
  cfg = load("ORCA: /opt/orca/orca\n");
  mb = RefMachine::memoryPerCoreMB(cfg, 8000, 4, from);
  check(mb == 2000 && from.find("queue") != std::string::npos,
        "without a header, a queue limit of 8000 MB on 4 cores gives 2000 MB");
  check(RefMachine::memoryPerCoreMB(cfg, 0, 4, from) == 0, "nothing known: 0");
  check(RefMachine::memoryPerCoreMB(cfg, 2147483647u, 4, from) == 0, "a queue without a limit: 0");
  std::cout << (fails ? "FAILED" : "all passed") << std::endl;
  return fails ? 1 : 0;
}
