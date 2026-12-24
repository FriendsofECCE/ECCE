// Lattice planes (h k l) in the 3-D viewer (#992): up to four, each a
// see-through polygon clipped to the cell with a coloured edge, for the
// plane tool in the Builder. Display only: not pickable, not part of the
// structure. SGContainer rebuilds it wherever the cell images are rebuilt.
#ifndef LATTICEPLANES_H
#define LATTICEPLANES_H

#include <string>
#include <vector>

class SoSeparator;
class LatticeDef;

class LatticePlanes {
public:
  struct Spec {
    int h = 1, k = 0, l = 0;
    /// All planes of the family that cut the cell, not just one.
    bool family = false;
  };
  static const int MAX_PLANES = 4;

  LatticePlanes();
  ~LatticePlanes();
  SoSeparator *root() const { return p_root; }

  /// Keeps the first MAX_PLANES; (0 0 0) entries are dropped.
  void setSpecs(const std::vector<Spec>& s);
  const std::vector<Spec>& specs() const { return p_specs; }
  void clear() { p_specs.clear(); }
  /// Hidden (panel closed): the planes are kept but nothing is drawn.
  void setVisible(bool on) { p_visible = on; }
  bool visible() const { return p_visible; }
  static const char *colourName(int slot);

  /// The colour of slot i (not one of the element colours).
  static void colour(int slot, float rgb[3]);

  /// Rebuild for the lattice (none: nothing is drawn).
  /// lengthSymbol: the structure's length unit as written, UTF-8.
  void update(LatticeDef *lattice, const char *lengthSymbol);

  /// One line per spec: "h k l d=... A n=...", text for the panel;
  /// empty with no cell.
  std::string report() const { return p_report; }
  int polygons() const { return p_polygons; }

private:
  SoSeparator *p_root;
  std::vector<Spec> p_specs;
  std::string p_report;
  int p_polygons = 0;
  bool p_visible = true;
};

#endif
