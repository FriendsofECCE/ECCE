#ifndef BANDTOP_H_
#define BANDTOP_H_

#include <cstddef>
#include <vector>

/**
 * The transition state of a band (NEB, NEB-CI: one energy per image, both
 * ends included) is its highest interior image.  -1 when an end is as high
 * as every interior image, or nothing lies between the ends: such a band
 * passes over no barrier, and an end is not a transition state.
 */
inline int bandTopImage(const std::vector<double>& energy)
{
   if (energy.size() < 3) return -1;
   size_t at = 1;
   for (size_t i = 2; i + 1 < energy.size(); i++)
      if (energy[i] > energy[at]) at = i;
   return energy[at] > energy.front() && energy[at] > energy.back() ? (int)at : -1;
}

/** What every place says of such a band. */
inline const char* bandNoTopText()
{
   return "the highest point of the band is its end: no barrier was found";
}

#endif
