// For compilers that support precompilation, includes "wx/wxprec.h".
#include <wx/collpane.h>
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <fstream>
#include <memory>
#include <sstream>
  using std::ifstream;
  using std::ofstream;

#include "util/Ecce.H"
#include "util/Spawn.H"
#include "util/IOException.H"
#include "util/JMSMessage.H"
#include "util/SFile.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/GromacsPrepareModel.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"

#include <algorithm>
#include <cmath>
#include <wx/display.h>
#include "wxgui/ewxButton.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxNotebook.H"
#include "wxgui/GromacsInputsPanel.H"
#include "wxgui/GromacsRunPanel.H"
#include "wxgui/GromacsPreparePanel.H"
#include "wxgui/WindowShot.H"
#include "wxgui/WxFeedback.H"
#include "wxgui/WxJMSListener.H"
#include "wxgui/WxJMSMessageDispatch.H"

#include "GmxPrepare.H"

// The recipe's generator is fixed here, not read from the code's
// TaskInputGenerator, which is the .mdp's (md.gmxtask).
static const char *RECIPE_GENERATOR = "md.gmxprep";
static const char *RECIPE_NAME = "gromacs.gmxprep";


GmxPrepare::GmxPrepare() : MDEdBase(), WxJMSListener(), p_panel(0), p_scroll(0)
{
   constructor();
}

GmxPrepare::GmxPrepare( wxWindow* parent, wxWindowID id, const wxString& caption,
      const wxPoint& pos, const wxSize& size, long style )
: MDEdBase(parent, id, caption, pos, size, style), WxJMSListener(), p_panel(0), p_scroll(0)
{
   constructor();
}


string GmxPrepare::getAppName() const
{
   return GMXPREPARE;
}

string GmxPrepare::getTitle() const
{
   return "GROMACS MD Prepare";
}

void GmxPrepare::constructor()
{
   initializeMessaging();
   MDEdBase::constructor();

   // MDEdBase added the Inputs page of the other GROMACS editors; a Prepare
   // makes the topology and structure that page attaches.
   if (p_gmxInputs != 0) {
      for (size_t i = 0; i < p_pages.size(); i++) {
         if (p_pages[i].win == p_gmxInputs->GetParent()) {
            p_pages.erase(p_pages.begin() + i);
            break;
         }
      }
      p_gmxInputs->GetParent()->Destroy();
      p_gmxInputs = 0;
   }
   if (p_gmxRun != 0) {
      for (size_t i = 0; i < p_pages.size(); i++) {
         if (p_pages[i].win == p_gmxRun->GetParent()) {
            p_pages.erase(p_pages.begin() + i);
            break;
         }
      }
      p_gmxRun->GetParent()->Destroy();
      p_gmxRun = 0;
   }
   SetTitle(wxString::FromUTF8(("ECCE " + getTitle()).c_str()));

   if (p_verify != 0) {
      p_verify->Show();
      p_verify->GetParent()->Layout();
   }
   // The base fitted the window to its content; keep it on the screen (the
   // page then scrolls) and let it shrink below that.
   if (p_scroll != 0) {
      int idx = wxDisplay::GetFromWindow(this);
      wxRect area = wxDisplay(idx == wxNOT_FOUND ? 0 : idx).GetClientArea();
      int over = GetSize().y - (area.height - 60);
      if (over > 0) {
         wxSize m = p_scroll->GetMinSize();
         p_scroll->SetMinSize(wxSize(m.x, std::max(300, m.y - over)));
         Fit();
      }
   }
   SetMinSize(wxSize(420, 320));
}


void GmxPrepare::initializeModel()
{
   p_isGromacs = true;
   p_model = new GromacsPrepareModel();
}

GromacsPrepareModel *GmxPrepare::prepModel() const
{
   return dynamic_cast<GromacsPrepareModel*>(p_model);
}

