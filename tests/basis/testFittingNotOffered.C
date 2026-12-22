//  The density fitting sets of ECCE-QM (#1472, *-jkfit.BAS) lie in the basis
//  set library but are no orbital basis: nothing that offers basis sets may
//  list them.  The Basis Set Tool, the Basis Set tab and the workflow steps
//  all take their names from gbsNameList(), read here for every type from the
//  shipped library.
//
//      gbsfitting <data/admin/basissets>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/TGaussianBasisSet.H"
#include "util/EcceURL.H"

using namespace std;

int main(int argc, char **argv)
{
  if (argc != 2) return 2;
  EDSIGaussianBasisSetLibrary library(EcceURL(string("file://") + argv[1]));
  size_t names = 0, orbital = 0, bad = 0;
  for (int t = TGaussianBasisSet::pople; t < TGaussianBasisSet::UnknownGBSType; t++) {
    unique_ptr<vector<const char*>> list(
        library.gbsNameList((TGaussianBasisSet::GBSType)t, 0));
    if (!list) continue;
    names += list->size();
    if (t <= TGaussianBasisSet::DFTOrbital) orbital += list->size();
    for (const char *name : *list) {
      string low = name;
      transform(low.begin(), low.end(), low.begin(), ::tolower);
      if (low.find("jkfit") != string::npos) {
        cout << "  FAIL: " << name << " is offered as "
             << TGaussianBasisSet::gbs_type_formatter[t] << endl;
        bad++;
      }
    }
  }
  cout << names << " names, " << orbital << " orbital" << endl;
  if (orbital < 200) {
    cout << "  FAIL: the library was not read" << endl;
    bad++;
  }
  cout << (bad ? "FAILED" : "PASSED") << endl;
  return bad ? 1 : 0;
}
