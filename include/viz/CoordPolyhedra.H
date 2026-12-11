// Coordination polyhedra in the 3-D viewer (#1432): for each chosen centre
// atom the convex hull of its coordinating atoms, semi-transparent in the
// centre's element colour with thin edges. Display only: not pickable, not
// part of the structure. SGContainer rebuilds it wherever the cell images
// are rebuilt (atoms moved, style or cell changed).
#ifndef COORDPOLYHEDRA_H
#define COORDPOLYHEDRA_H

#include <map>
#include <string>
#include <vector>

class SoSeparator;
class SGFragment;
class ChemColor;

class CoordPolyhedra {
public:
  /// Process-wide, like the cell colour: one Display panel serves every tab.
  struct Settings {
    bool show = false;
    /// Element symbols, "TM" (d-block metals) and/or "selection".
    std::string centres = "TM";
    /// Distance cut-off per centre element (Angstrom), used when a centre
    /// has no bonds and always in a periodic cell.
    std::map<std::string, double> cutoffs;
  };
  static const Settings& settings();
  static void setSettings(const Settings& s);
  static bool usesSelection();
  /// The cut-off for a centre of atomic number z: the user's, else
  /// 1.25 x (covalent radius of the centre + that of oxygen).
  static double cutoff(int z);
  static double defaultCutoff(int z);
  /// "Ti=2.6 Si=2.1" <-> the cut-off map; false on a malformed entry.
  static std::string cutoffsText(const std::map<std::string, double>& m);
  static bool parseCutoffs(const std::string& text,
                           std::map<std::string, double>& m);

  CoordPolyhedra();
  ~CoordPolyhedra();
  SoSeparator *root() const { return p_root; }
  /// The copies at a centre's boundary images; the owner puts this under
  /// the cell's switch, so they show and hide with the cell.
  SoSeparator *imagesRoot() const { return p_images; }

  /// Rebuild from the fragment. A centre on a cell face is drawn again at
  /// its boundary images; `cellShown` says whether those count as drawn.
  void update(SGFragment *frag, bool cellShown, const ChemColor *elementColors);

  int count() const { return p_count; }       // polyhedra drawn, images included
  int faceCount() const { return p_faces; }
  int edgeCount() const { return p_edges; }
  /// One line per polyhedron: centre (1-based), element, ligands, faces,
  /// edges, image (0 at the centre, 1 a boundary copy), mean distance.
  std::string report() const { return p_report; }

private:
  SoSeparator *p_root, *p_images;
  int p_count = 0, p_faces = 0, p_edges = 0;
  std::string p_report;
};

#endif
