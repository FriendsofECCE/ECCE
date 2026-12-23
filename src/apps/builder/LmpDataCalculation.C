#include <fstream>
  using std::ifstream;

#include <wx/link.h>

#include "util/SFile.H"
#include "util/STLUtil.H"
#include "util/TempStorage.H"

#include "tdat/Fragment.H"
#include "tdat/BeadFile.H"

#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"

#include "LmpDataCalculation.H"


wxFORCE_LINK_THIS_MODULE(LmpDataCalculation)


IMPLEMENT_CALCULATION(
        LmpDataCalculation,
        LMPDATA,
        LmpDataCalculation::canOpen,
        LmpDataCalculation::open,
        LmpDataCalculation::inputMasks)


LmpDataCalculation::LmpDataCalculation() : AbstractPropCalculation(), p_url("") {}

LmpDataCalculation::LmpDataCalculation(const EcceURL& url) : AbstractPropCalculation(), p_url(url) {}


// Saving to the data file is not offered: it would write a LAMMPS structure ECCE does not make.
bool LmpDataCalculation::fragment(Fragment*)
{
  return false;
}


bool LmpDataCalculation::getFragment(Fragment &frag)
{
  Resource *resource = EDSIFactory::getResource(p_url);
  if (resource == 0) return false;

  SFile *file = TempStorage::getTempFile();
  if (resource->getDocument(file) == 0) {
    file->remove();
    delete file;
    return false;
  }
  ifstream is(file->path().c_str());
  const bool ret = BeadFile::readLammpsData(is, frag);
  is.close();
  file->remove();
  delete file;
  return ret;
}


EcceURL LmpDataCalculation::getURL() const
{
  return p_url;
}


bool LmpDataCalculation::isReadOnly() const
{
  return true;
}


// The extension is not enough: a ".data" file is anything.
bool LmpDataCalculation::canOpen(const EcceURL& url)
{
  const string ext = STLUtil::upper(STLUtil::afterLast(url, "."));
  if (ext != "DATA" && ext != "LMPDATA" && ext != "LAMMPS") return false;
  Resource *resource = EDSIFactory::getResource(url);
  istream *is = resource ? resource->getDocument() : 0;
  bool ret = false;
  string line;
  for (int i = 0; is && i < 30 && getline(*is, line); i++) {
    size_t n = line.find_first_not_of(" \t");
    if (n != string::npos && isdigit((unsigned char)line[n]) && line.find(" atoms") != string::npos) ret = true;
  }
  delete is;
  return ret;
}


IPropCalculation *LmpDataCalculation::open(const EcceURL& url)
{
  return new LmpDataCalculation(url);
}


string LmpDataCalculation::inputMasks()
{
  return "*.data;*.lmpdata;*.lammps";
}
