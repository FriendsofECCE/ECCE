#include "DockSetupDialog.H"

#include <cctype>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <wx/bmpcbox.h>
#include <wx/button.h>
#include <wx/image.h>
#include <wx/filedlg.h>
#include <wx/file.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "dock/DockPrep.H"
#include "dsm/ChemistryTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/Series.H"
#include "tdat/CifIO.H"
#include "tdat/DockFragmentIO.H"
#include "tdat/FragUtil.H"
#include "tdat/MmcifIO.H"
#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "util/SFile.H"
#include "wxgui/LocalFileDialog.H"
#include "util/TempStorage.H"

static wxBitmap thumbnailOf(const std::string& url)
{
  wxBitmap bmp;
  ChemistryTask *ct = dynamic_cast<ChemistryTask*>(EDSIFactory::getResource(EcceURL(url)));
  if (!ct) return bmp;
  SFile *tmp = TempStorage::getTempFile();
  if (ct->getThumbnail(tmp)) {
    wxLogNull quiet;
    wxImage img(tmp->path(), wxBITMAP_TYPE_JPEG);
    if (img.IsOk()) bmp = wxBitmap(img.Scale(48, 48, wxIMAGE_QUALITY_HIGH));
  }
  tmp->remove();
  delete tmp;
  return bmp;
}

//  create() takes no name that is already in the folder, so the second docking
//  in a project must not be offered the one the dialog proposes (#1450).  Same
//  -2, -3 ... scheme as the structures this dialog stores.
static std::string freeName(const EcceURL& folder, const std::string& base)
{
  std::string name = base;
  for (int n = 2; EDSIFactory::getResource(folder.getChild(name)); n++)
    name = base + "-" + std::to_string(n);
  return name;
}

DockSetupDialog::DockSetupDialog(wxWindow *parent, const EcceURL& folder,
                                 const std::string& preselect)
  : wxDialog(parent, wxID_ANY, _("Docking set-up")), p_folder(folder)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  // Created with one item: wxGTK 3.2 measures an empty combo by inserting an
  // item with gtk_combo_box_text_insert(), and a bitmap combo is no
  // GtkComboBoxText (Gtk-CRITICAL). fill() replaces the item.
  wxString placeholder(_("(choose)"));
  p_receptor = new wxBitmapComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(360, -1),
                                    1, &placeholder, wxCB_READONLY);
  p_ligand = new wxBitmapComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(360, -1),
                                  1, &placeholder, wxCB_READONLY);
  p_receptor->SetName("dock-receptor");
  p_ligand->SetName("dock-ligand");
  // Neither picker takes typed text: a structure outside the project has no name or
  // thumbnail, so Open File... stores it in the project first.
  fill(preselect, "");
  // The preselected structure is the receptor only when it looks like a protein.
  if (p_receptor->GetSelection() > 0 && !p_items[p_receptor->GetSelection() - 1].protein)
    p_receptor->SetSelection(0);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 5, 5);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Receptor")), 0, wxALIGN_CENTER_VERTICAL);
  wxBoxSizer *rrow = new wxBoxSizer(wxHORIZONTAL);
  rrow->Add(p_receptor, 1, wxALIGN_CENTER_VERTICAL);
  wxButton *ropen = new wxButton(this, wxID_ANY, _("Open File..."));
  ropen->SetName("dock-receptor-open");
  rrow->Add(ropen, 0, wxLEFT, 5);
  grid->Add(rrow);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Ligand")), 0, wxALIGN_CENTER_VERTICAL);
  wxBoxSizer *lrow = new wxBoxSizer(wxHORIZONTAL);
  lrow->Add(p_ligand, 1, wxALIGN_CENTER_VERTICAL);
  wxButton *lopen = new wxButton(this, wxID_ANY, _("Open File..."));
  lopen->SetName("dock-ligand-open");
  lrow->Add(lopen, 0, wxLEFT, 5);
  grid->Add(lrow);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Name")), 0, wxALIGN_CENTER_VERTICAL);
  p_name = new wxTextCtrl(this, wxID_ANY,
                          wxString::FromUTF8(freeName(folder, "docking").c_str()));
  p_name->SetName("dock-name");
  grid->Add(p_name, 1, wxEXPAND);
  top->Add(grid, 0, wxALL, 10);
  p_summary = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_summary, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
  wxStdDialogButtonSizer *bs = new wxStdDialogButtonSizer();
  wxButton *create = new wxButton(this, wxID_OK, _("Create"));
  bs->AddButton(create);
  bs->AddButton(new wxButton(this, wxID_CANCEL));
  bs->Realize();
  top->Add(bs, 0, wxEXPAND | wxALL, 10);
  SetSizerAndFit(top);
  p_receptor->Bind(wxEVT_COMBOBOX, &DockSetupDialog::OnChange, this);
  p_ligand->Bind(wxEVT_COMBOBOX, &DockSetupDialog::OnChange, this);
  p_name->Bind(wxEVT_TEXT, &DockSetupDialog::OnName, this);
  ropen->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { openFile(true); });
  lopen->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { openFile(false); });
  refresh();
}

