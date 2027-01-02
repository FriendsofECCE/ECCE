#ifndef GLTFWRITER_H
#define GLTFWRITER_H

#include <string>

#include "wxviz/ViewerScene.H"

class SoCamera;
class SbColor;

/**
 * A ViewerScene as one binary glTF 2.0 file (.glb: JSON chunk + BIN chunk)
 * for Blender and other 3-D programs.  1 unit = 1 Angstrom.  The scene is
 * turned so that the view as shown looks down -Z with +Y up (glTF's
 * convention) and centred on the origin; a camera node gives the view.
 */
namespace GltfWriter {

struct View {
  bool valid = false;
  bool ortho = false;
  float position[3] = {0, 0, 0};
  float orientation[4] = {0, 0, 0, 1};   // camera to world, quaternion x y z w
  float yfov = 0.785398f;                 // perspective: height angle (rad)
  float height = 10;                      // orthographic: view height (A)
  float aspect = 1;
  float znear = 0.1f, zfar = 1000;
  float background[3] = {0, 0, 0};
};

/** The view of a camera; aspect is width / height of the window. */
View viewOf(SoCamera *camera, float aspect, const SbColor& background);

/** Writes path; "" on success, otherwise what went wrong. */
std::string write(const std::string& path, const ViewerScene& scene, const View& view);

}

#endif
