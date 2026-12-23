#include "util/NwchemMdFiles.H"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>

namespace NwchemMdFiles {

namespace {

//  Fortran columns: the unit is right-aligned in the last ten characters of
//  a property's line, and a frame has four numbers of twelve to a line.
const size_t UNIT_WIDTH = 9;
const size_t NAME_WIDTH = 41;
const size_t FIELD_WIDTH = 12;

std::string trim(const std::string& s)
{
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

//  "1.00000+100" (no E, for a three-digit exponent) and "*****" are not
//  numbers to strtod; they keep their place in the frame as NaN.
double number(const std::string& field)
{
  const std::string t = trim(field);
  char *end = 0;
  const double v = strtod(t.c_str(), &end);
  if (t.empty() || *end || !std::isfinite(v))
    return std::numeric_limits<double>::quiet_NaN();
  return v;
}

std::string baseName(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool isFrame(const std::string& line) { return line.compare(0, 5, "frame") == 0; }

}


std::string Property::label() const
{
  return unit.empty() ? name : name + " (" + unit + ")";
}


int Properties::find(const std::string& name) const
{
  for (size_t i = 0; i < list.size(); ++i)
    if (list[i].name == name) return (int)i;
  return -1;
}


bool readPrp(const std::string& path, Properties& into)
{
  const std::string file = baseName(path);
  std::ifstream in(path.c_str());
  std::string line;
  int count = 0;
  if (!in || !std::getline(in, line) ||
      !(std::istringstream(line) >> count) || count <= 0) {
    into.notes.push_back(file + " is not an NWChem property file.");
    return false;
  }

  std::vector<Property> props;
  bool frame = false;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if ((frame = isFrame(line))) break;
    Property p;
    p.name = trim(line.substr(0, NAME_WIDTH));
    if (line.size() > NAME_WIDTH) p.unit = trim(line.substr(NAME_WIDTH, UNIT_WIDTH));
    for (size_t at; (at = p.unit.find("**")) != std::string::npos;)
      p.unit.replace(at, 2, "^");
    props.push_back(p);
  }
  if (props.empty() || !frame) {
    into.notes.push_back(file + " has no frames.");
    return false;
  }
  if (!into.list.empty()) {
    bool same = into.list.size() == props.size();
    for (size_t i = 0; same && i < props.size(); ++i)
      same = into.list[i].name == props[i].name && into.list[i].unit == props[i].unit;
    if (!same) {
      into.notes.push_back(file + " lists other properties and is left out.");
      return false;
    }
  } else {
    into.list = props;
  }

  bool more = true, whole = true;
  while (more) {
    Column values;
    while ((more = (bool)std::getline(in, line)) && !isFrame(line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      for (size_t at = 0; at < line.size(); at += FIELD_WIDTH)
        values.push_back(number(line.substr(at, FIELD_WIDTH)));
    }
    //  The last frame of a running job can be half written.
    if (values.size() < props.size()) {
      whole = false;
      continue;
    }
    for (size_t i = 0; i < props.size(); ++i)
      into.list[i].values.push_back(values[i]);
  }
  if (!whole) into.notes.push_back(file + " has an incomplete frame, which is left out.");
  return true;
}


bool readPmf(const std::string& path, PmfFrame& frame, std::string& error)
{
  const std::string file = baseName(path);
  frame = PmfFrame();
  frame.name = file.substr(0, file.rfind('.'));
  const size_t dash = frame.name.rfind('-');
  if (dash != std::string::npos) frame.name = frame.name.substr(dash + 1);

  std::ifstream in(path.c_str());
  if (!in) {
    error = file + " could not be read.";
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    std::string d, x, e;
    if (!(words >> d >> x >> e)) continue;
    PmfRecord r;
    r.directive = atoi(d.c_str());
    r.coordinate = number(x);
    r.energy = number(e);
    if (r.directive > 0) frame.records.push_back(r);
  }
  //  The first record of each directive is the state before the first step.
  std::set<int> kinds;
  for (const PmfRecord& r : frame.records) kinds.insert(r.directive);
  frame.records.erase(frame.records.begin(),
                      frame.records.begin() + (std::ptrdiff_t)kinds.size());
  if (frame.records.empty()) {
    error = file + " has no records after the first step.";
    return false;
  }
  return true;
}


std::vector<int> directives(const std::vector<PmfFrame>& frames)
{
  std::set<int> kinds;
  for (const PmfFrame& f : frames)
    for (const PmfRecord& r : f.records) kinds.insert(r.directive);
  return std::vector<int>(kinds.begin(), kinds.end());
}


Column pmfColumn(const PmfFrame& frame, int directive, Quantity what)
{
  Column c;
  for (const PmfRecord& r : frame.records)
    if (r.directive == directive)
      c.push_back(what == COORDINATE ? r.coordinate : r.energy);
  return c;
}


Histogram histogram(const Column& values, int bins)
{
  Histogram h;
  h.width = 0;
  Column v;
  for (double d : values)
    if (std::isfinite(d)) v.push_back(d);
  if (v.empty() || bins < 1) return h;
  const double lo = *std::min_element(v.begin(), v.end());
  const double hi = *std::max_element(v.begin(), v.end());
  if (hi <= lo) bins = 1;  // a constrained coordinate has one value
  h.width = hi > lo ? (hi - lo) / bins : std::max(1e-3, std::fabs(lo) * 1e-3);
  const double start = hi > lo ? lo : lo - h.width / 2;
  h.counts.assign(bins, 0);
  for (int i = 0; i < bins; ++i) h.centres.push_back(start + (i + 0.5) * h.width);
  for (double d : v)
    ++h.counts[std::min(bins - 1, std::max(0, (int)((d - start) / h.width)))];
  return h;
}


void Histogram::outline(Column& x, Column& y) const
{
  x.clear();
  y.clear();
  if (centres.empty()) return;
  x.push_back(centres[0] - width / 2);
  y.push_back(0);
  for (size_t i = 0; i < centres.size(); ++i) {
    x.push_back(centres[i] - width / 2);
    y.push_back(counts[i]);
    x.push_back(centres[i] + width / 2);
    y.push_back(counts[i]);
  }
  x.push_back(centres.back() + width / 2);
  y.push_back(0);
}


size_t usable(const Column& x, const Column& y, bool logX, bool logY,
              Column& outX, Column& outY)
{
  outX.clear();
  outY.clear();
  for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) {
    if (!std::isfinite(x[i]) || !std::isfinite(y[i])) continue;
    if ((logX && x[i] <= 0) || (logY && y[i] <= 0)) continue;
    outX.push_back(x[i]);
    outY.push_back(y[i]);
  }
  return outX.size();
}


std::string csv(const std::vector<std::pair<std::string, Column> >& columns)
{
  std::string out;
  size_t rows = 0;
  for (size_t c = 0; c < columns.size(); ++c) {
    std::string head = columns[c].first;
    for (size_t at = 0; (at = head.find('"', at)) != std::string::npos; at += 2)
      head.insert(at, 1, '"');
    out += (c ? ",\"" : "\"") + head + "\"";
    rows = std::max(rows, columns[c].second.size());
  }
  out += "\n";
  for (size_t r = 0; r < rows; ++r) {
    for (size_t c = 0; c < columns.size(); ++c) {
      if (c) out += ",";
      const Column& v = columns[c].second;
      if (r >= v.size() || !std::isfinite(v[r])) continue;
      char buf[40];
      snprintf(buf, sizeof buf, "%.10g", v[r]);
      out += buf;
    }
    out += "\n";
  }
  return out;
}

}
