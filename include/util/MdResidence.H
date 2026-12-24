#ifndef MDRESIDENCE__H
#define MDRESIDENCE__H

#include <string>
#include <vector>

#include "util/MdRdf.H"
#include "util/MdTrajectory.H"

/**
 * Residence time of solvent molecules in the first shell of a group, from the
 * time correlation of the shell membership (Impey, Madden, McDonald 1983).
 * ref: the centres (Na+), sel: one atom per solvent molecule (water O).  A
 * molecule is in the shell when it is closer than the cut-off to one centre.
 * An absence of at most tstar ps does not end the stay.  Needs frames at equal
 * spacing.  Same groups file as the g(r).  No wx.
 */

struct ResidenceOptions
{
   double cutoff = 0.3;        ///< nm
   double tstar = 0;           ///< ps
   double from = 0, to = 1e30; ///< ps
   double fitMin = 0.135;      ///< the fit uses the lags where C(t) is at least this (about exp(-2))
};

struct ResidenceResult
{
   int frames = 0;
   double from = 0, to = 0, dt = 0;      ///< ps
   bool even = true;                     ///< frames at equal spacing
   int molecules = 0;                    ///< solvent molecules that were in the shell at some time
   double inShell = 0;                   ///< mean number in the shell
   std::vector<double> lag, correlation; ///< ps; C(0) = 1
   enum State { None, Value } state = None;
   double residence = 0;                 ///< ps
   double fitFrom = 0, fitTo = 0;        ///< ps, the lags that were fitted
   bool coarse = false;                  ///< residence under 3 frame spacings
   bool shortRun = false;                ///< residence over a third of the run
};

bool residenceTime(const MdSource& traj, const MdGroups& groups, const ResidenceOptions& opt,
                   ResidenceResult& out, std::string& error);

#endif
