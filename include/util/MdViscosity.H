#ifndef MDVISCOSITY__H
#define MDVISCOSITY__H

#include <string>
#include <vector>

/**
 * Shear viscosity of a liquid at rest from the fluctuations of its pressure
 * tensor (Green-Kubo): V/kT times the integral of the autocorrelation of the
 * five independent components of the traceless symmetric tensor, xy, xz, yz,
 * (xx-yy)/2 and (2zz-xx-yy)/(2 sqrt 3), averaged.  The integral is read as its
 * mean between W and 2W; W is 10 times the running correlation time unless
 * given.  The slope of the squared Helfand moment over the same lags is the
 * check.  The error is the spread of 5 blocks of the run.  No wx.
 */

struct PressureSeries
{
   bool reduced = false;                 ///< Lennard-Jones units, k = 1
   std::vector<double> time;             ///< ps
   std::vector<double> volume;           ///< nm^3
   std::vector<double> temperature;      ///< K
   std::vector<double> p[6];             ///< bar: xx yy zz xy xz yz
};

struct ViscosityOptions
{
   double from = 0, to = 1e30;           ///< ps
   double plateauFrom = 0, plateauTo = 0;   ///< ps; 0 = chosen
};

struct ViscosityResult
{
   int values = 0;
   double from = 0, to = 0, dt = 0;      ///< ps
   double volume = 0, temperature = 0;
   double plateauFrom = 0, plateauTo = 0;   ///< ps
   double decay = 0;                     ///< correlation time, ps
   double greenKubo = 0, einstein = 0;   ///< mPa s
   double error = -1;                    ///< -1: too short for blocks
   std::vector<double> lag, running, correlation;   ///< ps, mPa s, 1 at lag 0
   std::vector<std::string> warnings;
};

/** Lines "time volume temperature xx yy zz xy xz yz"; a first line "reduced". */
bool readPressureSeries(const std::string& path, PressureSeries& out, std::string& error);

bool shearViscosity(const PressureSeries& series, const ViscosityOptions& opt,
                    ViscosityResult& out, std::string& error);

#endif