// Rebuilds both pickers from the project; a selection is kept by URL.
void DockSetupDialog::fill(const std::string& selReceptor, const std::string& selLigand)
{
  const std::string keepR = selReceptor.empty() && p_receptor->GetCount() ? receptorUrl() : "";
  const std::string keepL = selLigand.empty() && p_ligand->GetCount() ? ligandUrl() : "";
  p_items = DockSetupCalc::structures(p_folder);
  p_receptor->Clear();
  p_ligand->Clear();
  p_receptor->Append(_("(choose)"));
  p_ligand->Append(_("(choose)"));
  int rs = 0, ls = 0;
  for (size_t i = 0; i < p_items.size(); i++) {
    const wxBitmap b = thumbnailOf(p_items[i].url);
    const wxString n = wxString::FromUTF8(p_items[i].name.c_str());
    p_receptor->Append(n, b);
    p_ligand->Append(n, b);
    const std::string& u = p_items[i].url;
    if (u == selReceptor || (!keepR.empty() && u == keepR)) rs = (int)i + 1;
    if (u == selLigand || (!keepL.empty() && u == keepL)) ls = (int)i + 1;
  }
  p_receptor->SetSelection(rs);
  p_ligand->SetSelection(ls);
}

// ATOM/HETATM records with an altLoc (column 17): restorePDB keeps only the blank one,
// so the student is told how many atoms were left out.
static int alternateConformationAtoms(const std::string& path)
{
  std::ifstream in(path.c_str());
  std::string l;
  int n = 0;
  while (std::getline(in, l)) {
    if (l.compare(0, 6, "ENDMDL") == 0) break;
    if ((l.compare(0, 6, "ATOM  ") == 0 || l.compare(0, 6, "HETATM") == 0) &&
        l.size() > 16 && l[16] != ' ')
      n++;
  }
  return n;
}

void DockSetupDialog::fail(const std::string& why)
{
  p_summary->SetLabel(wxString::FromUTF8(("Could not open the file: " + why).c_str()));
  Layout();
}

