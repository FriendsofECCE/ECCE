//  MoFragments::skeletonGroup() lives apart from MoFragments.C because it
//  needs Fragment and SymmetryOps: linking those pulls in the periodic table
//  (which wants ECCE_HOME when the program starts) and breaks the small
//  tests that compile MoFragments.C on its own.
#include <algorithm>
#include <cmath>

#include "tdat/MoFragments.H"
#include "tdat/Fragment.H"
#include "tdat/SymmetryOps.H"

namespace {
   //  An ML6 skeleton with one donor element whose angles are all within the
   //  tolerance of 90/180 degrees: the same skeleton with each trans pair at
   //  its mean length along an exactly orthogonal axis, so the symmetry search
   //  sees Oh (three equal pairs), D4h (two) or D2h (none), decided here by
   //  the distance tolerance.  False for anything else.
   bool idealOctahedron(const vector<double>& coords, const vector<string>& elements,
                        const vector<int>& skeleton, vector<double>& ideal)
   {
      if (skeleton.size() != 7) return false;
      const int m = skeleton[0];
      double u[6][3], r[6];
      for (int k = 0; k < 6; k++) {
         const int a = skeleton[k + 1];
         if (elements[a] != elements[skeleton[1]]) return false;
         r[k] = 0.0;
         for (int x = 0; x < 3; x++) {
            u[k][x] = coords[3*a + x] - coords[3*m + x];
            r[k] += u[k][x]*u[k][x];
         }
         r[k] = sqrt(r[k]);
         if (r[k] < 1.0e-6) return false;
      }
      const double tolA = MoFragments::SKELETON_ANGLE_TOLERANCE;
      const double tolD = MoFragments::SKELETON_SYMMETRY_TOLERANCE;
      int partner[6];
      for (int k = 0; k < 6; k++) {
         partner[k] = -1;
         for (int j = 0; j < 6; j++) {
            if (j == k) continue;
            double c = 0.0;
            for (int x = 0; x < 3; x++) c += u[k][x]*u[j][x];
            c /= r[k]*r[j];
            const double deg = acos(std::max(-1.0, std::min(1.0, c)))*180.0/M_PI;
            if (deg > 180.0 - tolA) {
               if (partner[k] >= 0) return false;
               partner[k] = j;
            } else if (fabs(deg - 90.0) > tolA) {
               return false;
            }
         }
         if (partner[k] < 0) return false;
      }
      //  The three trans pairs, in skeleton order of their first atom.
      int first[3], n = 0;
      for (int k = 0; k < 6 && n < 3; k++)
         if (partner[partner[k]] == k && partner[k] > k) first[n++] = k;
      if (n != 3) return false;
      double axis[3][3], len[3];
      for (int p = 0; p < 3; p++) {
         const int a = first[p], b = partner[a];
         if (fabs(r[a] - r[b]) > tolD) return false;   // C4v or lower: autosym decides
         len[p] = 0.5*(r[a] + r[b]);
         for (int x = 0; x < 3; x++) axis[p][x] = u[a][x]/r[a] - u[b][x]/r[b];
      }
      //  Gram-Schmidt, the third axis keeping its own sense.
      for (int p = 0; p < 3; p++) {
         for (int q = 0; q < p; q++) {
            double d = 0.0;
            for (int x = 0; x < 3; x++) d += axis[p][x]*axis[q][x];
            for (int x = 0; x < 3; x++) axis[p][x] -= d*axis[q][x];
         }
         double nn = 0.0;
         for (int x = 0; x < 3; x++) nn += axis[p][x]*axis[p][x];
         nn = sqrt(nn);
         if (nn < 1.0e-6) return false;
         for (int x = 0; x < 3; x++) axis[p][x] /= nn;
      }
      //  Equal within the tolerance means equal.
      double used[3];
      for (int p = 0; p < 3; p++) used[p] = len[p];
      for (int p = 0; p < 3; p++)
         for (int q = p + 1; q < 3; q++)
            if (fabs(len[p] - len[q]) <= tolD) used[q] = used[p];
      ideal.assign(3*7, 0.0);
      for (int x = 0; x < 3; x++) ideal[x] = coords[3*m + x];
      for (int p = 0; p < 3; p++) {
         const int a = first[p], b = partner[a];
         for (int x = 0; x < 3; x++) {
            ideal[3*(a + 1) + x] = coords[3*m + x] + used[p]*axis[p][x];
            ideal[3*(b + 1) + x] = coords[3*m + x] - used[p]*axis[p][x];
         }
      }
      return true;
   }
}

string MoFragments::skeletonGroup(const vector<double>& coords,
                                  const vector<string>& elements,
                                  const vector<int>& skeleton,
                                  vector<double> *standardCoords)
{
   if (skeleton.empty()) return "";
   for (size_t k = 0; k < skeleton.size(); k++) {
      const int a = skeleton[k];
      if (a < 0 || 3*(size_t)a + 2 >= coords.size() || (size_t)a >= elements.size()) return "";
   }
   vector<double> ideal;
   const bool octahedron = idealOctahedron(coords, elements, skeleton, ideal);
   Fragment bare;
   for (size_t k = 0; k < skeleton.size(); k++) {
      const int a = skeleton[k];
      const double *src = octahedron ? &ideal[3*k] : &coords[3*a];
      const double xyz[3] = { src[0], src[1], src[2] };
      bare.addAtom(elements[a], xyz);
   }
   try {
      const string g = SymmetryOps::find(bare, SKELETON_SYMMETRY_TOLERANCE);
      if (standardCoords != 0) {
         standardCoords->clear();
         double *xyz = bare.coordinates();
         if (xyz != 0) standardCoords->assign(xyz, xyz + 3*skeleton.size());
         delete [] xyz;
      }
      return g;
   } catch (...) {
      return "";
   }
}
