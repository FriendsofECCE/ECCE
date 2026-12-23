// Prints GeomConstraintUse's answers; constraint_use_test.py has the table.
// argv: kinds runtypes notUsed runtype...
#include "tdat/GeomConstraintUse.H"

#include <iostream>

int main(int argc, char **argv)
{
  if (argc < 4) return 2;
  const GeomConstraintUse use(argv[1], argv[2], argv[3]);
  const int one[4] = {1, 1, 1, 1};
  std::cout << "leftOut|" << use.leftOut(one) << "\n";
  for (int i = 4; i < argc; i++)
    std::cout << argv[i] << "|" << (use.usedBy(argv[i]) ? "used" : use.notUsedText(argv[i])) << "\n";
  return 0;
}
