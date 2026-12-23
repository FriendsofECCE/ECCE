#include "viz/DotCloudNode.H"

#include <string>
#include <vector>

#include "inv/nodes/SoBaseColor.H"
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoGroup.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoPickStyle.H"
#include "inv/nodes/SoPointSet.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoSwitch.H"

#include "tdat/DotCloud.H"
#include "tdat/Fukui.H"
#include "tdat/SingleGrid.H"

#include "viz/ComputeMoCmd.H"

namespace {

const char *const NODE_NAME = "DotCloud";
enum { LIGHT, DRAW, PICK, POSITIVE_COLOR, POSITIVE, NEGATIVE_COLOR, NEGATIVE };

SoGroup *group(SoNode *cloud, int i)
{
  return (SoGroup *)((SoSeparator *)cloud)->getChild(i);
}

int held(SoGroup *g)
{
  return g->getNumChildren() < 2 ? 0
       : ((SoPointSet *)g->getChild(1))->numPoints.getValue();
}

//  A group stays empty without dots: a default SoCoordinate3 holds one
//  point at the origin.
void put(SoGroup *g, const std::vector<float>& xyz)
{
  g->removeAllChildren();
  const int n = int(xyz.size() / 3);
  if (n == 0) return;
  SoCoordinate3 *at = new SoCoordinate3;
  at->point.setValues(0, n, (const float (*)[3])xyz.data());
  SoPointSet *dots = new SoPointSet;
  dots->numPoints = n;
  g->addChild(at);
  g->addChild(dots);
}

}

const char *const DotCloudNode::STYLE = "Cloud of dots";

bool DotCloudNode::canDraw(SingleGrid *grid)
{
  if (grid == 0 || grid->fieldData() == 0 || grid->colorFieldData() != 0)
    return false;
  const std::string type = grid->type();
  return type != ELF_FIELD_TYPE && type != LOL_FIELD_TYPE &&
         type != NCI_FIELD_TYPE && type != ESP_FIELD_TYPE &&
         type != ESP_CHARGES_FIELD_TYPE;
}

SoNode *DotCloudNode::create(const double positive[3], const double negative[3])
{
  SoSeparator *cloud = new SoSeparator;
  cloud->setName(NODE_NAME);
  SoLightModel *light = new SoLightModel;
  light->model = SoLightModel::BASE_COLOR;
  SoDrawStyle *draw = new SoDrawStyle;
  draw->pointSize = 2;
  //  Atoms inside the cloud must stay clickable.
  SoPickStyle *pick = new SoPickStyle;
  pick->style = SoPickStyle::UNPICKABLE;
  cloud->addChild(light);
  cloud->addChild(draw);
  cloud->addChild(pick);
  cloud->addChild(new SoBaseColor);
  cloud->addChild(new SoGroup);
  cloud->addChild(new SoBaseColor);
  cloud->addChild(new SoGroup);
  setColors(cloud, positive, negative);
  return cloud;
}

void DotCloudNode::setColors(SoNode *cloud, const double p[3], const double n[3])
{
  ((SoBaseColor *)group(cloud, POSITIVE_COLOR))->rgb.setValue(p[0], p[1], p[2]);
  ((SoBaseColor *)group(cloud, NEGATIVE_COLOR))->rgb.setValue(n[0], n[1], n[2]);
}

void DotCloudNode::fill(SoNode *cloud, SingleGrid *grid, int count)
{
  int positive, negative;
  counts(cloud, positive, negative);
  if (positive + negative == count || !canDraw(grid)) return;
  const std::string type = grid->type();
  //  A cube file has free text for a type; its orbitals are named "MO-<n>".
  const bool orbital = type == "MO" || type == "Localised MO" ||
                       grid->name().compare(0, 3, "MO-") == 0;
  const DotCloud::Cloud c = DotCloud::sample(grid->fieldData(),
      grid->dimensions(), grid->origin(), grid->corner(), orbital, count);
  put(group(cloud, POSITIVE), c.positive);
  put(group(cloud, NEGATIVE), c.negative);
}

SoNode *DotCloudNode::find(SoNode *isoSwitch)
{
  SoSwitch *sw = (SoSwitch *)isoSwitch;
  for (int i = 0; i < sw->getNumChildren(); i++)
    if (sw->getChild(i)->getName() == NODE_NAME) return sw->getChild(i);
  return 0;
}

void DotCloudNode::counts(SoNode *cloud, int& positive, int& negative)
{
  positive = held(group(cloud, POSITIVE));
  negative = held(group(cloud, NEGATIVE));
}
