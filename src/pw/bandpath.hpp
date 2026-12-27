// Bands along straight lines between k-points, at the potential of a finished SCF.
#pragma once
#include "projection.hpp"

namespace pw {

struct PathCorner {
  Vector3d f;                // in units of the reciprocal vectors
  std::string label;
  int steps = 0;             // to the next corner; 0 = jump there without points between
};

struct PathPoint {
  Vector3d f;
  double distance = 0;       // along the path, 1/bohr; a jump adds nothing
  int corner = -1;           // which corner this is, -1 between corners
};

std::vector<PathPoint> pathPoints(const Cell& cell, const std::vector<PathCorner>& corners);

struct BandsAt {
  std::vector<Eigen::VectorXd> bands;        // per point, Hartree
  std::vector<bool> converged;
  std::vector<Eigen::MatrixXd> share;        // per point, of the bands in these shells
  double shareSeconds = 0;                   // of all threads together
};

BandsAt bandsAt(const PlaneWaveSystem& system, const Eigen::VectorXd& potential, const std::vector<Vector3d>& points, int bands,
                const std::vector<Shell>* shells = nullptr);

struct BandPath : BandsAt {
  std::vector<PathPoint> points;
  double seconds = 0;
};

// bands must exceed the filled ones, or there is no gap to report.
BandPath bandsAlong(const PlaneWaveSystem& system, const Eigen::VectorXd& potential,
                    const std::vector<PathCorner>& corners, int bands);

// Where the band edges are: indices of points.
struct BandEdges {
  double top = 0, bottom = 0, direct = 0;    // highest filled, lowest empty level; smallest gap at one k
  std::size_t topAt = 0, bottomAt = 0, directAt = 0;
  double gap() const { return bottom - top; }
};
BandEdges bandEdges(const std::vector<Eigen::VectorXd>& bands, int occupied);

}  // namespace pw
