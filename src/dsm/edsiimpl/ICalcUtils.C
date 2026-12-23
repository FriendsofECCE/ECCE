///////////////////////////////////////////////////////////////////////////////
// FILENAME: ICalcUtils.C
//
//
// CLASS SYNOPSIS:
// Utility functions on tdat objects that require access to the data server.
// This is here so we don't have weird dependencies between the tdat and
// dsm libraries.
//
// SEE ALSO:
//    
///////////////////////////////////////////////////////////////////////////////
#include <cmath>
#include <map>
#include <set>
#include <stdio.h>

#include <iostream>
using std::cout;
using std::endl;

#include "dsm/ICalcUtils.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/JCode.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"

#include "util/ErrMsg.H"
#include "util/STLUtil.H"

#include "tdat/TTheory.H"
#include "tdat/Fragment.H"

#include "dsm/TGBSConfig.H"
#include "dsm/GBSRules.H"
#include "dsm/IPropCalculation.H"

#include "tdat/PropTable.H"
#include "tdat/PropString.H"
#include "dsm/TGaussianBasisSet.H"
#include "tdat/SlaterBasisSet.H"
#include "tdat/TAtm.H"

#include <sstream>

// Static initialization;
   EDSIServerCentral central;
   EDSIGaussianBasisSetLibrary* ICalcUtils::p_gbsFactory = 
   new EDSIGaussianBasisSetLibrary(central.getDefaultBasisSetLibrary());


namespace {

bool isAtomTag(const string& tag)
{
  TGBSConfigTags sym(tag.c_str());
  return sym.size() > 0 && sym[0] != tag;
}

string stripped(const string& in)
{
  string out = in;
  STLUtil::stripLeadingAndTrailingWhiteSpace(out);
  return out;
}

// A set given to one atom stays with that atom or goes: it is dropped when the
// atom is gone or its element changed, never passed on to another atom.
void dropStaleAtomGroups(Fragment* frag, TGBSConfig* config, string* note)
{
  vector<string> dropped;
  vector<string> severalNote;
  vector<string> keys;
  for (TGBSConfig::iterator it = config->begin(); it != config->end(); ++it)
    if (it->second && isAtomTag(it->first)) keys.push_back(it->first);

  for (const string& key : keys) {
    TGBSGroup *g = config->findGroup(key);
    if (!g) continue;
    TGBSConfigTags sym(key.c_str());
    string element = g->atomElement().empty() ? string(sym[0])
                                              : g->atomElement();
    // atoms with this name
    vector<int> same;
    for (size_t i = 0; i < frag->numAtoms(); i++) {
      TAtm *a = frag->atomRef(i);
      if (a && stripped(a->atomName()) == key) same.push_back((int)i);
    }
    int found = -1;
    if (g->atomIndex() >= 0) {
      // the index is a hint: the atom keeps its name when others are
      // inserted before it
      for (int i : same)
        if (frag->atomRef(i)->atomicSymbol() == element &&
            (found < 0 || i == g->atomIndex())) found = i;
    } else {
      for (int i : same)
        if (frag->atomRef(i)->atomicSymbol() == element) {
          found = i;
          break;
        }
      if (found >= 0 && same.size() > 1) severalNote.push_back(key);
    }
    if (found < 0) {
      dropped.push_back(key);
      config->removeGBSGroup(key);
    } else {
      g->atomIdentity(found, element);
    }
  }
  if (!note) return;
  string msg;
  for (const string& d : dropped)
    msg += (msg.empty() ? "" : " ") + string("The basis set of atom ") + d +
           " was dropped: that atom is gone or is now another element.";
  for (const string& d : severalNote)
    msg += (msg.empty() ? "" : " ") + string("Several atoms are named ") + d +
           "; its basis set was given to the first.";
  if (!msg.empty()) *note = msg;
}

}


