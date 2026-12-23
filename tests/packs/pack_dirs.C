// Prints where ECCE looks for a code's scripts, or with the argument "examples"
// for example sets, one folder per line: preinstalled_test.py and
// examples_pack_test.py hold it against scripts/ecce_codefiles.py.
#include <iostream>
#include <string>
#include "util/Ecce.H"

int main(int argc, char** argv)
{
  const bool examples = argc > 1 && std::string(argv[1]) == "examples";
  for (const std::string& dir : Ecce::codePartDirs(
           examples ? Ecce::CodeExamples : Ecce::CodeParsers))
    std::cout << dir << "\n";
  return 0;
}
