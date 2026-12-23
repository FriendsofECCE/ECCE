/**
 * Potential energy distribution of the normal modes (#486): how much of a
 * mode's potential energy lies in each natural internal coordinate
 * (stretches, local-symmetry bends, ring deformations, torsions,
 * out-of-plane; Pulay, Fogarasi et al., J. Am. Chem. Soc. 101, 2550 (1979)).
 *
 *    PED_ik = 100 F_ii L_ik^2 / lambda_k
 *
 * No window here.  Where no complete, non-redundant set is found the answer
 * is a sentence and no table; the caller then shows
 * VibAnalysis::composition, which needs no Hessian.
 */
#ifndef VIBPED_HH
#define VIBPED_HH

#include <string>
#include <utility>
#include <vector>

#include "tdat/VibAnalysis.H"

/** One mode.  For a mode the calculation lists as a translation or rotation
    percent is empty and rigid is set. */
struct VibPedMode
{
   double freq;             // cm-1 from this Hessian; negative: imaginary
   bool   imaginary;
   bool   rigid;
   vector<double> percent;  // per entry of VibPedResult::names
   double cross;            // 100 - sum of percent: the off-diagonal F_ij terms
};

struct VibPedResult
{
   string message;          // why there is no table; empty when there is one
   /** The rows of the table.  Coordinates of one kind at one place (the two
       CH3 rocks, the two bends of a linear centre) are one row: how they
       share a degenerate mode between them is arbitrary, their sum is not. */
   vector<string> names;
   vector<int>    members;  // how many coordinates each row holds
   vector<string> kinds;    // the name without atom numbers: rows of one kind add up in merged()
   vector< vector<int> > atoms;   // per row, the atoms (0-based) its coordinates move
   int ncoords;             // 3N-6, or 3N-5 for a linear molecule
   /** One per entry of VibInput::freqs in its order, or, when that is empty,
       the 3N-6 vibrations by ascending frequency. */
   vector<VibPedMode> modes;

   /** The rows of one mode with at least minPercent (in magnitude), largest
       first; the name and the percent. */
   vector< pair<string, double> > parts(size_t mode, double minPercent) const;

   /** As parts, but rows of one kind (six C-H stretches of a ring) added up
       and named "C-H stretch (x6)". */
   vector< pair<string, double> > merged(size_t mode, double minPercent) const;

   /** "name 90 %": one contribution as every view writes it. */
   static string item(const pair<string, double>& part);

   /** The Mode cell: the two largest merged contributions in full, "name 90 %; name 4 %". */
   string cell(size_t mode) const;
   /** The rest for the tooltip: the other merged contributions of 1 % or
       more, then the cross terms when they are above 10 %. */
   string rest(size_t mode) const;
};

class VibPed
{
  public:
   /**
    * in.elements and in.coords (Angstrom); in.bonds, or empty for bonds from
    * covalent radii; in.freqs and in.modes as stored with the calculation, or
    * both empty.
    * masses: amu, one per atom; empty for the standard atomic weights.
    * hessian: hartree/bohr^2, Cartesian, in the frame of in.coords: all
    * 3N x 3N numbers, or the upper triangle row by row (the stored HESSIAN).
    * False, with out.message set, when there is no table.
    */
   /** Percent of each mode (by the order of r.modes) in the coordinates that
       lie entirely within `atoms`; the measure of the spectrum's highlight. */
   static bool selectionShare(const VibPedResult& r, const vector<int>& atoms,
                              vector<double>& share);

   static bool compute(const VibInput& in, const vector<double>& masses,
                       const vector<double>& hessian, VibPedResult& out);
};

#endif
