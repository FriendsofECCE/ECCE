#ifndef MOLABELROWS_H_
#define MOLABELROWS_H_

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include <wx/string.h>

/**
 * Where close levels and their labels go: one implementation for the MO
 * diagram (MoDiagramCanvas) and the fragment orbital diagram (FragOrbDiagram).
 */
struct MoLabelRows
{
  struct Piece { wxString text; int kind; };   // 0 upright 1 sub 2 super

  /** One line of label text in a column, for one level or several close ones. */
  struct LabelRow
  {
    std::vector<int> levels;            // top to bottom
    int y;                         // centre of the line
    std::vector< std::vector<Piece> > names; // one per level, as many as fit
    int folded;                    // names that did not fit, drawn as "+N"
    int w;
    LabelRow() : y(0), folded(0), w(0) {}
  };

  /**
   * Where the labels of levels at `levelY` go; the levels do not move.
   * Levels at least `need` apart keep their labels beside them.  Closer
   * ones get lines `pitch` apart, as near their levels as that allows
   * (least squares), and when the column is too low for a line each, the
   * labels of neighbours share one.  Returns true if any label was moved.
   */
  static bool labelRows(const std::vector<int>& levelY, const std::vector<double>& energy,
                        int need, int pitch, int lo, int hi, std::vector<LabelRow>& rows)
  {
    rows.clear();
    std::vector<int> order;
    for (size_t i = 0; i < levelY.size(); i++) order.push_back((int)i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
      return levelY[a] != levelY[b] ? levelY[a] < levelY[b] : energy[a] > energy[b]; });
    bool crowded = false;
    for (size_t k = 0; k < order.size(); k++) {
      if (k > 0 && levelY[order[k]] - levelY[order[k-1]] < need) crowded = true;
      LabelRow r;
      r.levels.push_back(order[k]);
      r.y = levelY[order[k]];
      rows.push_back(r);
    }
    if (!crowded) return false;

    const size_t room = (size_t)std::max(1, (hi - lo)/pitch);
    while (rows.size() > room) {
      size_t best = 0;
      double least = 1e30;
      for (size_t k = 0; k + 1 < rows.size(); k++) {
        //  Close levels first, and no line much longer than the others.
        const double cost = rows[k+1].y - rows[k].y
            + 0.5*pitch*(rows[k].levels.size() + rows[k+1].levels.size());
        if (cost < least) { least = cost; best = k; }
      }
      LabelRow& r = rows[best];
      const LabelRow& below = rows[best + 1];
      const int na = (int)r.levels.size(), nb = (int)below.levels.size();
      r.y = (r.y*na + below.y*nb)/(na + nb);
      r.levels.insert(r.levels.end(), below.levels.begin(), below.levels.end());
      rows.erase(rows.begin() + best + 1);
    }

    //  Pool neighbours that want the same place, then keep inside [lo, hi].
    std::vector< std::pair<double,int> > pools;
    for (size_t k = 0; k < rows.size(); k++) {
      pools.push_back(std::make_pair((double)(rows[k].y - (int)k*pitch), 1));
      while (pools.size() > 1 && pools[pools.size()-2].first > pools.back().first) {
        const std::pair<double,int> b = pools.back();
        pools.pop_back();
        std::pair<double,int>& a = pools.back();
        a.first = (a.first*a.second + b.first*b.second)/(a.second + b.second);
        a.second += b.second;
      }
    }
    const double first = lo + pitch/2;
    const double last = std::max(first, (double)(hi - (pitch + 1)/2 - ((int)rows.size() - 1)*pitch));
    size_t k = 0;
    for (size_t q = 0; q < pools.size(); q++)
      for (int m = 0; m < pools[q].second; m++, k++)
        rows[k].y = (int)floor(std::min(std::max(pools[q].first, first), last) + 0.5) + (int)k*pitch;
    return true;
  }

  /**
   * Opens a column out vertically: every row its own height, in the order
   * of `y`, at least gap(upper, lower) apart, the stack kept centred on
   * where the rows really are and inside [lo, hi] (squeezed in order when
   * there is not room).  One implementation for every column, so the
   * correlation lines and the levels get the same answer.
   */
  static void openRows(std::vector<int>& y,
                       const std::function<int(size_t, size_t)>& gap,
                       int lo, int hi, const std::vector<double>* energy = 0)
  {
    if (y.size() < 2) return;
    //  Rows on one pixel keep the order of their energies.
    std::vector< std::pair<int,size_t> > byHeight;
    for (size_t g = 0; g < y.size(); g++) byHeight.push_back(std::make_pair(y[g], g));
    std::sort(byHeight.begin(), byHeight.end(),
              [&](const std::pair<int,size_t>& a, const std::pair<int,size_t>& b) {
                if (a.first != b.first) return a.first < b.first;
                if (energy != 0 && (*energy)[a.second] != (*energy)[b.second])
                  return (*energy)[a.second] > (*energy)[b.second];
                return a.second < b.second; });

    double before = 0.0;
    for (size_t g = 0; g < y.size(); g++) before += y[g];

    for (size_t k = 1; k < byHeight.size(); k++) {
      const size_t up = byHeight[k-1].second, dn = byHeight[k].second;
      const int need = gap(up, dn);
      if (y[dn] - y[up] < need) y[dn] = y[up] + need;
    }

    //  Pushing down from the top accumulates downward; moving the stack
    //  back onto its own centre keeps every row as near its energy as
    //  the spacing allows.
    double after = 0.0;
    for (size_t g = 0; g < y.size(); g++) after += y[g];
    const int recentre = (int)((before - after)/(double)y.size());
    if (recentre != 0) for (size_t g = 0; g < y.size(); g++) y[g] += recentre;

    //  Inside [lo, hi]: only the rows that are in the way move, each keeping
    //  its gap; shifting the whole stack would squeeze a spread-out column.
    const size_t first = byHeight.front().second, last = byHeight.back().second;
    for (size_t k = byHeight.size(); k-- > 0; ) {
      const size_t g = byHeight[k].second;
      int limit = hi;
      if (k + 1 < byHeight.size()) limit = y[byHeight[k+1].second] - gap(g, byHeight[k+1].second);
      if (y[g] > limit) y[g] = limit;
    }
    for (size_t k = 0; k < byHeight.size(); k++) {
      const size_t g = byHeight[k].second;
      int limit = lo;
      if (k > 0) limit = y[byHeight[k-1].second] + gap(byHeight[k-1].second, g);
      if (y[g] < limit) y[g] = limit;
    }

    if (y[last] - y[first] > hi - lo) {
      const int y0 = y[first];
      const double span = y[last] - y0;
      for (size_t g = 0; g < y.size(); g++)
        y[g] = lo + (int)((y[g] - y0)*(hi - lo)/span);
    }
  }
};

#endif // MOLABELROWS_H_