/*******************************************************************
 Method : makeConsistent
 Summary: Make consistent does the following:

          1) Changes the config to match the fragment, if it has changed;
	     tries to map the old basis sets onto the new frag elements,
             if possible.
	  2) Removes DFT fittings if the code & theory does not support them.
          3) Removes ECPs if the code does not support them.
          4) Changes coordsys to cartesian if the code does not support
	     spherical.

	  Returns false if still incomplete or inconsistent after the
	  above changes.  If makeConsistent returns false, this
	  means that the config was cleared because it could not be
	  made consistent with the existing code/fragment.  Make
	  consistent will put error messages on the stack.  These
	  messages must be retrieved separately.

	  Note that makeConsistent takes in a reference pointer.
	  This means that the pointer will get changed if a new
	  config is created as a result of this function.  User
	  needs to reset the TGBSConfig after the call to this function.
*******************************************************************/
bool ICalcUtils::makeConsistent
(
  Fragment* frag,
  TGBSConfig*& config,
  const JCode* code,
  TTheory* theory,
  string* note
)
{
  // Verify preconditions:
  EE_ASSERT(frag, EE_FATAL, "Fragment is null!");
  EE_ASSERT(config, EE_FATAL, "Config is null!");
  EE_ASSERT(code, EE_FATAL, "Code is null!");
  EE_ASSERT(theory, EE_FATAL, "Theory is null!");
  bool ret = true;

  // Since we have no way of checking imported basis sets (they only have
  // one group with all unknown basis sets) leave the config as-is if imported
  if (config->name() == "Imported") {
    return true; 
  }

  if (config->type() == TGBSConfig::atom)
    dropStaleAtomGroups(frag, config, note);

  // First see if fragment has changed:
  string fragTag = frag->uniqueTagStr();
  string orderedFragTag; 
  string configTag = config->uniqueTagStr();

  // We need a re-sort hack, because these guys aren't always
  // coming out in alphabetical order like they are supposed to
  TGBSConfigTags fragSort(fragTag.c_str(), true, true);
  TGBSConfigTags configSort(configTag.c_str(), true, true);
  orderedFragTag = "";
  configTag = "";

  int i;
  for (i = 0; i < fragSort.size(); i++) {
    if (i != 0) {
      orderedFragTag += " ";
    }
    orderedFragTag += fragSort[i];
  }
  for (i = 0; i < configSort.size(); i++) {
    if (i != 0) {
      configTag += " ";
    }
    configTag += configSort[i];
  }

  // If fragment changed, make config consistent with new frag:
  if (orderedFragTag != configTag)
  {
    // Make a new config with same meta data as old:
    TGBSConfig* newConfig = new TGBSConfig();
    newConfig->type(config->type());
    newConfig->coordsys(config->coordsys());
    newConfig->name(config->name());
    newConfig->optimize(config->optimize());

    // an atom config keeps one group per element besides the atom ones
    newConfig->resetAllGroups(config->type() == TGBSConfig::atom ?
                              TGBSConfig::element : config->type(),
                              fragTag, (TGBSGroup*) 0);

    if (newConfig->type() == TGBSConfig::simple) {

      TGBSGroup* newGroup, *oldGroup;
      if (config->isEmpty())
	oldGroup = (TGBSGroup*) 0;
      else
	oldGroup = (*(config->begin())).second;

      newGroup = completeGroup(oldGroup, fragTag);
      newConfig->resetGroup(fragTag, newGroup);
      delete newGroup;
    }
    else
    {
      TGBSConfig::iterator itOld, itNew;
      for (itNew = newConfig->begin(); itNew != newConfig->end(); itNew++)
      {
	itOld = config->find((*itNew).first);
	if (itOld != config->end())
	  newConfig->resetGroup((*itNew).first, (*itOld).second);
	else
	{
	  // Try resetting to the first group in the config
	  TGBSGroup* newGroup, *oldGroup;

	  if (config->isEmpty())
	    oldGroup = (TGBSGroup*) 0;
	  else
	    oldGroup = (*(config->begin())).second;

	  newGroup = completeGroup(oldGroup, (*itNew).first);
	  newConfig->resetGroup((*itNew).first, newGroup);
	  delete newGroup;
	}
      }
    }
    if (config->type() == TGBSConfig::atom) {
      for (TGBSConfig::iterator it = config->begin(); it != config->end();
           ++it)
        if (isAtomTag(it->first) && it->second &&
            newConfig->find(it->first) == newConfig->end())
          newConfig->insertGBSGroup(it->first, new TGBSGroup(*it->second));
    }
    // change config to the new config:

    delete config;
    config = newConfig;
  }

  // Then Check ecps, dft, and spherical consistency against code:
  // Change what you can to make consistent
  ErrMsg errs;
  errs.flush();

  if (!GBSRules::isComplete(frag,config,code,theory))
      ret = false;

  else if ( !GBSRules::isConsistent(frag,config,code,theory))
  {
    // Check if ECPs supported:
    if (errs.check("EE_GBS_ECP")) {
      config->clearType(TGaussianBasisSet::ecp);
    }
      
    // Check if DFTs supported:
    if (errs.check("EE_GBS_DFTFITTING") ||
	errs.check("EE_GBS_DFTFITTING_THEORY") ){
      config->clearType(TGaussianBasisSet::exchange);
      config->clearType(TGaussianBasisSet::charge);
    }
  
    // Check if spherical supported:
    if (errs.check("EE_GBS_SPHERICAL")) 
      config->coordsys(TGaussianBasisSet::Cartesian);

    // Check to see if the config passes after the above fixes:
    if ( ! GBSRules::isConsistent(frag,config,code,theory) ) {
      ret = false;
    }   
  }

  // Remove ECPs if they don't support any elements in the group:
  GBSRules::checkECPCoverage(config);

  // If config didn't pass, then clear out all data:
  if (ret == false)
    config->resetAllGroups(config->type(), fragTag, (TGBSGroup*) 0);
  
  return ret;
}


