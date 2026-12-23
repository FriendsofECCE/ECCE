#ifndef NWCHEMMDFILES_H_
#define NWCHEMMDFILES_H_

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

/**
 * NWChem's own molecular dynamics output files: the properties of every
 * frame (.prp) and the potential of mean force records (.pmf). No wx.
 */
namespace NwchemMdFiles {

typedef std::vector<double> Column;

struct Property {
  std::string name;
  std::string unit;   // as in the file; empty for a count or a ratio
  Column values;      // one per frame, NaN where the file has no number

  std::string label() const;  // "Pressure (Pa)"
};

struct Properties {
  std::vector<Property> list;  // in the file's order
  std::vector<std::string> notes;

  size_t frames() const { return list.empty() ? 0 : list[0].values.size(); }
  int find(const std::string& name) const;  // -1 when there is none
};

/** Adds a file's frames. A later file must list the same properties. */
bool readPrp(const std::string& path, Properties& into);

struct PmfRecord {
  int directive;
  double coordinate;
  double energy;
};

struct PmfFrame {
  std::string name;  // the number after the last '-' in the file name
  std::vector<PmfRecord> records;
};

bool readPmf(const std::string& path, PmfFrame& frame, std::string& error);

/** The directive numbers in these frames, ascending. */
std::vector<int> directives(const std::vector<PmfFrame>& frames);

enum Quantity { COORDINATE, ENERGY };

Column pmfColumn(const PmfFrame& frame, int directive, Quantity what);

/** Counts in equal bins from the lowest to the highest value. */
struct Histogram {
  double width;
  Column centres;
  Column counts;

  /** The outline of the bars, for a line plot. */
  void outline(Column& x, Column& y) const;
};

Histogram histogram(const Column& values, int bins = 20);

/** The pairs where both are numbers, and positive on a logarithmic axis. */
size_t usable(const Column& x, const Column& y, bool logX, bool logY,
              Column& outX, Column& outY);

/** Columns side by side; a short column leaves empty cells. */
std::string csv(const std::vector<std::pair<std::string, Column> >& columns);

}

#endif
