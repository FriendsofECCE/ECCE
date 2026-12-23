#ifndef DOTCLOUDNODE_H
#define DOTCLOUDNODE_H

class SoNode;
class SingleGrid;

/**
 * The scene node of an orbital or density drawn as a cloud of dots (#786).
 * It hangs as the last child of the isosurface switch, beside the solid,
 * mesh and contour surfaces, and stays empty until the cloud is asked for.
 */
namespace DotCloudNode
{
  /// The surface type's name, as SurfDisplayTypeCmd and the preferences spell it.
  extern const char *const STYLE;

  /// The probability can be read off this grid: an orbital or a density, not
  /// ELF, LOL, NCI or a surface coloured by another quantity.
  bool canDraw(SingleGrid *grid);
  /// An empty cloud in the two lobe colours.
  SoNode *create(const double positive[3], const double negative[3]);
  void setColors(SoNode *cloud, const double positive[3], const double negative[3]);
  /// Draw `count` dots from the grid; nothing to do when they are there.
  void fill(SoNode *cloud, SingleGrid *grid, int count);
  /// The cloud among the isosurface switch's children, or 0.
  SoNode *find(SoNode *isoSwitch);
  /// Dots held, in the positive and in the negative colour.
  void counts(SoNode *cloud, int& positive, int& negative);
}

#endif
