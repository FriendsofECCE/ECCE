#ifndef MMCIFIO_HH
#define MMCIFIO_HH

#include <istream>
#include <ostream>
#include <string>

/**
 * PDBx/mmCIF, the format the RCSB hands out by default (#1415).
 *
 * It shares the .cif extension with the small-molecule CIF that CifIO reads,
 * but it is a different format and carries what a protein structure needs:
 * residues, chains and the ATOM/HETATM distinction the receptor/ligand split
 * works from.  Rather than build a second structure reader, the _atom_site
 * loop is written out as PDB records and handed to Fragment::restorePDB, so
 * one reader keeps all of that.  No wx dependency.
 */
class MmcifIO
{
public:
  /** True when the stream holds an _atom_site loop.  The stream is rewound. */
  static bool isMmcif(std::istream& in);

  /**
   * The _atom_site loop as PDB ATOM/HETATM records, auth_* naming preferred
   * (what the PDB entry itself uses).  Every model is written, each in its own
   * MODEL/ENDMDL, so that restorePDB's model choice still applies.
   */
  static bool toPdb(std::istream& in, std::ostream& out, std::string& err);
};

#endif
