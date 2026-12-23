#ifndef MDCONDUCTIVITY__H
#define MDCONDUCTIVITY__H

#include <string>
#include <vector>

#include "util/MdRdf.H"
#include "util/MdTrajectory.H"

/**
 * Ionic conductivity of a run, in S/m, two ways from the paths of the ions
 * (single atoms; ref = the cations, sel = the anions of the groups file):
 *  - Nernst-Einstein, from the diffusion coefficient of each kind of ion; it
 *    leaves out that ions move together;
 *  - collective (Einstein-Helfand), from the displacement of the total charge,
 *    cross terms included.  Noisier: it is one number per run, not one per ion.
 * The error is the spread of 5 blocks of the run.  Needs the box and a
 * temperature.  No wx.
 */

struct ConductivityOptions
{
   double temperature = 0;     ///< K
   double chargeRef = 1, chargeSel = -1;  ///< in e
   double from = 0, to = 1e30; ///< ps
};

struct ConductivityResult
{
   int frames = 0;
   double from = 0, to = 0, dt = 0;     ///< ps
   double volume = 0;                   ///< nm^3, mean
   int ions[2] = {0, 0};
   double diffusion[2] = {0, 0};        ///< nm^2/ps, cation and anion
   double transference[2] = {0, 0};
   double nernstEinstein = 0, collective = 0;       ///< S/m
   double nernstEinsteinError = -1, collectiveError = -1;  ///< S/m; -1 if the run is too short for blocks
   double fitFrom = 0, fitTo = 0;       ///< ps
   std::vector<double> lag, msdIon[2], msdCharge;   ///< nm^2; the charge one per ion equivalent
   std::vector<std::string> warnings;
};

bool ionConductivity(const MdSource& traj, const MdGroups& groups, const ConductivityOptions& opt,
                     ConductivityResult& out, std::string& error);

#endif