TGBSGroup* ICalcUtils::completeGroup(TGBSGroup* oldGroup, string tag)
{
  TGBSGroup* group = 0;
 
  if (oldGroup != (TGBSGroup*) 0)
  {
    // Create empty new group:
    group = new TGBSGroup;
    const TGaussianBasisSet* oldGBS;
 
    // first add the orbital basis set
    const OrbitalMap* orbitalMap = oldGroup->getOrbitalGBSMappings();
    string orbitalName = (*(orbitalMap->begin())).first;
    
    vector<TGaussianBasisSet*> factoryList = 
      p_gbsFactory->lookup(orbitalName.c_str(), 
			   TGaussianBasisSet::UnknownGBSType, tag.c_str());
 
   
    group->insertOrbitalGBS(orbitalName, factoryList);
    
    // Next add any other basis sets besides those in the orbital.  A
    // stored calculation may hold an aggregate as its components (6-31G and
    // 6-31G* Polarization) where the library now gives it whole; the
    // components belong to the orbital set just added, not to the extras.
    std::set<string> orbitalParts;
    for (OrbitalMap::const_iterator om = orbitalMap->begin();
         om != orbitalMap->end(); om++)
      orbitalParts.insert(om->second.begin(), om->second.end());

    const vector<TGaussianBasisSet*>* gbsList = oldGroup->getOrderedList();
    for (int i = 0; i < gbsList->size(); i++)
    {
      oldGBS = (*gbsList)[i];
      if (!group->contains(oldGBS->p_name, oldGBS->p_type) &&
          orbitalParts.count(oldGBS->getUniqueKey()) == 0 &&
	  (*gbsList)[i]->p_type != TGaussianBasisSet::appended_tight &&
	  (*gbsList)[i]->p_type != TGaussianBasisSet::appended_diffuse)
      {
	factoryList = p_gbsFactory->lookup(oldGBS->p_name.c_str(), 
					   oldGBS->p_type, tag.c_str());
	group->insertGBS(factoryList[0]);
      }
    }
    if (oldGroup->ecp())
    {
      oldGBS = oldGroup->ecp();
      if (! group->contains(oldGBS->p_name, oldGBS->p_type))
      {
	factoryList = p_gbsFactory->lookup(oldGBS->p_name.c_str(), 
					   oldGBS->p_type, tag.c_str());
	group->insertGBS(factoryList[0]);
      }
    }
  }
  return group;
}

/*******************************************************************
 Method : Import method for TGBSConfig
          (Put here because it has edsi dependencies)

 Summary: Creates a TGBSConfig object out of an imported basis set.
          The imported data is passed in as a file stream. 
          File format is shown below:

          If using NameBasis, basis set names are provided, one per
          element per line.  No fancy wildcard characters allowed at this
          point.

NameBasis
basis "ao basis" cartesian
    H   library "DZVP2 (DFT Orbital)"
    Si  library "DZVP (DFT Orbital)"
    O   library "DZVP (DFT Orbital)"
END
EndNameBasis

NumericalBasis
basis "ao basis" cartesian print
H    S
        18.73113700         0.03349500
         2.82539400         0.23472700
         0.64012200         0.81375700
H    S
         0.16127800         1.00000000
O    S
      5484.67170000         0.00183100
       825.23495000         0.01395000
       188.04696000         0.06844500
        52.96450000         0.23271400
        16.89757000         0.47019300
         5.79963500         0.35852100
END
EndNumericalBasis

*******************************************************************/
TGBSConfig* ICalcUtils::importConfig(istream& infile)
{
  TGBSConfig* config = new TGBSConfig();
  string line;

  // Set config's meta data:
  config->type(TGBSConfig::element);
  config->optimize(true); // will generally be the case

  // Parse input file
  while (std::getline(infile, line)) {

    if (strncmp(line.c_str(),"NameBasis", 9) == 0) { // basis set names follow
      
      importNameBasis(infile, config);

    } else if (strncmp(line.c_str(), "NumericalBasis", 14) == 0 ) { // exp & coef

      importNumericalBasis(infile, config);
    } 
  }

  return config;
}

