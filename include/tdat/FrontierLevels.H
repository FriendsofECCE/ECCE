#ifndef FRONTIERLEVELS_H
#define FRONTIERLEVELS_H

#include <vector>

/** The highest occupied and the lowest empty orbital of one spin channel, by
    index in energy order; -1 for none.  Partly filled counts as occupied, as
    in an open shell; below 0.05, which tables show as 0.0, counts as empty. */
inline void frontierLevels(const std::vector<double>& occ, int& homo, int& lumo)
{
  homo = lumo = -1;
  for (int i = 0; i < (int)occ.size(); i++) {
    if (occ[i] >= 0.05) homo = i;
    else if (lumo < 0) lumo = i;
  }
}

#endif // FRONTIERLEVELS_H