void GmxPrepare::createPanels()
{
   if (p_notebook->GetPageCount() == 0) {
      // The page is taller than a laptop screen with a mineral chosen: it
      // scrolls inside a compact window instead of forcing the window up.
      wxScrolledWindow *scroll = new wxScrolledWindow(p_notebook, wxID_ANY);
      scroll->SetScrollRate(10, 10);
      scroll->SetMinSize(wxSize(700, 420));
      p_panel = new GromacsPreparePanel(this, scroll);
      wxBoxSizer *fill = new wxBoxSizer(wxVERTICAL);
      fill->Add(p_panel, 1, wxEXPAND);
      scroll->SetSizer(fill);
      p_panel->setModel(prepModel());
      // The window opens at what the page needs in its current state, with
      // no empty space below; the width is that of the widest state (capped
      // at 60% of the screen) so a change of source does not widen it, and a
      // taller state scrolls.  The constructor trims the height to the screen.
      wxSize best = p_panel->bestSizeAllSources();
      best.y = p_panel->GetSizer()->CalcMin().y;
      int idx = wxDisplay::GetFromWindow(this);
      wxRect area = wxDisplay(idx == wxNOT_FOUND ? 0 : idx).GetClientArea();
      int w = std::min(best.x + 48, std::max(700, area.width * 6 / 10));
      scroll->SetMinSize(wxSize(w, best.y + 8));
      p_scroll = scroll;
      p_notebook->AddPage(scroll, _("System"));
      p_panel->refreshGUI();
      p_notebook->Refresh();
      p_notebook->Layout();
      Layout();
   }
}

void GmxPrepare::refreshGUI()
{
   p_panel->refreshGUI();
}

void GmxPrepare::updateDisabledState(ResourceDescriptor::RUNSTATE state,
                                     bool forceMsg)
{
   MDEdBase::updateDisabledState(state, forceMsg);
   if (p_panel != 0) {
      p_panel->setEditable(state < ResourceDescriptor::STATE_SUBMITTED);
   }
}


void GmxPrepare::setContext(const string& url)
{
   wxBusyCursor busy;
   ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_CREATED;

   if (p_model->getUrl() == url) return;
   MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(EcceURL(url)));
   prepModel()->reset();
   p_model->setUrl(url);

   if (task != 0) {
      try {
         state = task->getState();
         p_feedback->setRunState(state);
         EcceURL turl = task->getURL();
         EDSIServerCentral servers;
         p_feedback->setContextLabel(servers.mapURLtoName(turl));
         p_feedback->setContextURL(turl);

         task->getTaskModel(*p_model);
         p_panel->setContext(url);

         // a new task has no recipe until the defaults are written
         bool have = false;
         vector<string> names = task->getDataFileNames(JCode::PRIMARY_INPUT);
         for (size_t i = 0; i < names.size(); i++)
            if (names[i] == RECIPE_NAME) have = true;
         if (!have) generateInputFile(task);

         updateDisabledState(p_feedback->getRunState(), true);
         p_msgDispatcher->setPollContext(url);
      } catch (...) {
         throw EcceException("Deserialize model failed", WHERE);
      }
   }

   refreshGUI();

   wxMenuBar *menuBar = GetMenuBar();
   if (menuBar) {
      wxMenuItem *item = menuBar->FindItem(ID_MENU_HELP);
      if (item) item->SetItemLabel(wxString::FromUTF8(("on " + getTitle() + "...").c_str()));
   }

   setSaveState(false);
   p_feedback->setEditStatus(state >= ResourceDescriptor::STATE_SUBMITTED
                             ? WxFeedback::READONLY : WxFeedback::EDIT);
}


void GmxPrepare::saveModelAndInputFile(MdTask *task)
{
   if (task == 0) return;
   string why;
   if (!p_panel->validate(why)) {
      p_feedback->setMessage(why, WxFeedback::ERROR);
      return;
   }
   p_panel->dropBuiltSystem();
   task->setTaskModel(p_model);
   setSaveState(false);
   if (p_feedback->getRunState() == ResourceDescriptor::STATE_READY) {
      generateInputFile(task);
   }
}


/**
 * The model through md.gmxprep, stored as the task's gromacs.gmxprep.
 * @throw IOException with md.gmxprep's own message if it refuses a value.
 */
string GmxPrepare::recipeText(MdTask *task)
{
   SFile *tmpModel = TempStorage::getTempFile();
   ofstream outfile(tmpModel->path().c_str());
   outfile << task->serializeModel(p_model);
   outfile.close();

   SFile *tmpInput = TempStorage::getTempFile();
   Spawn::Options o;
   o.inputFile = tmpModel->path();
   o.outputFile = tmpInput->path();
   o.err = Spawn::CAPTURE;
   const Spawn::Result run = Spawn::run(
      Spawn::script(Ecce::codeFile(Ecce::CodeParsers, RECIPE_GENERATOR)), o);
   const int istatus = run.status;
   string err, recipe;
   if (istatus != 0) {
      for (char c : run.err) if (c != '\r') err += c;
   } else {
      ifstream ifs(tmpInput->path().c_str());
      std::ostringstream rs;
      rs << ifs.rdbuf();
      recipe = rs.str();
   }

   SFile *tmps[] = { tmpModel, tmpInput };
   for (int i = 0; i < 2; i++) { tmps[i]->remove(); delete tmps[i]; }

   if (istatus != 0) {
      throw IOException("Input file generation failed. " + err, WHERE);
   }
   return recipe;
}