void ICalcUtils::importNumericalBasis(istream& infile, TGBSConfig* config) {

  string line;
  TGaussianBasisSet* gbsTemplate = 0;

  while (std::getline(infile, line)) {

    if(strncmp(line.c_str(), "EndNumericalBasis", 17) == 0) {  // Done with section
      break;

    } else if (strncmp(line.c_str(), "END", 3) == 0) {
      delete gbsTemplate;
      gbsTemplate = 0;

    } else if(strncmp(line.c_str(), "basis", 5) == 0) { // a basis set follows

      gbsTemplate = getGbsTemplate(line, config);
      
      if (gbsTemplate == 0) { // parsing error - skip rest of this basis set
        while (std::getline(infile, line) && line.compare(0, 3, "END") != 0) {}
      } 
        
      if (gbsTemplate == 0) continue;

      // Parse the basis set and add it to group:
      importGBSContractions(infile, gbsTemplate, config);

    } else if(strncmp(line.c_str(), "ECP", 3) == 0) {
      // maybe call getGbsTemplate here as well
      importECPContractions(infile, config);

    }
  }
}

void ICalcUtils::importNameBasis(istream& infile, TGBSConfig* config) {

  string line;
  char element[10];
  char firstWord[25];
  string errMsg;
  string basisName;
  int firstQuote;
  int lastQuote;
  TGaussianBasisSet* gbsTemplate = 0;
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary lib(central.getDefaultBasisSetLibrary());

  // Parse NameBasis section of imported *.gbs file
  while (std::getline(infile, line)) {

    if (sscanf(line.c_str(), "%24s", firstWord) != 1) continue;

    if(strcmp(firstWord, "EndNameBasis") == 0) { // Done with NameBasis section
      break;

    } else if (strcmp(firstWord, "END") == 0) { // end of basis set section
      delete gbsTemplate;
      gbsTemplate = 0;

    } else if(strcmp(firstWord, "basis") == 0 ||
              strcmp(firstWord, "ECP") == 0 ) { // named basis sets follow
      
      gbsTemplate = getGbsTemplate(line, config);

      if (gbsTemplate == 0) {
        // there was a parsing error - skip the rest of this basis set:
        while (std::getline(infile, line) && line.compare(0, 3, "END") != 0) {}
      } 
    
    } else { // Parse a basis set for a particular element

      // Get the element and basis set name
      string lineStr(line);
      firstQuote = lineStr.find_first_of("\"");
      lastQuote = lineStr.find_last_of("\"");
      
      if (sscanf(line.c_str(), "%9s", element) == 0 ||
          firstQuote == string::npos || lastQuote == string::npos) {
        errMsg += "Invalid NameBasis format:\n" + lineStr + "\n";
        continue;
      } 
      basisName = lineStr.substr(firstQuote+1, lastQuote-firstQuote-1);

      // Now lookup the basis set for that element:
      vector<TGaussianBasisSet*> gbsList 
        = lib.lookup(basisName.c_str(), gbsTemplate->p_type, element);

      // An aggregate's ECP part comes back for every element, with no
      // potential for one it does not cover (def2-SVP's Def2-ECP starts
      // at Rb); kept, it would put an empty ECP on H and C.
      for (size_t g = 0; g < gbsList.size(); ) {
        if (gbsList[g]->p_type == TGaussianBasisSet::ecp &&
            gbsList[g]->p_contractions.find(element) ==
                gbsList[g]->p_contractions.end()) {
          delete gbsList[g];
          gbsList.erase(gbsList.begin() + g);
        } else {
          g++;
        }
      }

      if (gbsList.size() == 0) {
        errMsg += "Basis set: " + basisName + " not found in library!\n";
        continue;
      }

      // Now see if a group exists for that element in the config.
      // If not, create a group and add it to the config:
      TGBSGroup* group = config->findGroup(element);
      if (group == 0) {
        group = new TGBSGroup();
        config->insertGBSGroup(element, group);
      }

      // Add the library basis set(s) to the group:
      if (gbsList[0]->p_category == TGaussianBasisSet::ORBITAL) {
        // Make sure the aggregate name is formatted properly
        group->insertOrbitalGBS(lib.getNiceName(basisName), gbsList);

      } else {
        group->insertGBS(gbsList[0]);
      }
    }
  }
  if (errMsg != "") {
    EE_ASSERT(0, EE_WARNING, errMsg);
  }

}