bool DockSetupDialog::readStructure(const std::string& path, Fragment& frag, std::string& why,
                                    const std::string& type)
{
  // The type is given when the file is a temporary one whose name says nothing
  // about its contents; otherwise it is the extension.
  std::string ext = type.empty()
    ? std::string(wxFileName(wxString::FromUTF8(path.c_str())).GetExt().utf8_str().data())
    : type;
  for (char& c : ext) c = (char)toupper((unsigned char)c);
  // One reader for every format the Builder's File > Open takes: FragUtil::load
  // sends a PDB to restorePDB for its residues (#1383) and the rest to
  // DockFragmentIO, Open Babel included.  .ent is a PDB under another name.
  if (ext == "ENT") ext = "PDB";
  std::ifstream in(path.c_str());
  if (!in) { why = path + " could not be opened"; return false; }
  // 1.0: an .xyz is taken as angstrom here, as a downloaded structure is;
  // the Builder asks because a hand-written one may be in bohr.
  FragUtil util(&frag);
  // Bonds for both halves: without them the receptor is drawn as bare crosses
  // in the Builder and the Viewer, and nothing downstream puts them back
  // (#1419).  A ligand's net charge is read from them as well.
  // A PDB goes to restorePDB directly: FragUtil::load cannot say "no unit cell", and a
  // CRYST1 record must not turn an X-ray structure into a periodic crystal.
  const bool loaded = ext == "PDB" ? frag.restorePDB(in, 1.0, true, 1, " ", true, false, " ", false)
                                   : util.load(in, ext, 1.0, true);
  if (loaded && frag.numAtoms() > 0) return true;
  // DockFragmentIO clears its error only in read(), so it speaks for this file only
  // when it is a format it handles.
  const bool fragIO = DockFragmentIO::canRead(ext) || DockFragmentIO::isNative(ext);
  if (ext == "CIF") {
    // Two formats share the extension: FragUtil sends a PDBx/mmCIF through
    // MmcifIO and the rest to CifIO, so the message must come from the one
    // that was actually tried (#1415).
    std::ifstream again(path.c_str());
    if (MmcifIO::isMmcif(again)) {
      std::ostringstream pdb;
      if (!MmcifIO::toPdb(again, pdb, why)) return false;
    } else if (!CifIO::lastError().empty()) {
      why = CifIO::lastError();
      return false;
    }
  }
  if (fragIO && !DockFragmentIO::lastError().empty()) why = DockFragmentIO::lastError();
  else why = "no atoms could be read from " + path +
             " (the ." + ext + " format may not be one ECCE reads)";
  return false;
}

static void appendExt(std::string& mask, const std::string& low)
{
  std::string up = low;
  for (char& c : up) c = (char)std::toupper((unsigned char)c);
  if (!mask.empty()) mask += ';';
  mask += "*." + low;
  if (up != low) mask += ";*." + up;
}

wxString DockSetupDialog::wildcard()
{
  // Native formats come first in fixed order; Open Babel's ~140 extra formats
  // get their own entry only when obabel is installed, as in the Builder.
  static const char *const kNative[] = {
    "pdb", "ent", "sdf", "mol", "mol2", "pdbqt",
    "xyz", "cif", "mvm", "car", "gro"
  };
  std::set<std::string> seen;
  std::string nativeMask;
  for (const char *ext : kNative) {
    seen.insert(ext);
    appendExt(nativeMask, ext);
  }
  std::string obMask;
  for (const std::string& fmt : DockObabel::readFormats()) {
    std::string low = fmt;
    for (char& c : low) c = (char)std::tolower((unsigned char)c);
    if (low.empty() || low.find_first_of(" \t\r\n;|*") != std::string::npos) continue;
    if (!seen.insert(low).second) continue;
    appendExt(obMask, low);
  }
  std::string filter = "Structures|" + nativeMask;
  if (!obMask.empty()) filter += "|Other formats (Open Babel)|" + obMask;
  filter += "|All files|*";
  return wxString::FromUTF8(filter.c_str());
}

void DockSetupDialog::openFile(bool receptor)
{
  wxString path;
  if (!ecceLocalFile(this, receptor ? _("Open receptor") : _("Open ligand"),
                     wildcard(),
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST,
                     receptor ? "DockSetupReceptor" : "DockSetupLigand", path))
    return;
  storeFile(path.utf8_str().data(), receptor);
}

// A file written beside the structure for as long as it is being read.
namespace {
struct TempPdb
{
  std::string path;
  ~TempPdb() { if (!path.empty()) wxRemoveFile(wxString::FromUTF8(path.c_str())); }
};
}

// A file is the same file only if its size and time are unchanged too: a
// student who fixes a file and opens it again must get what the file says now.
std::string DockSetupDialog::fileKey(const std::string& path)
{
  const wxFileName fn(wxString::FromUTF8(path.c_str()));
  wxDateTime when;
  if (!fn.GetTimes(0, &when, 0)) return path + "|?";
  return path + "|" + std::to_string(fn.GetSize().GetValue()) +
         "|" + std::to_string((long long)when.GetTicks());
}

void DockSetupDialog::discardStored()
{
  // Open File... has to write each structure into the project: one outside it
  // has no name and no thumbnail for the pickers.  Nothing else can refer to
  // them yet -- this dialog is modal, and a calculation is only made when it
  // is left with Create -- so Cancel takes them all back (#1416).  One that
  // will not go stays, and stays reported, so the tree shows what is there.
  std::vector<std::string> urls;
  urls.swap(p_storedUrls);
  for (size_t i = urls.size(); i-- > 0; ) {
    Resource *r = EDSIFactory::getResource(EcceURL(urls[i]));
    if (!r || !r->remove()) p_storedUrls.push_back(urls[i]);
  }
  p_byFile.clear();
}