void GmxPrepare::generateInputFile(MdTask *task)
{
   std::istringstream ifs(recipeText(task));
   if (task->putInputFile(RECIPE_NAME, &ifs)) {
      task->setState(ResourceDescriptor::STATE_READY);
      setRunState(ResourceDescriptor::STATE_READY);
   } else {
      p_feedback->setMessage("Failed to save input file", WxFeedback::ERROR);
   }
}


string GmxPrepare::inputText(MdTask *task)
{
   return recipeText(task);
}

//  The code's first input is an .mdp: under that name the checks would ask for
//  the topology and structure that this task is there to make.
string GmxPrepare::checkName(const JCode&) const
{
   return RECIPE_NAME;
}

void GmxPrepare::stageForCheck(MdTask *task, const string& dir)
{
   const vector<string> names = task->getDataFileNames(JCode::AUXILIARY_INPUT);
   for (size_t i = 0; i < names.size(); i++) {
      std::unique_ptr<istream> is(task->getAnyFile(names[i]));
      std::ofstream out((dir + "/" + names[i]).c_str(), std::ios::binary);
      if (is && is->peek() != EOF) out << is->rdbuf();
   }
   // Launch writes the Builder's structure too when no file is attached.
   Fragment frag;
   if (p_panel != 0 && p_panel->sourceFile().empty() && task->getFragment(frag) &&
       frag.numAtoms() > 0) {
      std::ofstream out((dir + "/builder.pdb").c_str());
      frag.dumpPDB(out);
   }
}


static string recipeValue(const string& recipe, const string& key,
                          const string& dflt)
{
   std::istringstream in(recipe);
   string l;
   while (std::getline(in, l))
      if (l.compare(0, key.size() + 1, key + "=") == 0) return l.substr(key.size() + 1);
   return dflt;
}

// The recipe without the coordinates of a crystal or a packed box, thousands of lines.
static string shortRecipe(const string& recipe)
{
   std::istringstream in(recipe);
   string line, out;
   size_t left = 0;
   while (std::getline(in, line)) {
      if (line.compare(0, 6, "GRO=0 ") == 0) left++;
      else out += line + "\n";
   }
   if (left > 0) out += "# and " + std::to_string(left) + " lines GRO=0 with the coordinates\n";
   return out;
}

// The raw recipe, as the expander at the bottom of the dialog shows it.
string GmxPrepare::verifyRecipeText()
{
   MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
   if (task == 0) return "No task is open.";
   try {
      return shortRecipe(recipeText(task));
   } catch (IOException& e) {
      return e.what();
   }
}

