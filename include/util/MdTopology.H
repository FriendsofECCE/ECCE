#ifndef MDTOPOLOGY__H
#define MDTOPOLOGY__H

#include <string>
#include <utility>
#include <vector>

/**
 * The parts of a GROMACS .top that the trajectory analyses need: per
 * molecule type its atoms (name, type, mass in u), and the [ molecules ]
 * list.  #include files are read from the .top's directory; one that
 * cannot be found (the force field library) is skipped, which only matters
 * for an atom whose mass is not on its [ atoms ] line.  No wx.
 */
struct MdTopology
{
   struct Atom { std::string name, type; double mass = 0; };
   struct MolType
   {
      std::string name;
      std::vector<Atom> atoms;
      std::vector<std::pair<int, int>> bonds;   ///< atoms counted from 0; may be empty

      /** Every atom but the first, each with one placed before it: along the
          bonds, and from the atom before it in the list where no bond leads. */
      std::vector<std::pair<int, int>> walk() const;   ///< (placed, new)
   };
   struct Entry { std::string type; int count = 0; };

   std::vector<MolType> types;
   std::vector<Entry> molecules;

   int atomCount() const;
   const MolType *find(const std::string& name) const;
   /** Mass of every atom of the system in order; molecule index and type
       index of each atom are returned alongside. */
   void expand(std::vector<double>& mass, std::vector<int>& molecule,
               std::vector<int>& typeIndex) const;
};

bool readTopology(const std::string& path, MdTopology& top, std::string& error);

/** The same from an ecce-md input made by ECCE, whose "# ecce-type" comments have
    the masses, and the first frame of its .gro trajectory, which has the
    molecules.  refT is the temperature of the thermostat, 0 without one;
    production the time (ps) an equilibration ends, 0 without one.  reduced is
    set for a run of beads, whose numbers have no physical unit. */
bool readEcceMd(const std::string& input, const std::string& gro, MdTopology& top,
                double& refT, double& production, bool& reduced, std::string& error);

/** ref-t (K) of the first temperature-coupling group of a .mdp; 0 if none. */
double mdpReferenceTemperature(const std::string& path);

/** "Ar" for 39.948, "O" for 15.9994 ...; empty if the mass is not a known element's. */
std::string elementForMass(double mass);

#endif
