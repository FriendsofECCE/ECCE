/**
 * @file HBondGeometry.H
 * The hydrogen-bond test of HydrogenBondsCmd as plain functions, so the Poses
 * panel marks the same bonds the viewer draws: donor N/O/F/S, acceptor N/O/F,
 * donor-acceptor distance at most maxDist, and the angle between the donor-H
 * and donor-acceptor vectors at most maxAngle (HydrogenBondsCmd::maxDistance()
 * and maxAngle() are the user's settings).
 */
#ifndef HBONDGEOMETRY_HH
#define HBONDGEOMETRY_HH

#include <cmath>

namespace HBondGeometry {

inline bool donorElement(int z) { return z == 7 || z == 8 || z == 9 || z == 16; }
inline bool acceptorElement(int z) { return z == 7 || z == 8 || z == 9; }
inline bool halideElement(int z) { return z == 17 || z == 35; }

/// dh = H - donor, da = acceptor - donor (the latter already minimum-image reduced).
inline bool geometryOk(const double dh[3], const double da[3], double maxDist, double maxAngleDeg)
{
  const double dhLen = std::sqrt(dh[0]*dh[0] + dh[1]*dh[1] + dh[2]*dh[2]);
  const double len = std::sqrt(da[0]*da[0] + da[1]*da[1] + da[2]*da[2]);
  if (dhLen < 1e-6 || len > maxDist || len < 1e-6) return false;
  const double cosMin = std::cos(maxAngleDeg * M_PI / 180.0);
  return (dh[0]*da[0] + dh[1]*da[1] + dh[2]*da[2]) / (dhLen * len) >= cosMin;
}

}

#endif