string GmxPrepare::verifyText()
{
   MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
   if (task == 0) return "No task is open.";
   string recipe;
   try {
      recipe = shortRecipe(recipeText(task));
   } catch (IOException& e) {
      return e.what();
   }
   GromacsPrepareModel *m = prepModel();
   const bool minff = m->source() == "minff";
   // the Builder's whole structure (#1140): its water and ions are kept
   const bool sys = minff && m->minffStructure() == "builder";
   const bool water = !sys && (!minff || m->boxDistance() > 0);
   const string w = m->waterModel();
   if (m->source() == "box")
      // the amounts, the edge and the topology are lines of the recipe below
      return "Source:      Box of molecules\n"
             "Force field: " + m->forceField() + " (not used by Lennard-Jones atoms alone)\n"
             "Water model: " + w + "\n\n"
             "The molecules are packed on this computer at launch, ions first and water "
             "last, and the job starts from their coordinates (above 100000 atoms gmx "
             "insert-molecules packs them in the job). A crystal is placed instead, and gmx "
             "solvate puts water round it when asked for. genion only if a molecule "
             "of your own leaves a charge and there is water to replace.\n\nRecipe:\n\n" + recipe;
   if (m->source() == "built")
      return "Source:      " + p_panel->sourceLabel() + "\n\n" +
             (m->builtText().empty() ? string("Nothing has been built yet: press Build on the System page.\n")
                                     : m->builtText()) +
             "\nThe system was built on this computer. The job takes it as it is (no pdb2gmx, "
             "solvate or genion) and checks it with gmx grompp.\n\nRecipe:\n\n" + recipe;
   string wbox = "spc216.gro";
   if (w == "tip4p" || w == "tip4pew" || w == "opc" || w == "tip4p-fb") wbox = "tip4p.gro";
   else if (w == "tip5p") wbox = "tip5p.gro";
   char num[64];
   std::ostringstream o;

   {
      string src;
      if (minff) {
         src = string("Mineral, ") + (m->mineralForceField() == "clayff" ? "ClayFF" : "MINFF");
         if (!m->minffMineral().empty()) src += ": " + m->minffMineral();
         if (!m->minffVariant().empty()) src += " (" + m->minffVariant() + ")";
         if (sys) src += ", the Builder's structure with its water and ions";
         else if (!m->minffReplicate().empty()) src += ", repeat " + m->minffReplicate();
      } else {
         src = p_panel != 0 && !p_panel->sourceFile().empty()
                  ? "Structure from the file " + p_panel->sourceFile()
                  : "Structure from the Builder";
      }
      string ff = minff ? (m->mineralForceField() == "clayff" ? "ClayFF" : "MINFF (min.ff)")
                        : m->forceField();
      char d[64];
      string box;
      snprintf(d, sizeof d, "%g", m->boxDistance());
      if (sys)
         box = "the structure's cell, kept; no water layer";
      else if (minff)
         box = water ? string("unit cell kept; c lengthened by a ") + d + " nm water layer"
                     : "unit cell kept, no water layer";
      else
         box = (m->boxSize().empty() ? m->boxType() + ", " + d + " nm from the solute"
                                     : "rectangular, " + m->boxSize() + " nm") +
               (m->boxCenter().empty() ? "" : ", solute centred at " + m->boxCenter() + " nm");
      string ions;
      if (sys) {
         ions = "those in the structure; genion only if its total charge is not 0"
                " (with " + m->positiveIon() + "/" + m->negativeIon() + ")";
      } else if (!water) {
         ions = "none (no solvent to replace)";
      } else {
         if (m->neutralise()) ions = "neutralise with " + m->positiveIon() + "+/" + m->negativeIon() + "-";
         if (m->ionConcentration() > 0) {
            snprintf(d, sizeof d, "%g", m->ionConcentration());
            ions += string(ions.empty() ? "" : ", ") + "salt at " + d + " mol/l";
         }
         if (ions.empty()) ions = "none (neutralising off, salt 0)";
      }
      o << "Source:      " << src << "\n"
        << "Force field: " << ff << "\n"
        << "Water model: " << (water || sys ? w : string("none")) << "\n"
        << "Box:         " << box << "\n"
        << "Ions:        " << ions << "\n";
      if (!minff)
         o << "Hydrogens:   " << (m->ignoreHydrogens() ? "those in the structure are ignored and rebuilt" : "taken from the structure")
           << (m->mergeChains() ? "; chains merged" : "") << "\n";
   }
   o << "\nCommands, in order, run in the job's own directory with the gmx "
        "found on the compute machine:\n\n";
   if (minff) {
      o << "1. (mineral) the topology and structure built here are used as "
           "they are: topol.top, step1.gro\n";
   } else {
      o << "1. gmx pdb2gmx -f <structure.pdb> -ff " << m->forceField()
        << " -water " << w << (m->ignoreHydrogens() ? " -ignh" : "")
        << (m->mergeChains() ? " -merge all" : "")
        << " -o step1.gro -p topol.top -i posre.itp\n";
   }
   if (minff) {
      snprintf(num, sizeof num, "%g", m->boxDistance());
      o << "2. the cell is kept; c is lengthened by the water layer ("
        << (water ? num : "none") << " nm)\n";
   } else {
      snprintf(num, sizeof num, "%g", m->boxDistance());
      o << "2. gmx editconf -f step1.gro -o step2.gro -c"
        << (m->boxCenter().empty() ? "" : " -center " + m->boxCenter())
        << (m->boxSize().empty() ? " -bt " + m->boxType() + " -d " + num
                                 : " -bt triclinic -box " + m->boxSize())
        << "\n";
   }
   if (water) {
      o << "3. gmx solvate -cp step2.gro -cs " << wbox
        << " -o step3.gro -p topol.top\n";
   } else if (sys) {
      o << "3. the structure's own water is kept: no gmx solvate\n";
   } else {
      o << "3. no water layer: step2.gro is used as it is\n";
   }

   // genion's cut-off, as gensub works it out: 1 nm, or for a mineral at
   // most 0.5 nm and what its cell holds.
   string rc = "1.0", periodic;
   if (minff) {
      double v[3][3];
      double lim = 0.5;
      if (p_panel != 0 && p_panel->cellVectors(v)) {
         for (int i = 0; i < 3; i++) {
            lim = std::min(lim, 0.5 * std::sqrt(v[i][0]*v[i][0] + v[i][1]*v[i][1] + v[i][2]*v[i][2]));
            lim = std::min(lim, v[i][i]);
         }
         snprintf(num, sizeof num, "%.3f", int(lim / 1.05 * 980) / 1000.0);
         rc = num;
      } else {
         rc = "0.5 (the mineral has not been built here yet)";
      }
      periodic = "periodic-molecules = yes\n";
   }
   o << "4. gmx grompp -f ions.mdp -c step3.gro -p topol.top -o ions.tpr\n";
   if (water && !m->neutralise() && m->ionConcentration() <= 0) {
      o << "   (neutralising is off and the salt concentration is 0: no ions are added;"
           " the net charge stays as it is)\n";
   } else if (water) {
      snprintf(num, sizeof num, "%g", m->ionConcentration());
      o << "   echo SOL | gmx genion -s ions.tpr -o ion.gro -p topol.top -pname "
        << m->positiveIon() << " -pq " << recipeValue(recipe, "PQ", "1")
        << " -nname " << m->negativeIon() << (m->neutralise() ? " -neutral" : "")
        << (m->ionConcentration() > 0 ? string(" -conc ") + num : string());
      if (m->ionMinDistance() != 0.6) {
         snprintf(num, sizeof num, "%g", m->ionMinDistance());
         o << " -rmin " << num;
      }
      o << "\n";
   } else {
      o << "   (no solvent to replace with ions: the mineral's charge is left as it is)\n";
   }
   o << "5. gmx editconf -f <system>_<calculation>.gro -o chemsys.pdb\n"
     << "\nions.mdp, which grompp reads in step 4:\n\n"
     << "integrator = steep\nnsteps = 0\ncutoff-scheme = Verlet\n"
        "coulombtype = cutoff\nrcoulomb = " << rc << "\nrvdw = " << rc
     << "\npbc = xyz\n" << periodic;
   return o.str();
}