bool DockSetupDialog::storeFile(const std::string& origPath, bool receptor)
{
  const wxFileName fn(wxString::FromUTF8(origPath.c_str()));
  // wxFileName splits at the last dot, so ".4hhb.pdb" has the name ".4hhb" and
  // a bare ".pdb" has none at all; storeStructure makes a usable name of either.
  const std::string stem = fn.GetName().utf8_str().data();
  std::string ext = fn.GetExt().Lower().utf8_str().data();
  std::string path = origPath;
  std::string why;
  bool converted = false;
  const std::string key = fileKey(origPath);
  // A PDBx/mmCIF becomes a PDB file first, so that the receptor/ligand split,
  // the alternate-conformation count and the residues all work from it exactly
  // as they do for the PDB the RCSB offers for the same entry (#1415).
  TempPdb temp;
  if (ext == "cif") {
    std::ifstream cif(origPath.c_str());
    if (MmcifIO::isMmcif(cif)) {
      // CreateTempFileName creates the file itself, with no one else able to
      // slip a symlink in between; the name it gives is used as it stands, so
      // readStructure is told the type instead of reading it off the name.
      wxFile held;
      temp.path = wxFileName::CreateTempFileName("ecce-mmcif", &held).utf8_str().data();
      held.Close();
      std::ofstream out(temp.path.c_str(), std::ios::trunc);
      if (temp.path.empty() || !out || !MmcifIO::toPdb(cif, out, why)) {
        if (why.empty()) why = "the PDBx/mmCIF file could not be converted";
        fail(why);
        return false;
      }
      out.close();
      path = temp.path;
      ext = "pdb";
      converted = true;
    }
  }
  Fragment frag;
  if (!readStructure(path, frag, why, converted ? "PDB" : "")) { fail(why); return false; }
  std::string altNote;
  if (ext == "pdb" || ext == "ent") {
    const int alt = alternateConformationAtoms(path);
    if (alt > 0)
      altNote = std::to_string(alt) + " atoms in alternate conformations were not used.";
  }

  bool splitAsked = false;
  if (ext == "pdb" || ext == "ent") {
    DockSetupCalc::Complex c = DockSetupCalc::splitComplex(path);
    // A complex opened as the ligand would be stored whole, protein included.
    if (!receptor && c.found) {
      fail("this file holds a protein as well as a ligand. Open it with the Receptor "
           "button, which splits it into receptor and ligand.");
      return false;
    }
    if (receptor && c.found) {
      splitAsked = true;
      int ans = wxID_NO;
      if (p_splitAnswer == "yes") ans = wxID_YES;
      else if (p_splitAnswer.empty()) {
        // The warnings name the ligand that was chosen; "no ligand at all" means the
        // choice is probably wrong, so Yes is not the default then.
        wxString msg = _("This file holds a protein and a ligand.");
        bool doubtful = false;
        for (const std::string& w : c.warnings) {
          msg += "\n\n" + wxString::FromUTF8(w.c_str());
          if (w.find("no ligand at all") != std::string::npos) doubtful = true;
        }
        msg += "\n\n" + _("Use them as receptor and ligand?");
        wxMessageDialog q(this, msg, _("Docking set-up"),
                          wxYES_NO | (doubtful ? wxNO_DEFAULT : wxYES_DEFAULT));
        ans = q.ShowModal();
      }
      if (ans == wxID_YES) {
        //  Every other copy of the same ligand residue stays in the receptor
        //  unless it is taken out: it is reported as a contacting residue and
        //  it fills a second copy of the site.  Removing them is the
        //  recommendation, but a student may mean to keep one, so this asks
        //  rather than decides (#1444).
        std::string receptorPdb = c.receptorPdb;
        bool dropped = false;
        if (!c.copies.empty() && !c.receptorPdbNoCopies.empty()) {
          //  Only "yes" and "no" are answers; anything else is the test
          //  hook's mistake and must not quietly change the receptor.
          int drop = p_copiesAnswer == "yes" ? wxID_YES : wxID_NO;
          if (p_copiesAnswer.empty()) {
            wxString msg = wxString::Format(
                _("The receptor still holds %d other cop%s of the same ligand:"),
                (int)c.copies.size(), c.copies.size() == 1 ? "y" : "ies");
            //  A capsid can hold dozens; the dialog has no scrollbar, so the
            //  list is cut and counted rather than pushing the buttons off
            //  the screen.
            const size_t show = std::min<size_t>(c.copies.size(), 8);
            for (size_t i = 0; i < show; i++)
              msg += "\n    " + wxString::FromUTF8(c.copies[i].c_str());
            if (show < c.copies.size())
              msg += wxString::Format("\n    ... and %d more",
                                      (int)(c.copies.size() - show));
            msg += "\n\n" + _("A copy left in the receptor is reported as a "
                               "contacting residue and fills a second copy of "
                               "the site.  Remove them (recommended)?");
            wxMessageDialog q(this, msg, _("Docking set-up"),
                              wxYES_NO | wxYES_DEFAULT);
            drop = q.ShowModal();
          }
          if (drop == wxID_YES) receptorPdb = c.receptorPdbNoCopies;
          dropped = drop == wxID_YES;
        }
        //  The answer about the other copies belongs in the key, and it has
        //  to be the answer actually given: keying on "ask" made the second
        //  opening of the same file reuse the first answer without asking
        //  (#1444).
        const std::string splitKey = key + "|split|" + (dropped ? "yes" : "no");
        // The same file, split and answered the same way, is already here.
        std::map<std::string, std::vector<std::string> >::iterator had =
            p_byFile.find(splitKey);
        if (had != p_byFile.end() && had->second.size() == 2) {
          fill(had->second[0], had->second[1]);
          refresh();
          return true;
        }
        Fragment rec, lig;
        std::istringstream rs(receptorPdb), ls(c.ligandPdb);
        // Both halves bonded: a receptor stored without bonds is drawn as bare
        // crosses and never gets them back (#1419).
        if (!rec.restorePDB(rs, 1.0, true, 1, " ", true, false, " ", false) ||
            !lig.restorePDB(ls, 1.0, true, 1, " ", true, false, " ", false)) {
          fail("the protein and ligand could not be separated");
          return false;
        }
        const std::string ru = DockSetupCalc::storeStructure(p_folder, stem + "-receptor", rec, why);
        if (ru.empty()) { fail(why); return false; }
        p_storedUrls.push_back(ru);
        const std::string lu = DockSetupCalc::storeStructure(p_folder, stem + "-ligand", lig, why);
        if (lu.empty()) {
          // Roll back the receptor so a failed split does not leave half a pair behind.
          Resource *r = EDSIFactory::getResource(EcceURL(ru));
          if (r && r->remove()) p_storedUrls.pop_back();
          fail(why);
          return false;
        }
        p_storedUrls.push_back(lu);
        p_byFile[splitKey].assign(1, ru);
        p_byFile[splitKey].push_back(lu);
        p_notes[ru] = altNote;
        fill(ru, lu);
        refresh();
        return true;
      }
    }
  }
  std::vector<std::string>& whole = p_byFile[key + "|whole"];
  if (whole.empty()) {
    const std::string u = DockSetupCalc::storeStructure(p_folder, stem, frag, why);
    if (u.empty()) { p_byFile.erase(key + "|whole"); fail(why); return false; }
    p_storedUrls.push_back(u);
    whole.push_back(u);
  }
  const std::string url = whole[0];
  // Unusual rather than wrong, so a warning and not a refusal.
  if (receptor && !splitAsked && !DockSetup::looksLikeProtein(frag)) {
    if (!altNote.empty()) altNote += " ";
    altNote += "Warning: this file does not look like a protein.";
  }
  p_notes[url] = altNote;
  fill(receptor ? url : "", receptor ? "" : url);
  refresh();
  return true;
}