TGaussianBasisSet* ICalcUtils::getGbsTemplate(const string& line,
                                              TGBSConfig* config) {

  TGaussianBasisSet* ret = new TGaussianBasisSet();
  bool error = false;
  string errMsg;

  // Find out what type of basis set it is
  // Assign default values which may be overwritten if it is a name
  // basis and it is looked up from the library
  
  if(line.find("ao basis") != string::npos) {
    // In this category, we don't yet know the type or category of 
    // these basis sets (could be a mixture of orbital, aux diffuse,
    // aux polarization, or aux rydberg)
    ret->p_type = TGaussianBasisSet::UnknownGBSType;
    ret->p_category = TGaussianBasisSet::ORBITAL; 
  }
  else if (line.find("cd basis") != string::npos) {
    ret->p_type = TGaussianBasisSet::charge;
    ret->p_category = TGaussianBasisSet::AUXILIARY;
  }
  else if (line.find("xc basis") != string::npos) {
    ret->p_type = TGaussianBasisSet::exchange;
    ret->p_category = TGaussianBasisSet::AUXILIARY;
  }
  else if (line.find("ECP") != string::npos) {
    ret->p_type = TGaussianBasisSet::ecp;
    ret->p_category = TGaussianBasisSet::AUXILIARY;
  }
  else {
    error = true;
    if (line.find("ri-mp2 basis") != string::npos) {
      errMsg += "ri-mp2 not supported at this time."
        " Omitting this basis set from imported config. ";
    }
    else {
      errMsg += "Unrecognized basis set.  Omiiting this component"
        " from the config.  ";
    }
  }
  
  // Determine polarization type:
  if(line.find("cartesian") != string::npos) {
    ret->p_coordSys = TGaussianBasisSet::Cartesian;
  } else if (line.find("spherical") != string::npos) {
    ret->p_coordSys = TGaussianBasisSet::Spherical;
  } 
  
  // If this is an orbital group, set config polarization as well
  // (we might need to change this logic)
  if (ret->p_type == TGaussianBasisSet::UnknownGBSType) {
    config->coordsys(ret->p_coordSys);
  }
  
  ret->p_name = "Imported";
  ret->p_contType = TGaussianBasisSet::UnknownContType; 

  if (error == true) {
    delete ret;
    ret = 0;
    EE_RT_ASSERT(0, EE_WARNING, errMsg);
  }
  return ret;
}