// The input files the job gets, with their sizes, and for a mineral the
// start of its topology.  Names are as stored with the task (include
// folders flat, <folder>__SLASH__<file>).
string GmxPrepare::verifyFilesText()
{
   MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
   if (task == 0) return "No task is open.";
   vector<string> names = task->getDataFileNames(JCode::PRIMARY_INPUT);
   vector<string> aux = task->getDataFileNames(JCode::AUXILIARY_INPUT);
   names.insert(names.end(), aux.begin(), aux.end());
   std::ostringstream o;
   o << "Files staged in the job directory (name, size):\n\n";
   // Include folders are stored flat as <folder>__SLASH__<file>.
   vector<string> shown = names;
   for (size_t i = 0; i < shown.size(); i++)
      for (size_t k; (k = shown[i].find("__SLASH__")) != string::npos;)
         shown[i].replace(k, 9, "/");
   size_t width = 0;
   for (size_t i = 0; i < shown.size(); i++) width = std::max(width, shown[i].size());
   string topology;
   for (size_t i = 0; i < names.size(); i++) {
      istream *is = task->getAnyFile(names[i]);
      long size = 0;
      string head;
      if (is != 0) {
         char buf[4096];
         while (is->read(buf, sizeof buf) || is->gcount() > 0) {
            if (names[i] == "topol.gmxmin" && head.size() < 4000)
               head.append(buf, is->gcount());
            size += is->gcount();
         }
         delete is;
      }
      if (names[i] == "topol.gmxmin") topology = head;
      char line[64];
      if (size >= 1024 * 1024) snprintf(line, sizeof line, "  %7.1f MB", size / 1048576.0);
      else if (size >= 1024) snprintf(line, sizeof line, "  %7.1f kB", size / 1024.0);
      else snprintf(line, sizeof line, "  %7ld bytes", size);
      o << "  " << shown[i] << string(width - shown[i].size(), ' ') << line << "\n";
   }
   if (prepModel()->source() != "minff" && prepModel()->source() != "built" && p_panel->sourceFile().empty())
      o << "  <system>.pdb: the Builder's structure, written when the job is launched\n";
   if (names.empty()) o << "  (none yet)\n";
   if (!topology.empty()) {
      o << "\nThe topology that was built (topol.gmxmin), first lines:\n\n";
      std::istringstream in(topology);
      string l;
      for (int n = 0; n < 25 && std::getline(in, l); n++) o << "  " << l << "\n";
   }
   return o.str();
}


