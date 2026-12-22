// Prints where ECCE looks for a code's scripts, one folder per line: read by
// preinstalled_test.py, which holds it against scripts/ecce_codefiles.py.
#include <iostream>
#include "util/Ecce.H"

int main()
{
  for (const std::string& dir : Ecce::codePartDirs(Ecce::CodeParsers))
    std::cout << dir << "\n";
  return 0;
}