/*******************************************************************
 Method : importGBSCpmtractions
 Summary: Reads in contractions from standard format .gbs file. 

          gbsTemplate provides the common info that all basis sets in 
          this section will share

*******************************************************************/
void ICalcUtils::importGBSContractions(istream& infile, 
                                       TGaussianBasisSet* gbsTemplate,
                                       TGBSConfig* config)
{
  TGaussianBasisSet* newGBS = 0;
  TGBSGroup* group = 0;
  string curElement = "";
  string nextElement;
  Contraction_* cont = 0;
  ContractionSet* contSet = 0;
  TGaussianBasisSet::AngularMomentum shell;
  vector<double> exponents;
  vector<double> coefficients;
  string line;
  char* tok;
  int i;
  double value = 0;
  int numExtraShells;

  string tmpline;
  while (std::getline(infile, line)) {

    // Just to skip empty lines
    tmpline = line;
    STLUtil::stripLeadingAndTrailingWhiteSpace(tmpline);

    if (tmpline.size() == 0) continue;

    if (isalpha(tmpline[0])) { // line is the start of a new contraction or END
      tok = strtok(line.data(), " "); // read the element
      nextElement = tok;

      // For some reason, strtok is returning all uppercase letters for
      // the element, even though it's not this way in the ecce.out file.
      // This hack converts all letters but the first to lower case:
      for (int s = 1; s < nextElement.length(); s++) {
        nextElement[s] = tolower(nextElement[s]);
      }

      if (cont != 0) { // save vectors of coef and exponents

        cont->num_exponents = exponents.size();
        cont->num_coefficients = coefficients.size()/cont->num_exponents;
        cont->exponents = new double[cont->num_exponents];
        cont->coefficients = new double[coefficients.size()];

        for (i = 0; i < cont->num_exponents; i++)
          cont->exponents[i] = exponents[i];
        for (i = 0; i < coefficients.size(); i++)
          cont->coefficients[i] = coefficients[i];
    
        exponents.clear();
        coefficients.clear();
      
        // Fill in additional shells so they match the # of coefficients
        if (cont->shells.size() < cont->num_coefficients) {
          numExtraShells = cont->num_coefficients - cont->shells.size();
          shell = cont->shells[cont->shells.size()-1];
          for (i = 0; i < numExtraShells; i++)
            cont->shells.push_back(shell);
        }
          
        contSet->push_back(cont); // add the contraction to it's set
      }
      if (nextElement != curElement) { // new element or END

        if (newGBS != 0) { // Insert the current basis set into the config
          
          // Insert the contractons into the basis set
          newGBS->p_contractions[curElement] = contSet; 

          // Find the group for curElement (or make one if it doesnt exist)
          group = config->findGroup(curElement);
          if (group == 0) {
            group = new TGBSGroup();
            config->insertGBSGroup(curElement, group);
          }

          // Insert the basis set into the group
          if (newGBS->p_category == TGaussianBasisSet::ORBITAL) {
            vector<TGaussianBasisSet*> gbsList;
            gbsList.push_back(newGBS);
            group->insertOrbitalGBS(newGBS->p_name, gbsList);
            
          } else {
            group->insertGBS(newGBS);
          }                 
        }

        if (STLUtil::compareString(tmpline, "END") == 0) { // end of basis sets
          break;

        } else { // Prepare a new basis set and contraction set for the
                 // next element
          curElement = nextElement;
          contSet = new ContractionSet;
          newGBS = new TGaussianBasisSet(*gbsTemplate);
   
        }
        
      }
      cont = new Contraction_;
      tok = strtok((char*)0, " ");
      EE_RT_ASSERT(tok, EE_FATAL, "Invalid basis set specification--no shell.");

      for (i = 0; i < strlen(tok); i++) {
        shell = TGaussianBasisSet::charToShell(tok[i]);
        cont->shells.push_back(shell);
      }
      
    } else { // parse exp and coef
      tok = strtok(line.data(), " ");

      value = strtod(tok, NULL);
      exponents.push_back(value);
   
      while ( (tok = strtok((char*)0, " ")) != (char*)0) {
        value = strtod(tok, NULL);
        coefficients.push_back(value);
      }
    }
  }
   
}

void ICalcUtils::importECPContractions(istream& infile,
                                       TGBSConfig* config) 
{
  EE_RT_ASSERT(0, EE_WARNING, 
               "ECPs not yet supported for import.  "
               "Omitting this component from the config.");

  string line;
  // Skip the rest of this section, including a missing END at EOF.
  while (std::getline(infile, line) && line.compare(0, 3, "END") != 0) {}

}


/**
 * The basis set implied by a semiempirical calculation.
 *
 * SLATERBASIS is one row per atom -- atomic number, then the s, p and d
 * Slater exponents, zero where the shell is absent.  The basis is built
 * per ELEMENT rather than per atom, which is what the exponents are:
 * parameters of the Hamiltonian, identical for every atom of an element.
 * That is asserted rather than assumed -- an element appearing twice
 * with different exponents means this has been misread, and the right
 * answer then is to render nothing.
 */