std::string DockSetupDialog::info() const
{
  const int r = p_receptor->GetSelection(), l = p_ligand->GetSelection();
  const int n = (int)p_items.size();
  //  ratoms: how big the receptor actually is, which is what says whether the
  //  other copies of the ligand were taken out of it (#1444).
  std::string ratoms = "-";
  if (!receptorUrl().empty()) {
    std::string rn, why;
    try {
      std::unique_ptr<Fragment> f(Series::structure(receptorUrl(), "", rn, why));
      if (f) ratoms = std::to_string(f->numAtoms());
    } catch (...) { ratoms = "?"; }
  }
  return "receptor=" + (r > 0 && r <= n ? p_items[r - 1].name : std::string("-")) +
         " ligand=" + (l > 0 && l <= n ? p_items[l - 1].name : std::string("-")) +
         " items=" + std::to_string(p_items.size()) +
         " ok=" + (FindWindow(wxID_OK)->IsEnabled() ? "1" : "0") +
         " ratoms=" + ratoms +
         " name=" + calcName();
}

std::string DockSetupDialog::receptorUrl() const
{
  // Item 0 is "(choose)"; the pickers can hold it before p_items is filled.
  const int i = p_receptor->GetSelection();
  return i > 0 && i <= (int)p_items.size() ? p_items[i - 1].url : std::string();
}