// Upper pane: what will run. Lower pane: what it will be given. The raw
// recipe sits in a closed expander.
wxDialog *GmxPrepare::makeVerifyDialog()
{
   wxDialog *dlg = new wxDialog(this, wxID_ANY, _("Verify GROMACS Prepare"),
                                wxDefaultPosition, wxSize(760, 680),
                                wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
   wxBoxSizer *col = new wxBoxSizer(wxVERTICAL);
   wxStaticText *h0 = new wxStaticText(dlg, wxID_ANY, _("Checks"));
   h0->SetFont(h0->GetFont().Bold());
   col->Add(h0, 0, wxLEFT | wxTOP, 8);
   std::shared_ptr<RemoteInputCheck::Staged> staged;
   wxTextCtrl *checks = new wxTextCtrl(dlg, wxID_ANY,
       wxString::FromUTF8(checkText(&staged).c_str()), wxDefaultPosition,
       wxSize(-1, 90), wxTE_MULTILINE | wxTE_READONLY | wxTE_BESTWRAP);
   checks->SetName("verify-checks");
   checks->SetInsertionPoint(0);
   col->Add(checks, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
   if (wxWindow *row = makeRemoteCheck(dlg, checks, staged))
      col->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
   const wxFont mono(wxFontInfo().Family(wxFONTFAMILY_TELETYPE));
   const long style = wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP;
   col->Add(new wxStaticText(dlg, wxID_ANY,
       _("No job is started from here; below the checks is what Launch will stage and run.")),
       0, wxLEFT | wxRIGHT | wxTOP, 8);
   wxStaticText *h1 = new wxStaticText(dlg, wxID_ANY, _("What will run"));
   h1->SetFont(h1->GetFont().Bold());
   col->Add(h1, 0, wxLEFT | wxTOP, 8);
   wxTextCtrl *upper = new wxTextCtrl(dlg, wxID_ANY,
       wxString::FromUTF8(verifyText().c_str()), wxDefaultPosition,
       wxSize(-1, 260), style);
   upper->SetFont(mono);
   upper->SetName("verify-upper");
   upper->SetInsertionPoint(0);
   upper->ShowPosition(0);
   col->Add(upper, 3, wxEXPAND | wxALL, 8);
   wxStaticText *h2 = new wxStaticText(dlg, wxID_ANY, _("Input files"));
   h2->SetFont(h2->GetFont().Bold());
   col->Add(h2, 0, wxLEFT, 8);
   wxTextCtrl *lower = new wxTextCtrl(dlg, wxID_ANY,
       wxString::FromUTF8(verifyFilesText().c_str()), wxDefaultPosition,
       wxSize(-1, 160), style);
   lower->SetFont(mono);
   lower->SetName("verify-lower");
   lower->SetInsertionPoint(0);
   lower->ShowPosition(0);
   col->Add(lower, 2, wxEXPAND | wxALL, 8);
   wxCollapsiblePane *raw = new wxCollapsiblePane(dlg, wxID_ANY, _("Recipe as stored (gromacs.gmxprep)"));
   raw->SetName("verify-recipe-pane");
   wxTextCtrl *rt = new wxTextCtrl(raw->GetPane(), wxID_ANY,
       wxString::FromUTF8(verifyRecipeText().c_str()), wxDefaultPosition,
       wxSize(-1, 140), style);
   rt->SetFont(mono);
   rt->SetName("verify-recipe");
   wxBoxSizer *rs = new wxBoxSizer(wxVERTICAL);
   rs->Add(rt, 1, wxEXPAND | wxTOP, 4);
   raw->GetPane()->SetSizer(rs);
   raw->Bind(wxEVT_COLLAPSIBLEPANE_CHANGED, [dlg](wxCollapsiblePaneEvent&) {
      dlg->Layout();
   });
   col->Add(raw, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);
   col->Add(dlg->CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, 8);
   dlg->SetSizer(col);
   dlg->SetEscapeId(wxID_CLOSE);
   dlg->Layout();
   return dlg;
}


void GmxPrepare::OnVerifyClick(wxCommandEvent&)
{
   wxDialog *dlg = makeVerifyDialog();
   dlg->ShowModal();
   dlg->Destroy();
}


// Test hook: build the dialog, show it, report the size and text of each
// pane, optionally save a picture, and close it.
string GmxPrepare::verifyDialogReport(const string& png)
{
   wxDialog *dlg = makeVerifyDialog();
   dlg->Show();
   for (int i = 0; i < 6; i++) wxYield();
   wxTextCtrl *u = dynamic_cast<wxTextCtrl*>(dlg->FindWindow("verify-upper"));
   wxTextCtrl *l = dynamic_cast<wxTextCtrl*>(dlg->FindWindow("verify-lower"));
   char b[200];
   snprintf(b, sizeof b, "upper %d x %d chars %d | lower %d x %d chars %d | shown %d",
            u ? u->GetSize().x : 0, u ? u->GetSize().y : 0, u ? (int)u->GetValue().size() : 0,
            l ? l->GetSize().x : 0, l ? l->GetSize().y : 0, l ? (int)l->GetValue().size() : 0,
            dlg->IsShown() ? 1 : 0);
   string out = b;
   if (!png.empty())
      out += ecceWindowShot(dlg, wxString::FromUTF8(png.c_str())) ? " | saved" : " | not saved";
   dlg->Destroy();
   return out;
}


void GmxPrepare::resetPanel()
{
   ewxMessageDialog prompt(this, "Are you sure you want to reset the panel?",
                           "ECCE Reset Panel", wxYES_NO);
   if (prompt.ShowModal() == wxID_YES) {
      prepModel()->reset();
      refreshGUI();
      setSaveState(true);
   }
}

void GmxPrepare::OnButtonResetaClick(wxCommandEvent&)
{
   resetPanel();
}


/**
 * set <field> <value>   as a person would: ff water ignh merge box dist conc
 *                       pname structure (builder or a PDB path)
 * verifyfiles           the Verify dialog's lower pane (input files), lines joined by " | "
 * verifychecks          the Verify dialog's Checks pane, on one line
 * verifydialog [PNG]     opens the Verify dialog, reports its two panes, closes it
 * cellwarning           the cut-off warning for the built mineral cell
 * mcelldir               where the unit cell's Browse... starts
 * ffchoices             the force field choice, joined by |
 * structureatoms       the atom count of the task's structure (what the Builder opens)
 * fields                the model and the water choices, in words
 * recipe                the stored gromacs.gmxprep, lines joined by " | "
 * model                 the model XML as stored
 */
string GmxPrepare::runTestCommand(const string& line)
{
   string cmd = line.substr(0, line.find(' '));
   string arg = line.size() > cmd.size() + 1 ? line.substr(cmd.size() + 1) : "";
   for (int i = 0; i < 4; i++) { wxYield(); }

   if (cmd == "set") {
      size_t sp = arg.find(' ');
      if (sp == string::npos) return "usage: set <field> <value>";
      string message;
      bool ok = p_panel->testSet(arg.substr(0, sp), arg.substr(sp + 1), message);
      std::replace(message.begin(), message.end(), '\n', ' ');   // one line for each answer
      return ok ? "ok" : "refused: " + message;
   } else if (cmd == "frame") {   // as if the user pulled the window to W H
      int w = 0, h = 0;
      if (std::istringstream(arg) >> w >> h) SetSize(w, h);
      return "ok";
   } else if (cmd == "size") {
      wxScrolledWindow *page = dynamic_cast<wxScrolledWindow*>(p_panel->GetParent());
      wxSize f = GetSize(), c = page ? page->GetClientSize() : wxSize(0, 0),
             v = page ? page->GetVirtualSize() : wxSize(0, 0);
      char b[200];
      snprintf(b, sizeof b, "frame %d %d page %d %d virtual %d %d", f.x, f.y,
               c.x, c.y, v.x, v.y);
      return b;
   } else if (cmd == "fit") {
      // What the page's virtual size is made from: the panel's cached best
      // size, its sizer's fresh minimum, and the size it was given.
      wxScrolledWindow *page = dynamic_cast<wxScrolledWindow*>(p_panel->GetParent());
      wxSize c = page ? page->GetClientSize() : wxSize(0, 0),
             v = page ? page->GetVirtualSize() : wxSize(0, 0),
             best = p_panel->GetBestSize(), need = p_panel->GetSizer()->CalcMin(),
             got = p_panel->GetSize();
      char b[240];
      snprintf(b, sizeof b, "page %d %d virtual %d %d best %d %d need %d %d "
               "panel %d %d", c.x, c.y, v.x, v.y, best.x, best.y, need.x,
               need.y, got.x, got.y);
      return b;
   } else if (cmd == "verify") {
      string text = verifyText(), out, l;
      std::istringstream in(text);
      while (std::getline(in, l)) out += (out.empty() ? "" : " | ") + l;
      return out;
   } else if (cmd == "cellwarning") {
      return p_panel->cellWarning();
   } else if (cmd == "mcelldir") {
      return p_panel->cellStartDir();
   } else if (cmd == "layout") {
      return p_panel->layoutReport();
   } else if (cmd == "verifychecks") {
      string text = checkText();
      std::replace(text.begin(), text.end(), '\n', ' ');
      return text;
   } else if (cmd == "verifydialog") {
      return verifyDialogReport(arg);
   } else if (cmd == "verifyfiles") {
      string text = verifyFilesText(), out, l;
      std::istringstream in(text);
      while (std::getline(in, l)) out += (out.empty() ? "" : " | ") + l;
      return out;
   } else if (cmd == "ffchoices") {
      return p_panel->forceFieldChoices();
   } else if (cmd == "structureatoms") {
      MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
      Fragment frag;
      if (task == 0 || !task->getFragment(frag)) return "no structure";
      return std::to_string(frag.numAtoms());
   } else if (cmd == "fields") {
      return p_panel->summary();
   } else if (cmd == "recipe" || cmd == "model") {
      MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
      if (task == 0) return "no task";
      istream *is = 0;
      std::istringstream xml(task->serializeModel(p_model));
      if (cmd == "recipe") is = task->getDataFile(JCode::PRIMARY_INPUT);
      if (cmd == "recipe" && is == 0) return "no recipe stored";
      istream& in = is ? *is : static_cast<istream&>(xml);
      string l, out;
      while (std::getline(in, l)) out += (out.empty() ? "" : " | ") + l;
      delete is;
      return out;
   }
   return MDEdBase::runTestCommand(line);
}


/**
 * Initialize messaging and subscribe to messages.
 */
void GmxPrepare::initializeMessaging()
{
   // Inititialize messaging.
   p_msgDispatcher = new WxJMSMessageDispatch(getAppName(), true);

   p_msgDispatcher->subscribe("ecce_invoke",
         this, (wxJmsCBFunc)&GmxPrepare::invokeMCB);
   p_msgDispatcher->subscribe("ecce_quit",
         this, (wxJmsCBFunc)&GmxPrepare::quitMCB);
   p_msgDispatcher->subscribe("ecce_identify",
         this, (wxJmsCBFunc)&GmxPrepare::identifyMCB);

   p_msgDispatcher->subscribe("ecce_preferences_states",
         this, (wxJmsCBFunc)&GmxPrepare::statePrefsMCB);
   p_msgDispatcher->subscribe("ecce_preferences_misc",
         this, (wxJmsCBFunc)&GmxPrepare::prefsMCB);

   p_msgDispatcher->subscribe("ecce_url_mol_selection",
         this, (wxJmsCBFunc)&GmxPrepare::molSelectionMCB);

   p_msgDispatcher->subscribe("ecce_url_renamed",
         this, (wxJmsCBFunc)&GmxPrepare::renameMCB, false);
   p_msgDispatcher->subscribe("ecce_url_removed",
         this, (wxJmsCBFunc)&GmxPrepare::removeMCB, false);

   p_msgDispatcher->subscribe("ecce_url_state",
         this, (wxJmsCBFunc)&GmxPrepare::stateMCB, false);

   p_msgDispatcher->subscribe("ecce_auth_changed",
         this, (wxJmsCBFunc)&GmxPrepare::authMCB, false);

   p_msgDispatcher->startSubscriber();
   p_msgDispatcher->registerTopShell(this);
   p_msgDispatcher->notifyReady();
}


void GmxPrepare::invokeMCB(JMSMessage& msg)
{
   _invokeMCB(msg);
}

void GmxPrepare::quitMCB(JMSMessage& msg)
{
  _quitMCB(msg);
}


/**
 * Respond to request for identification.
 * Return tool name and context information.
 *
 */
void GmxPrepare::identifyMCB(JMSMessage& msg)
{
   _identifyMCB(msg);
}


/**
 * Handle the preference change message which indicates a unit family change.
 */
void GmxPrepare::prefsMCB(JMSMessage& msg)
{
   _prefsMCB(msg);
}

/**
 * State has changed.
 */
void GmxPrepare::stateMCB(JMSMessage& msg)
{
   _stateMCB(msg);
}

/**
 *  Selection has changed
 */
void GmxPrepare::molSelectionMCB(JMSMessage& msg)
{
   _molSelectionMCB(msg);
}

/**
 * An object was deleted.
 * If it was our object, clear and disable the gui.
 */
void GmxPrepare::removeMCB(JMSMessage& msg)
{
   _removeMCB(msg);
}

/**
 * An object was renamed.
 * If it was our object, reset variables.
 */
void GmxPrepare::renameMCB(JMSMessage& msg)
{
   _renameMCB(msg);
}

/**
 * State color preferences have changed.
 * Update state icon in feedback area.
 */
void GmxPrepare::statePrefsMCB(JMSMessage& msg)
{
   _statePrefsMCB(msg);
}

/**
 * Authorization cached needs to be updated.
 */
void GmxPrepare::authMCB(JMSMessage& msg)
{
   _authMCB(msg, p_msgDispatcher->getMyID());
}