//  xtb's explicit basis (GTOBASIS: Z, l, exponent, coefficient for an
//  unnormalised primitive, shell number; five numbers per primitive), as the
//  NumericalBasis text importConfig() reads.  The coefficient is multiplied
//  by the primitive's norm for the same reason as in SlaterBasisSet.
TGBSConfig* ICalcUtils::gtoBasisConfig(const vector<double>& rows)
{
  const int n = rows.size()/5;
  if (n <= 0 || rows.size() != (size_t)n*5) return (TGBSConfig*)0;
  #define GV(r, c) rows[(r)*5 + (c)]

  std::ostringstream os;
  os << "NumericalBasis" << endl;
  //  xtb's d shells are Cartesian.  Without the keyword the config is
  //  spherical, xTB.edml has no spherical MOOrdering, and an s/p-only
  //  molecule (same function count either way) flattens to empty functions.
  os << "basis \"ao basis\" cartesian print" << endl;
  const char labels[] = "SPDFG";
  int i = 0;
  while (i < n) {
    const int z = (int)(GV(i, 0) + 0.5);
    const int l = (int)(GV(i, 1) + 0.5);
    const int shell = (int)(GV(i, 4) + 0.5);
    if (z < 1 || l < 0 || l > 4) return (TGBSConfig*)0;
    TAtm atom((short)z);
    if (atom.atomicSymbol().empty()) return (TGBSConfig*)0;
    os << atom.atomicSymbol() << "    " << labels[l] << endl;
    while (i < n && (int)(GV(i, 0) + 0.5) == z &&
           (int)(GV(i, 4) + 0.5) == shell) {
      const double a = GV(i, 2);
      double dfact = 1.0;
      for (int k = 1; k <= l; k++) dfact *= (2.0*k - 1.0)/2.0;
      const double ee = 2.0*a;
      const double norm = sqrt(dfact*pow(3.14159265358979323846, 1.5)/
                               (ee*sqrt(ee)*pow(ee, l)));
      char buf[100];
      snprintf(buf, sizeof(buf), "%23.12f%23.12f", a, GV(i, 3)*norm);
      os << buf << endl;
      i++;
    }
  }
  #undef GV
  os << "END" << endl << "EndNumericalBasis" << endl;

  std::istringstream in(os.str());
  TGBSConfig* config = importConfig(in);
  if (config != 0 && config->empty()) {
    delete config;
    config = (TGBSConfig*)0;
  }
  if (config != 0) config->coordsys(TGaussianBasisSet::Cartesian);
  return config;
}

TGBSConfig* ICalcUtils::slaterBasisConfig(IPropCalculation* calc,
                                          bool* orthonormal)
{
  if (orthonormal != 0) *orthonormal = false;
  if (calc == 0) return (TGBSConfig*)0;

  PropTable* slater = (PropTable*)calc->getProperty("SLATERBASIS");
  if (slater == 0) {
    //  xtb: a real, non-orthonormal Gaussian basis.
    PropTable* gto = (PropTable*)calc->getProperty("GTOBASIS");
    if (gto == 0 || gto->columns() != 5) return (TGBSConfig*)0;
    vector<double> rows;
    for (int r = 0; r < gto->rows(); r++)
      for (int c = 0; c < 5; c++) rows.push_back(gto->value(r, c));
    return gtoBasisConfig(rows);
  }
  if (orthonormal != 0) *orthonormal = true;

  const int numAtoms = slater->rows();
  if (numAtoms <= 0 || slater->columns() != 4) return (TGBSConfig*)0;

  vector<SlaterBasisSet::Element> elements;

  for (int a = 0; a < numAtoms; a++) {
    SlaterBasisSet::Element el;
    el.atomicNumber = (int)(slater->value(a, 0) + 0.5);
    el.zetaS = slater->value(a, 1);
    el.zetaP = slater->value(a, 2);
    el.zetaD = slater->value(a, 3);

    if (el.atomicNumber < 1) return (TGBSConfig*)0;

    //  TAtm owns the element table; building one is how the symbol is
    //  obtained without a second copy of it living here.
    TAtm atom((short)el.atomicNumber);
    el.symbol = atom.atomicSymbol();
    if (el.symbol.empty()) return (TGBSConfig*)0;

    bool seen = false;
    for (size_t e = 0; e < elements.size() && !seen; e++) {
      if (elements[e].atomicNumber != el.atomicNumber) continue;
      seen = true;
      if (elements[e].zetaS != el.zetaS ||
          elements[e].zetaP != el.zetaP ||
          elements[e].zetaD != el.zetaD) {
        return (TGBSConfig*)0;        // same element, different exponents
      }
    }
    if (!seen) elements.push_back(el);
  }

  //  Six primitives per shell: better than 1e-4 against the exact
  //  Slater function for everything MOPAC can produce, and verified
  //  against MOPAC's own overlap matrix.  See tests/slater.
  string text;
  if (!SlaterBasisSet::numericalBasis(elements, 6, text)) {
    return (TGBSConfig*)0;
  }

  std::istringstream in(text);
  TGBSConfig* config = importConfig(in);

  if (config != 0 && config->empty()) {
    delete config;
    config = (TGBSConfig*)0;
  }
  return config;
}