std::string DockSetupDialog::ligandUrl() const
{
  const int i = p_ligand->GetSelection();
  return i > 0 && i <= (int)p_items.size() ? p_items[i - 1].url : std::string();
}

std::string DockSetupDialog::calcName() const { return p_name->GetValue().ToStdString(); }

void DockSetupDialog::testSetName(const std::string& n)
{
  p_name->SetValue(wxString::FromUTF8(n.c_str()));
  showName();
}

void DockSetupDialog::OnChange(wxCommandEvent&) { refresh(); }
void DockSetupDialog::OnName(wxCommandEvent&) { showName(); }

void DockSetupDialog::refresh()
{
  std::string rn, ln, why;
  std::unique_ptr<Fragment> r, l;
  if (!receptorUrl().empty()) r.reset(Series::structure(receptorUrl(), "", rn, why));
  if (!ligandUrl().empty()) l.reset(Series::structure(ligandUrl(), "", ln, why));
  std::string summary = DockSetup::summaryLine(rn, r.get(), ln, l.get());
  //  Waters and missing hydrogens change what Vina scores, and only the
  //  student can decide about them, so they are said here and not acted on
  //  (#1442).
  if (r) {
    const std::string prep = DockSetup::preparationNote(*r, l.get());
    if (!prep.empty()) summary += "\n" + prep;
  }
  std::string last;
  for (const std::string& u : {receptorUrl(), ligandUrl()}) {
    auto n = p_notes.find(u);
    if (u.empty() || n == p_notes.end() || n->second.empty() || n->second == last) continue;
    summary += "\n" + n->second;
    last = n->second;
  }
  //  Kept, because refresh() reads both structures and typing in the Name box
  //  must not do that once per keystroke.
  p_baseSummary = summary;
  p_pickersOk = r && l && receptorUrl() != ligandUrl();
  showName();
}

//  A name already in the folder would be refused by create() after the dialog
//  had closed, leaving the structures it stored and no calculation (#1450):
//  it is said here instead, while it can still be changed.
void DockSetupDialog::showName()
{
  std::string summary = p_baseSummary;
  const std::string name = calcName();
  const bool taken = !name.empty() &&
                     EDSIFactory::getResource(p_folder.getChild(name)) != 0;
  if (name.empty())
    summary += "\nGive the calculation a name.";
  else if (taken)
    summary += "\nThis project already has " + name +
               ": give the calculation another name.";
  p_summary->SetLabel(wxString::FromUTF8(summary.c_str()));
  // Wrap, or a long pair of names pushes the ligand's atom count and net
  // charge past the edge -- and that is what says the split took the right
  // molecule.  Grow only: the dialog must not resize under the pointer.
  p_summary->Wrap(p_summary->GetParent()->GetClientSize().x - 20);
  FindWindow(wxID_OK)->Enable(p_pickersOk && !name.empty() && !taken);
  Layout();
  const wxSize best = GetBestSize(), now = GetSize();
  if (best.y > now.y) SetSize(wxSize(now.x, best.y));
}
