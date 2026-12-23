#include <fstream>
  using std::ifstream;
  using std::ofstream;
#include <sstream>

#include <wx/link.h>
#include <wx/log.h>

#include "util/SFile.H"
#include "util/STLUtil.H"
#include "util/TempStorage.H"

#include "tdat/CifIO.H"
#include "tdat/Fragment.H"
#include "tdat/MmcifIO.H"

#include "wxgui/WxCifPrompt.H"
#include "wxgui/WxPDBPrompt.H"

#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"

#include "CifCalculation.H"


wxFORCE_LINK_THIS_MODULE(CifCalculation)


IMPLEMENT_CALCULATION(
        CifCalculation,
        CIF,
        CifCalculation::canOpen,
        CifCalculation::open,
        CifCalculation::inputMasks)



CifCalculation::CifCalculation()
  : AbstractPropCalculation()
  , p_url("")
{
}


CifCalculation::CifCalculation(const EcceURL& url)
  : AbstractPropCalculation()
  , p_url(url)
{
}


bool CifCalculation::fragment(Fragment *frag)
{
  bool ret = false;

  SFile *cif_file = TempStorage::getTempFile();
  ofstream cif_stream(cif_file->path().c_str());
  if (cif_stream) {
    if (frag->dumpCIF(cif_stream)) {
      EDSI *edsi = EDSIFactory::getEDSI(p_url);
      if (edsi) {
        ifstream ifs(cif_file->path().c_str());
        if (ifs) {
          if (edsi->putDataSet(ifs)) {
            ret = true;
          }
          ifs.close();
        }
        delete edsi;
      }
    }
    cif_stream.close();
  }
  cif_file->remove();
  delete cif_file;

  return ret;
}


bool CifCalculation::getFragment(Fragment &frag)
{
  bool ret = false;

  Resource *resource = EDSIFactory::getResource(p_url);
  if (resource == 0) return false;

  // create temporary file for fragment reading
  SFile *file = TempStorage::getTempFile();
  if (resource->getDocument(file) == 0) {
    file->remove();
    delete file;
    return false;
  }
  ifstream is(file->path().c_str());

  //  A PDBx/mmCIF is read as PDB records, so it has models, alternate
  //  locations and chains to choose from, exactly as the PDB of the same
  //  entry does; without the question every alternate-conformation atom is
  //  dropped without a word (#1415).
  p_mmcif = MmcifIO::isMmcif(is);
  ret = true;
  int model = 1;
  string altLoc = " ", chain = " ";
  if (p_mmcif) {
    wxLogWarning("This is a PDBx/mmCIF file, which ECCE reads but cannot write "
                 "back, so Save asks for a new file name; the original file is "
                 "not changed.");
    std::ostringstream pdb;
    string why;
    if (MmcifIO::toPdb(is, pdb, why)) {
      std::istringstream records(pdb.str());
      ret = WxPDBPrompt::askIfNeeded(NULL, records, model, altLoc, chain);
    }
    is.clear();
    is.seekg(0, std::ios::beg);
  } else {
    ret = WxCifPrompt::askIfNeeded(NULL, is, altLoc);
  }
  if (ret) ret = frag.restoreCIF(is, true, model, altLoc, chain);
  vector<string> notes = CifIO::takeWarnings();
  for (size_t i = 0; i < notes.size(); i++)
    wxLogWarning("%s", wxString::FromUTF8(notes[i]));

  // cleanup
  is.close();
  file->remove();
  delete file;

  return ret;
}


EcceURL CifCalculation::getURL() const
{
  return p_url;
}


bool CifCalculation::isReadOnly() const
{
  return false;
}


//  Save over the file only when ECCE can write the format it was read from.
bool CifCalculation::canSaveInPlace() const
{
  return !p_mmcif;
}


// IPropCalculation framework
bool CifCalculation::canOpen(const EcceURL& url)
{
  bool ret = false;

  string ext = STLUtil::upper(STLUtil::afterLast(url,"."));
  if (ext == "CIF") {
    ret = true;
  }

  return ret;
}


IPropCalculation *CifCalculation::open(const EcceURL& url)
{
  return new CifCalculation(url);
}


string CifCalculation::inputMasks()
{
  return "*.cif;*.CIF";
}

