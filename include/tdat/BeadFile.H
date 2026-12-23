#ifndef BEADFILE_H
#define BEADFILE_H

#include <iosfwd>
#include <string>

class Fragment;

/**
 * Beads from files (#1202).  A .gro or .pdb is read as elements first; a
 * coarse-grained structure is told by its topology beside the file (.itp or
 * .top of the same name, or topol.top), else by residue and atom names.  The
 * names are never taken for elements on their own: "C1" and "W" are beads in
 * a Martini lipid and water, and carbon and tungsten elsewhere.
 */
namespace BeadFile {

// Turns the atoms of a structure just read from `path` into beads, with the
// bonds of the topology, when it is coarse-grained.  Returns what was decided,
// in words for the message area; empty when the file is nothing of the kind.
// The same text is kept for takeMessage().
std::string apply(Fragment& frag, const std::string& path);

// The text of the last apply() that had one, once.
std::string takeMessage();

// A LAMMPS data file; every atom type is a bead type.  False when `is` is not one.
bool readLammpsData(std::istream& is, Fragment& frag);

}

#endif