bool ICalcUtils::applyCodeContraction(IPropCalculation* calc,
                                      TGBSConfig* config)
{
  if (calc == 0 || config == 0 || config->empty()) return false;
  PropString *prop = dynamic_cast<PropString*>(calc->getProperty("BASISPATTERN"));
  if (prop == 0) return false;
  return applyContractionPattern(prop->value(), config);
}


bool ICalcUtils::applyContractionPattern(const string& all, TGBSConfig* config)
{
  if (config == 0 || config->empty()) return false;
  //  "H 311/11/1|C 8811/311/11/1"; an element printed twice with two
  //  patterns (atoms with their own basis) is not decidable here.
  std::map<string, string> wanted;
  std::set<string> ambiguous;
  {
    size_t pos = 0;
    while (pos <= all.size()) {
      size_t bar = all.find('|', pos);
      if (bar == string::npos) bar = all.size();
      std::istringstream rec(all.substr(pos, bar - pos));
      pos = bar + 1;
      string el, pat;
      if (!(rec >> el >> pat)) continue;
      std::map<string, string>::iterator it = wanted.find(el);
      if (it != wanted.end() && it->second != pat) ambiguous.insert(el);
      wanted[el] = pat;
    }
  }

  struct Fn { Contraction_ *c; size_t col; vector<size_t> rows; };
  bool changed = false;
  for (std::map<string, string>::const_iterator w = wanted.begin();
       w != wanted.end(); ++w) {
    const string& el = w->first;
    if (ambiguous.count(el)) continue;
    if (config->findGroup(el) == 0) continue;
    vector<const TGaussianBasisSet*> list = config->getGBSList(el);
    vector<vector<Fn> > byL;
    bool bad = list.empty();
    for (size_t g = 0; g < list.size() && !bad; g++) {
      const TGaussianBasisSet *gbs = list[g];
      if (gbs->p_contractions.find(el) == gbs->p_contractions.end()) continue;
      const size_t nsets = gbs->num_contracted_sets(el.c_str());
      for (size_t ics = 0; ics < nsets && !bad; ics++) {
        Contraction_ *c = gbs->getContraction(el.c_str(), ics);
        vector<TGaussianBasisSet::AngularMomentum> types =
            gbs->func_types(el.c_str(), ics);
        if (c == 0 || types.size() != c->num_coefficients) { bad = true; break; }
        for (size_t col = 0; col < types.size(); col++) {
          Fn f = { c, col, vector<size_t>() };
          for (size_t r = 0; r < c->num_exponents; r++)
            if (c->coefficient(r, col) != 0.0) f.rows.push_back(r);
          const size_t l = (size_t)types[col];
          if (byL.size() <= l) byL.resize(l + 1);
          byL[l].push_back(f);
        }
      }
    }
    if (bad) continue;

    string stored, segmented;
    vector<std::pair<Fn*, size_t> > drops;
    for (size_t l = 0; l < byL.size(); l++) {
      if (l > 0) { stored += "/"; segmented += "/"; }
      vector<double> single;
      for (size_t k = 0; k < byL[l].size(); k++)
        if (byL[l][k].rows.size() == 1)
          single.push_back(byL[l][k].c->exponents[byL[l][k].rows[0]]);
      for (size_t k = 0; k < byL[l].size(); k++) {
        Fn& f = byL[l][k];
        size_t kept = f.rows.size();
        if (f.rows.size() > 1) {
          for (size_t r = 0; r < f.rows.size(); r++) {
            const double e = f.c->exponents[f.rows[r]];
            for (size_t u = 0; u < single.size(); u++) {
              if (fabs(e - single[u]) <= 1.0e-10*std::max(fabs(e), fabs(single[u]))) {
                drops.push_back(std::make_pair(&f, f.rows[r]));
                kept--;
                break;
              }
            }
          }
        }
        stored += std::to_string(f.rows.size());
        segmented += std::to_string(kept);
      }
    }
    if (drops.empty() || stored == w->second || segmented != w->second)
      continue;
    for (size_t d = 0; d < drops.size(); d++)
      drops[d].first->c->coefficient(drops[d].second, drops[d].first->col, 0.0);
    changed = true;
  }
  return changed;
}
