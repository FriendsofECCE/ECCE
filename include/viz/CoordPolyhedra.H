// Coordination polyhedra in the 3-D viewer (#1432): for each chosen centre
// atom the convex hull of its coordinating atoms, semi-transparent in the
// centre's element colour with thin edges. Display only: not pickable, not
// part of the structure. SGContainer rebuilds it wherever the cell images
// are rebuilt (atoms moved, style, colours or cell changed).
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

  /// Largest shell drawn: a coordination polyhedron has at most ~20
  /// vertices, and a larger cut-off would only cost time.
  static const int MAX_LIGANDS = 24;

  /// Rebuild from the fragment. A centre on a cell face is drawn again at
  /// its boundary images, under imagesRoot().
  void update(SGFragment *frag, const ChemColor *elementColors);
  /// Off: draw nothing whatever the settings (thumbnails).
  void setEnabled(bool on) { p_enabled = on; }
  bool enabled() const { return p_enabled; }

  /// What is on screen now: the copies count only while the cell is shown.
  /// `report` has one line per polyhedron: centre (1-based), element,
  /// ligands, faces, edges, image (0 at the centre, 1 a boundary copy),
  /// mean distance; `oversized` counts centres skipped for a shell over
  /// MAX_LIGANDS.
  /// `searched`: neighbour positions examined in the last rebuild.
  struct Drawn { int count = 0, faces = 0, edges = 0, oversized = 0;
                 long long searched = 0; std::string report; };
  Drawn drawn(bool cellShown) const;

private:
  struct Entry { int faces, edges; bool image; std::string line; };
  SoSeparator *p_root, *p_images;
  bool p_enabled = true;
  std::vector<Entry> p_entries;
  int p_oversized = 0;
  long long p_searched = 0;
};

#endif
