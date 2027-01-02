#ifndef VIEWERSCENE_H
#define VIEWERSCENE_H

#include <string>
#include <vector>

class SoNode;
class SGContainer;

/**
 * What the 3-D view draws, in world coordinates (Angstrom), for writers that
 * rebuild the scene in another program: atoms as spheres and bonds as two
 * half cylinders, read from the display styles as the ChemDisplay nodes draw
 * them, and everything else (surfaces, polyhedra, arrows, cell edges) from a
 * callback traversal of the scene graph.  Colours are as shown (sRGB, 0..1).
 */
struct ViewerScene {
  struct Sphere {
    std::string name;          // element symbol and atom number, e.g. O1
    std::string element;
    float c[3], r, rgba[4];
  };
  struct Bond {
    std::string name;          // O1-H2
    std::string end1, end2;    // names of the two atoms
    float a[3], mid[3], b[3], r, rgba1[4], rgba2[4];
  };
  struct Line {                // a drawn line segment (cell edge, H bond)
    std::string name;
    float a[3], b[3], rgba[4];
  };
  struct Mesh {                // the triangles of one shape node
    std::string name;
    bool surface = false;      // an isosurface (ChemIso)
    std::vector<float> pos, nrm;         // 3 per vertex, 3 vertices per triangle
    std::vector<unsigned char> rgba;     // 4 per vertex
  };

  std::vector<Sphere> atoms;
  std::vector<Bond> bonds;
  std::vector<Line> lines;
  std::vector<Mesh> meshes;
  float center[3] = {0, 0, 0};     // of the atoms, or of the meshes without atoms

  /** The scene under root, with the atoms and bonds of sg (may be 0). */
  static ViewerScene collect(SoNode *root, SGContainer *sg);
  /** "atoms=3 bonds=2 meshes=2 triangles=... lines=0", for logs and tests. */
  std::string summary() const;
};

#endif
