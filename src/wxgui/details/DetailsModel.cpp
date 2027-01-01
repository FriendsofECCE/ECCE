#include "DetailsModel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include <dirent.h>
#include <sys/stat.h>

namespace details {

using std::string;

namespace {

const double kMinInt = -1000000, kMaxInt = 1000000;   // globals.py defaults

bool isIn(const Strings& v, const string& s)
{
  return std::find(v.begin(), v.end(), s) != v.end();
}

string jstr(const string& s)
{
  string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else o += c;
  }
  return o + "\"";
}

string jlist(const Strings& v)
{
  string o = "[";
  for (size_t i = 0; i < v.size(); i++) o += (i ? ", " : "") + jstr(v[i]);
  return o + "]";
}

string head(const string& s)
{
  size_t p = s.find(" / ");
  return p == string::npos ? s : s.substr(0, p);
}

}  // namespace

void Model::dbg(const string& m) const
{
  if (par_.debug) fprintf(stderr, "[ecce-dialog] %s\n", m.c_str());
}

bool Model::lookupVar(const string& n, string& v) const
{
  std::map<string, string>::const_iterator it = par_.vars.find(n);
  if (it == par_.vars.end()) return false;
  v = it->second;
  return true;
}

bool Model::lookupAny(const string& n, string& v) const
{
  if (lookupVar(n, v)) return true;
  int i = find(n);
  if (i >= 0) { v = items_[i].value; return true; }
  std::map<string, FileCount>::iterator c = counts_.find(n);
  if (c == counts_.end()) return false;
  v = count(c->second);
  return true;
}

// Empty if the file cannot be read here: it may exist only on the machine
// that runs the job.
string Model::count(FileCount& c) const
{
  auto text = [this](const string& s) {
    if (s.empty() || s[0] != '$') return s;
    string v;
    lookupAny(s.substr(1), v);
    return trim(v);
  };
  if (c.file.empty()) return countNames(c, text(c.dir));
  string file = text(c.file), dir = text(c.dir), path = file;
  bool absolute = !file.empty() && (file[0] == '/' || file[0] == '\\' ||
                                    (file.size() > 1 && file[1] == ':'));
  if (!absolute && !dir.empty()) path = dir + "/" + file;
  struct stat st;
  if (file.empty() || stat(path.c_str(), &st) != 0 ||
      (st.st_mode & S_IFMT) != S_IFREG) {
    c.path.clear();
    return "";
  }
  if (path == c.path && c.mtime == (long long)st.st_mtime &&
      c.size == (long long)st.st_size) return c.value;
  c.path = path;
  c.mtime = st.st_mtime;
  c.size = st.st_size;
  c.value.clear();
  std::ifstream in(path);
  if (!in) return "";
  std::regex re(c.match);
  std::set<string> found;
  string line, word;
  while (std::getline(in, line))
    if (std::regex_search(line, re) && std::istringstream(line) >> word)
      found.insert(word);
  return c.value = std::to_string(found.size());
}

// Without file=: the names in the directory that match, or the different
// texts of the pattern's first group.  Case is ignored, as in file names
// such as be_pbe.UPF and Si.pbe.upf.
string Model::countNames(FileCount& c, const string& dir) const
{
  DIR *d = dir.empty() ? 0 : opendir(dir.c_str());
  if (!d) return "";
  std::regex re(c.match, std::regex::icase);
  std::set<string> found;
  while (struct dirent *e = readdir(d)) {
    string name = e->d_name;
    std::smatch m;
    if (name == "." || name == ".." || !std::regex_search(name, m, re))
      continue;
    if (m.size() > 1) {
      string group = m[1].str();
      for (char& ch : group) ch = (char)tolower((unsigned char)ch);
      found.insert(group);
    } else found.insert(name);
  }
  closedir(d);
  return std::to_string(found.size());
}

// The last non-empty value stored under the key; no setting need have it.
string Model::restoredValue(const string& key, const string& d) const
{
  string v = d, line;
  if (par_.restoreFlag != "GUIValues") return v;
  std::ifstream f(par_.restoreFile);
  while (std::getline(f, line)) {
    Strings part = split(line, '|');
    if (part.size() > 1 && part[0] == key && !trim(part[1]).empty())
      v = trim(part[1]);
  }
  return v;
}

void Model::updateNotes()
{
  for (size_t i = 0; i < items_.size(); i++) {
    Item& it = items_[i];
    if (it.kind != "note" || it.text.find('$') == string::npos) continue;
    string l = substitute(it.text, [this](const string& n, string& v) {
      return lookupAny(n, v); });
    if (l == it.label) continue;
    it.label = l;
    touch((int)i);
  }
}

bool Model::lookupItem(const Item& it, const string& n, string& v) const
{
  if (n == "default") { v = it.def; return true; }
  if (n == "value") { v = it.value; return true; }
  if (n.size() > 1 && n[0] == '@' && isdigit((unsigned char)n[1])) {
    size_t k = atoi(n.c_str() + 1);
    v = k < it.choices.size() ? it.choices[k] : "";
    return true;
  }
  return lookupAny(n, v);
}

bool Model::eval(const string& e, bool live, const Item *self)
{
  string err;
  Lookup lk = [this, live, self](const string& n, string& v) {
    if (self) return lookupItem(*self, n, v);
    return live ? lookupAny(n, v) : lookupVar(n, v);
  };
  bool r = evalExpr(e, lk, desc_.lists, &err);
  if (!err.empty()) warnings_.push_back(err);
  return r;
}

int Model::find(const string& name) const
{
  for (size_t i = 0; i < items_.size(); i++)
    if (items_[i].name == name && items_[i].isSetting()) return (int)i;
  return -1;
}

string Model::normalize(const Item& it, const string& v) const
{
  const string& k = it.kind;
  if (k == "check" || k == "radiopair") return v == "1" ? "1" : "0";
  if (k == "combo") return isIn(it.choices, v) ? v : it.value;
  if (k == "calcpick") return isIn(it.urls, v) ? v : "";
  if (k == "int") {
    bool hl, hh;
    double lo = kMinInt, hi = kMaxInt, a, b;
    if (rangeBounds(it.hard, hl, a, hh, b)) {
      if (hl) lo = a;
      if (hh) hi = b;
    }
    long x = atol(v.c_str());
    x = std::max((long)lo, std::min((long)hi, x));
    return std::to_string(x);
  }
  return v;
}

string Model::typeName(const Item& it) const
{
  const string& k = it.kind;
  return k == "check" || k == "radiopair" ? "toggle_input" :
         k == "combo" || k == "calcpick" ? "menu_input" :
         k == "int" ? "integer_input" : k == "float" ? "float_input" :
         "text_input";
}

string Model::unitOf(const Item& it) const
{
  return it.kind == "int" || it.kind == "float" ? it.unit : "";
}

bool Model::notDefault(const Item& it) const
{
  double a, b;
  if ((it.kind == "float" || it.kind == "int")) {
    if (!toNumber(it.value, a)) return true;
    return toNumber(it.def, b) ? a != b : true;
  }
  return it.value != it.def;
}

bool Model::anyNotDefault() const
{
  for (const Item& it : items_)
    if (it.isSetting() && notDefault(it)) return true;
  return false;
}

bool Model::sendsOnEnable(const Item& it) const
{
  const string& k = it.kind;
  return k == "combo" || k == "calcpick" || k == "int" || k == "float" ||
         k == "text";
}

int Model::exportDeclared(const Item& it) const
{
  int need = it.kind == "radiopair" ? 1 : it.exportFlag;
  if (!need && !it.exportIf.empty() &&
      const_cast<Model*>(this)->eval(it.exportIf, true, &it))
    need = 1;
  return need;
}

string Model::exportLine(int index) const
{
  const Item& it = items_[index];
  int need = exportDeclared(it);
  if (notDefault(it)) need = 1;
  return it.name + "|" + it.value + "|" + unitOf(it) + "|" +
         (it.enabled ? "1" : "0") + "|" + std::to_string(need) + "|" +
         typeName(it);
}

void Model::save(Item& it)
{
  it.saved = it.value;
  double v;
  if (toNumber(it.value, v)) it.savedNum = v;
}

void Model::say(const string& t, Severity s)
{
  if (view_) view_->status(t, s);
}

void Model::touch(int index)
{
  if (view_) view_->itemUpdated(index);
}

void Model::setValue(int index, const string& text)
{
  items_[index].value = normalize(items_[index], text);
  touch(index);
}

void Model::emit(int index)
{
  string l = exportLine(index) + "\n";
  if (par_.restoreFlag == "NO_GUIValues") batch_.push_back(l);
  else if (transport_) transport_->send(l);
}

void Model::changed(int index)
{
  checkDependency();
  if (!writable()) return;
  if (transport_) {
    emit(index);
    if (loopStarted_ && view_) view_->resetEnabled(anyNotDefault());
    save(items_[index]);
  } else {
    say("Calculation is read only.  Changes cannot be saved!", WARNING);
  }
}

// An edit by the user (never a restore, a force or Reset): the onedit rules
// see the new value and set theirs before the dependencies run; each
// setting they change is then reported like an edit of its own.
void Model::edited(int index)
{
  std::vector<int> also;
  for (const EditRule& r : editRules_) {
    if (r.source != items_[index].name || !eval(r.when, true)) continue;
    int t = find(r.target);
    if (t < 0 || t == index) continue;
    string nv = normalize(items_[t],
        substitute(r.value, [this](const string& n, string& v) {
          return lookupAny(n, v); }));
    if (nv == items_[t].value) continue;
    setValue(t, nv);
    also.push_back(t);
  }
  changed(index);
  for (int t : also) changed(t);
}

// The wx Enable() of the combo, number and text widgets reports a real
// change of state as an edit; toggles do not.
void Model::enable(int index, bool on)
{
  Item& it = items_[index];
  bool was = it.enabled;
  it.enabled = on;
  touch(index);
  if (was != on && sendsOnEnable(it)) changed(index);
}

bool Model::usesSideFiles() const
{
  for (const Item& it : items_)
    if (!it.file.empty() && !it.isSetting()) return true;
  return false;
}

// Side files sit next to the restore file; the editor rewrites them after
// each Save.  True if what they say changed.
bool Model::readSideFiles()
{
  bool any = false;
  for (size_t i = 0; i < items_.size(); i++) {
    Item& it = items_[i];
    if (it.file.empty() || it.isSetting()) continue;
    std::ifstream f(par_.restoreFile + "." + it.file);
    string line;
    if (it.kind == "filenote") {
      string text, advised;
      if (it.key.empty()) {
        if (f && std::getline(f, line)) text = trim(line);
      } else {
        // The lines of "kpoints-why" are compared by the numbers of "kpoints".
        const string value = it.target + "-value\t", own = it.key + "\t";
        while (f && std::getline(f, line)) {
          if (text.empty() && line.compare(0, own.size(), own) == 0)
            text = trim(line.substr(own.size()));
          else if (line.compare(0, value.size(), value) == 0)
            advised = trim(line.substr(value.size()));
        }
      }
      if (text == it.label && advised == it.advised) continue;
      it.label = text;
      it.advised = advised;
    } else {
      // label TAB atom range per line; the list ends with the "other" entry
      Strings labels, ranges;
      while (f && std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t tab = line.find('\t');
        if (tab == string::npos || line.find('\t', tab + 1) != string::npos)
          continue;
        string a = line.substr(0, tab), b = line.substr(tab + 1);
        if (a.empty() || b.empty()) continue;
        labels.push_back(a);
        ranges.push_back(b);
      }
      labels.push_back(it.first);
      ranges.push_back("");
      if (labels == it.choices && ranges == it.urls) continue;
      it.choices = labels;
      it.urls = ranges;
      it.shown = ranges.size() > 1;
      if (!isIn(it.choices, it.value)) it.value = it.first;
    }
    any = true;
    touch((int)i);
  }
  return any;
}

// Whether the settings of a hint are what the side file recommends.  Unknown
// (no numbers in the file, another count) is no: the hint is then shown.
bool Model::asAdvised(const Item& it)
{
  std::istringstream advised(it.advised);
  Strings want;
  for (string w; advised >> w; ) want.push_back(w);
  if (want.empty()) return false;
  for (const string& clause : split(it.compare, ';')) {
    const size_t arrow = clause.find("=>");
    if (arrow != string::npos && !eval(clause.substr(0, arrow), true)) continue;
    std::istringstream words(arrow == string::npos ? clause
                                                   : clause.substr(arrow + 2));
    size_t n = 0;
    for (string w; words >> w; n++) {
      string v;
      if (!lookupAny(w, v)) v = w;
      double have, best;
      if (n >= want.size() || !toNumber(v, have) || !toNumber(want[n], best)
          || std::fabs(have - best) > 1e-6 * std::fabs(best)) return false;
    }
    return n == want.size();
  }
  return false;
}

// An empty target takes the first candidate, once.  Values-only runs set it
// before the batch; a shown dialog sends it as an edit after #INITIALIZED.
void Model::defaultPicks(bool asEdit)
{
  for (size_t i = 0; i < items_.size(); i++) {
    Item& it = items_[i];
    if (it.kind != "ligandpick" || it.defaulted || it.urls.size() < 2) continue;
    int t = find(it.target);
    if (t < 0) continue;
    it.defaulted = true;
    if (!trim(items_[t].value).empty()) continue;
    if (asEdit) userEdit(t, it.urls[0]);
    else items_[t].value = it.urls[0];
    touch(t);
  }
}

// The list shows the candidate whose range is in the target, else "other".
void Model::syncPicks()
{
  for (size_t i = 0; i < items_.size(); i++) {
    Item& it = items_[i];
    if (it.kind != "ligandpick" || it.urls.size() < 2) continue;
    int t = find(it.target);
    string cur = t < 0 ? "" : trim(items_[t].value), sel = it.first;
    for (size_t k = 0; k + 1 < it.urls.size(); k++)
      if (it.urls[k] == cur) { sel = it.choices[k]; break; }
    if (sel != it.value) { it.value = sel; touch((int)i); }
  }
}

void Model::pollSideFiles()
{
  if (!loopStarted_ || !readSideFiles()) return;
  defaultPicks(true);
  checkDependency();
}

void Model::checkDependency()
{
  // As deep as there are entries to grey: each one reports its change from a
  // nested pass, as in wx.  Only forces that fight could go on for ever.
  if (depth_ > (int)items_.size() + 8) return;
  depth_++;
  syncPicks();
  for (size_t s = 0; s < steps_.size(); s++) {
    Step& st = steps_[s];
    if (st.type == Step::ItemRule) {
      Item& it = items_[st.item];
      if (!it.showIf.empty() || !it.compare.empty()) {
        bool on = (it.showIf.empty() || eval(it.showIf, true))
               && (it.compare.empty() || (!it.label.empty() && !asAdvised(it)));
        if (on != it.shown) { it.shown = on; touch(st.item); }
      }
      if (!it.enableIf.empty() && it.isSetting())
        enable(st.item, eval(it.enableIf, true));
      else if (!it.enableIf.empty()) {
        bool on = eval(it.enableIf, true);
        if (on != it.enabled) { it.enabled = on; touch(st.item); }
      }
    } else if (st.type == Step::Force) {
      if (depth_ > 8 || !eval(st.when, true)) continue;
      int t = find(st.target);
      if (t < 0) continue;
      string nv = normalize(items_[t],
          substitute(st.value, [this](const string& n, string& v) {
            return lookupAny(n, v); }));
      if (nv == items_[t].value) continue;
      items_[t].value = nv;
      touch(t);
      if (!st.silent) changed(t);
    } else if (st.type == Step::StatusMsg) {
      bool on = eval(st.when, true);
      if (on && !st.on)
        say(substitute(st.text, [this](const string& n, string& v) {
              return lookupAny(n, v); }), NORMAL);
      st.on = on;
    }
  }
  if (--depth_ > 0) return;
  updateNotes();
  checkSums();
  if (view_) view_->layoutChanged();
}

// Shares that must add up: said while they do not, empty once they do.
void Model::checkSums()
{
  string all;
  for (const Step& st : steps_) {
    if (st.type != Step::SumMsg || !eval(st.when, true)) continue;
    double sum = 0, v;
    for (const string& name : st.terms) {
      const int i = find(name);
      if (i >= 0 && items_[i].shown && items_[i].enabled && toNumber(items_[i].value, v)) sum += v;
    }
    if (std::fabs(sum - st.total) < 0.05) continue;
    char shown[32];
    snprintf(shown, sizeof shown, "%.4g", sum);
    all += (all.empty() ? "" : "\n") + substitute(st.text, [&](const string& n, string& out) {
             if (n != "sum") return lookupAny(n, out);
             out = shown;
             return true; });
  }
  if (all == sumText_) return;
  sumText_ = all;
  say(all, all.empty() ? NORMAL : WARNING);
}

void Model::userEdit(int index, const string& text)
{
  Item& it = items_[index];
  if (it.kind == "ligandpick") {
    // Not a setting: a candidate is an edit of the target; "other" waits
    // for the user to type the atoms.
    size_t k = std::find(it.choices.begin(), it.choices.end(), text) -
               it.choices.begin();
    int t = find(it.target);
    if (k + 1 < it.urls.size() && t >= 0) {
      userEdit(t, it.urls[k]);
      touch(t);
    } else if (k < it.choices.size()) {
      it.value = text;
      touch(index);
    }
    return;
  }
  if (it.kind == "float") {
    double v;
    if (!toNumber(text, v)) {
      say("Error: " + text + " is not a valid floating point number!", ERROR);
      it.value = pyFloatStr(it.savedNum);
      touch(index);
      return;
    }
    it.value = pyFloatStr(v);
    touch(index);
    if (loopStarted_ && view_) view_->resetEnabled(anyNotDefault());
    string msg;
    if (!inRange(it.hard, v, msg)) {
      say("Error: Value outside allowed range--must be " + msg, ERROR);
      it.value = pyFloatStr(it.savedNum);
      touch(index);
      return;
    }
    if (!inRange(it.soft, v, msg))
      say("Warning: Value outside recommended range--typically " + msg,
          WARNING);
    if (it.exp && std::isfinite(v) && v > 0 && std::log10(v) != std::trunc(std::log10(v))) {
      say("Error: Require a number that is exactly power of 10", ERROR);
      it.value = pyFloatStr(it.savedNum);
      touch(index);
      return;
    }
    if (v != it.savedNum) edited(index);
  } else if (it.kind == "int") {
    it.value = normalize(it, text);
    touch(index);
    string msg;
    if (!inRange(it.soft, atof(it.value.c_str()), msg))
      say("Warning: Value outside recommended range " + it.soft + "!",
          WARNING);
    if (it.value != it.saved) edited(index);
  } else if (it.kind == "text") {
    it.value = text;
    if (it.value != it.saved) edited(index);
  } else {
    it.value = normalize(it, text);
    touch(index);
    edited(index);
  }
}

void Model::reset()
{
  for (size_t i = 0; i < items_.size(); i++) {
    if (!items_[i].isSetting()) continue;
    items_[i].value = items_[i].def;
    items_[i].value = normalize(items_[i], items_[i].def);
    touch((int)i);
    changed((int)i);        // the Python Reset() reports every setting
  }
  if (loopStarted_ && view_) view_->resetEnabled(anyNotDefault());
  checkDependency();
}

void Model::close()
{
  if (writable() && transport_) transport_->send("#CLOSING\n");
  if (view_) view_->closeRequested();
}

void Model::initialize()
{
  readSideFiles();
  std::vector<int> notRestored;
  bool legacyDispersion = false, legacyGrid = false;
  // The Python dialog reports a widget it disables right after creating it,
  // before anything else is sent.
  for (size_t i = 0; i < items_.size(); i++) {
    if (!items_[i].startDisabled) continue;
    items_[i].enabled = false;
    touch((int)i);
    if (sendsOnEnable(items_[i]) && transport_) emit((int)i);
  }
  if (par_.restoreFlag == "GUIValues") {
    std::ifstream f(par_.restoreFile);
    string line;
    // An explicit RI choice wins regardless of restore-file order.
    bool hasRIMode = false;
    while (std::getline(f, line))
      if (line.find("ES.Theory.SCF.RIMode|") == 0) hasRIMode = true;
    f.clear();
    f.seekg(0);
    while (std::getline(f, line)) {
      Strings part = split(line, '|');
      if (part.size() != 6) continue;
      if (part[0] == "ES.Theory.SCF.UseRIJCOSX" && !hasRIMode &&
          find("ES.Theory.SCF.RIMode") >= 0) {
        part[0] = "ES.Theory.SCF.RIMode";
        part[1] = part[1] == "1" ? "RIJCOSX" : "None";
      }
      const string &name = part[0], &value0 = part[1], &unit = part[2],
                   &active = part[3];
      int i = find(name);
      if (i < 0) {
        dbg("restore " + name + ": no widget of that name, ignored");
        continue;
      }
      if (name == "ES.Theory.SCF.Dispersion" && legacyDispersion) continue;
      if (name == "ES.Theory.DFT.Grid" && legacyGrid) continue;
      Item& it = items_[i];
      // ORCA: a functional stored as "PBE0 D3BJ" or "B3LYP-D3" is the
      // functional plus the Dispersion (and Grid) choice; templates.py
      // does the same.
      string value = value0;
      if (name == "ES.Theory.DFT.XCFunctionals" &&
          std::find(it.choices.begin(), it.choices.end(), value) ==
              it.choices.end()) {
        // Tails are peeled off in either order, each at most once.
        int d = find("ES.Theory.SCF.Dispersion");
        int g = find("ES.Theory.DFT.Grid");
        string base = value, disp, grid;
        // A known name ends the peeling, so B97-D3 keeps its D3.
        while (std::find(it.choices.begin(), it.choices.end(), base) ==
               it.choices.end()) {
          size_t cut = base.find_last_of(" -");
          if (cut == string::npos || cut == 0) break;
          string tail = base.substr(cut + 1);
          for (char& c : tail) c = (char)toupper((unsigned char)c);
          if (tail == "D3" || tail == "D3ZERO" || tail == "D3(0)") tail = "D3(0)";
          bool isGrid = tail == "DEFGRID1" || tail == "DEFGRID2" ||
                        tail == "DEFGRID3";
          bool isDisp = tail == "D3(0)" || tail == "D3BJ" || tail == "D4";
          if (isGrid && grid.empty()) grid = tail;
          else if (isDisp && disp.empty()) disp = tail;
          else break;
          base = base.substr(0, cut);
        }
        if (base != value &&
            std::find(it.choices.begin(), it.choices.end(), base) !=
                it.choices.end()) {
          if (!disp.empty() && d >= 0) {
            items_[d].value = normalize(items_[d], disp);
            touch(d);
            legacyDispersion = true;
          }
          if (!grid.empty() && g >= 0) {
            items_[g].value = normalize(items_[g], "DefGrid" + grid.substr(7));
            touch(g);
            legacyGrid = true;
          }
          value = base;
        }
      }
      string stored = trim(unit), widget = trim(unitOf(it));
      if (head(stored) == head(widget)) stored = widget;
      // A number saved in another unit would be silently wrong here.
      if (!stored.empty() && !widget.empty() && stored != widget) {
        dbg("restore " + name + ": skipped, the stored unit differs");
        notRestored.push_back(i);
        continue;
      }
      it.value = normalize(it, value);
      touch(i);
      enable(i, active == "1");
    }
  }
  if (par_.restoreFlag == "NO_GUIValues") defaultPicks(false);
  for (size_t i = 0; i < items_.size(); i++) {
    if (!items_[i].isSetting()) continue;
    save(items_[i]);
    if (transport_) emit((int)i);
  }
  checkDependency();
  if (transport_) {
    if (par_.restoreFlag == "NO_GUIValues") batch_.push_back("#INITIALIZED\n");
    else {
      transport_->send("#INITIALIZED\n");
      for (int i : notRestored) transport_->send(exportLine(i) + "\n");
    }
  }
  if (par_.restoreFlag == "NO_GUIValues") {
    string all;
    for (const string& s : batch_) all += s;
    if (transport_) transport_->send(all);
    close();
  } else {
    loopStarted_ = true;
    defaultPicks(true);
    if (view_) { view_->resetEnabled(anyNotDefault()); view_->layoutChanged(); }
  }
}

bool Model::build(string& error)
{
  Lookup argv = [this](const string& n, string& v) { return lookupVar(n, v); };
  static const char *kinds[] = {"check", "radiopair", "combo", "calcpick",
                                "int", "float", "text", "note",
                                "ligandpick", "filenote"};
  int curBox = -1;
  bool boxOn = false;
  for (const Line& L : desc_.lines) {
    const string& c = L.cmd;
    if (c == "dialog") {
      title = L.get("title");
      helpURL = L.get("help");
      minWidth = atoi(L.get("minwidth", "0").c_str());
      hideMessage = L.get("message") == "hide";
    } else if (c == "box") {
      boxOn = eval(L.get("when"), false);
      if (!boxOn) continue;
      Box b;
      b.label = substitute(L.get("label"), argv);
      b.cols = atoi(L.get("cols", "1").c_str());
      boxes_.push_back(b);
      curBox = (int)boxes_.size() - 1;
      entries_.push_back({'B', curBox});
    } else if (c == "force") {
      Step st;
      st.type = Step::Force;
      st.target = L.get("name");
      st.value = L.get("value");
      st.when = L.get("when");
      st.silent = L.get("silent") == "1";
      steps_.push_back(st);
    } else if (c == "onedit") {
      editRules_.push_back({L.get("name"), L.get("set"), L.get("value"),
                            L.get("when")});
    } else if (c == "restored") {
      par_.vars[L.get("name")] = restoredValue(L.get("key"),
          substitute(L.get("default"), argv));
    } else if (c == "envvar") {
      const char *v = getenv(L.get("var").c_str());
      par_.vars[L.get("name")] = v ? string(v)
                                   : substitute(L.get("default"), argv);
    } else if (c == "filecount") {
      FileCount fc;
      fc.dir = L.get("dir");
      fc.file = L.get("file");
      fc.match = L.get("match", ".");
      try {
        std::regex re(fc.match);
      } catch (const std::regex_error&) {
        error = "filecount " + L.get("name") + ": bad match";
        return false;
      }
      counts_[L.get("name")] = fc;
    } else if (c == "status") {
      Step st;
      st.type = L.has("sum") ? Step::SumMsg : Step::StatusMsg;
      st.text = L.get("text");
      st.when = L.get("when");
      std::istringstream terms(L.get("sum"));
      for (string t; terms >> t; ) st.terms.push_back(t);
      toNumber(L.get("total", "0"), st.total);
      steps_.push_back(st);
    } else if (std::find(kinds, kinds + 10, c) != kinds + 10) {
      if (curBox < 0 || !boxOn || !eval(L.get("when"), false)) continue;
      Item it;
      it.kind = c;
      it.box = curBox;
      it.name = L.get("name");
      it.label = substitute(L.get("label"), argv);
      it.unit = L.get("unit");
      it.soft = substitute(L.get("soft"), argv);
      it.hard = substitute(L.get("hard"), argv);
      it.exportFlag = atoi(L.get("export", "0").c_str());
      it.exp = L.get("exp", "0") == "1";
      it.width = atoi(L.get("width", "0").c_str());
      it.startDisabled = L.get("start_disabled", "0") == "1";
      it.enableIf = L.get("enable_if");
      it.showIf = L.get("show_if");
      it.exportIf = L.get("export_if");
      it.first = L.get("first");
      it.second = L.get("second");
      it.def = L.get("default");
      it.target = L.get("target");
      it.file = L.get("file");
      it.key = L.get("key");
      it.compare = L.get("compare");
      if (c == "filenote" && it.target.empty()) it.target = it.key;
      if (c == "ligandpick") {
        it.first = L.get("other", "Other");
        it.choices.assign(1, it.first);
        it.urls.assign(1, "");
        it.shown = false;
      }
      Strings clauses = split(L.get("default_if"), ';');
      for (const string& cl : clauses) {
        size_t arrow = cl.find("=>");
        if (arrow == string::npos) continue;
        if (eval(cl.substr(0, arrow), false)) {
          it.def = trim(cl.substr(arrow + 2));
          break;
        }
      }
      it.def = substitute(it.def, argv);
      for (const string& cl : split(L.get("hard_if"), ';')) {
        size_t arrow = cl.find("=>");
        if (arrow != string::npos && eval(cl.substr(0, arrow), false)) {
          it.hard = substitute(trim(cl.substr(arrow + 2)), argv);
          break;
        }
      }
      if (c == "combo") {
        string ch = L.get("choices");
        if (!ch.empty() && ch[0] == '@') {
          Lists::const_iterator li = desc_.lists.find(ch.substr(1));
          if (li == desc_.lists.end()) {
            error = "unknown list " + ch;
            return false;
          }
          it.choices = li->second;
        } else it.choices = split(ch, '|');
        if (ch.empty()) it.choices.clear();
        for (const string& cl : split(L.get("choices_if"), ';')) {
          size_t arrow = cl.find("=>");
          if (arrow != string::npos && eval(cl.substr(0, arrow), true))
            it.choices.push_back(trim(cl.substr(arrow + 2)));
        }
        if (!isIn(it.choices, it.def)) {
          if (!it.def.empty() && !it.choices.empty())
            warnings_.push_back(it.name + ": default \"" + it.def +
                                "\" is not one of the choices");
          it.def = it.choices.empty() ? "" : it.choices[0];
        }
      } else if (c == "calcpick") {
        it.urls.push_back("");
        it.choices.push_back("(none)");
        std::ifstream f(par_.candidatesFile);
        string line;
        while (std::getline(f, line)) {
          Strings p = split(line, '\t');
          if (p.size() != 3) continue;
          it.urls.push_back(p[1]);
          it.choices.push_back(p[0] + " (" + p[2] + " structure)");
        }
        it.def = "";
      } else if (c == "ligandpick") {
        it.def = it.first;
      } else if (c == "filenote") {
        it.label.clear();
      } else if (c == "note") {
        for (size_t p; (p = it.label.find("\\n")) != string::npos; )
          it.label.replace(p, 2, "\n");
        it.text = it.label;
      } else if (c == "check") {
        it.def = it.def == "1" ? "1" : "0";
      } else if (c == "radiopair") {
        it.def = "0";
      } else if (c == "float" && it.def.empty()) {
        it.def = "0.0";
      } else if (c == "int" && it.def.empty()) {
        it.def = "0";
      }
      it.value = it.def;
      if (c == "int") it.value = normalize(it, it.def);
      save(it);
      items_.push_back(it);
      entries_.push_back({'I', (int)items_.size() - 1});
      if (!it.enableIf.empty() || !it.showIf.empty() || !it.compare.empty()) {
        Step st;
        st.type = Step::ItemRule;
        st.item = (int)items_.size() - 1;
        st.before = L.get("dep_before");
        steps_.push_back(st);
      }
    } else {
      error = "unknown command: " + c;
      return false;
    }
  }
  // dep_before=NAME: run this rule just before NAME's (wx evaluates in code
  // order, which can differ from the order the widgets are created in).
  for (size_t a = 0; a < steps_.size(); a++) {
    if (steps_[a].before.empty()) continue;
    int tgt = find(steps_[a].before);
    for (size_t b = 0; b < steps_.size() && tgt >= 0; b++) {
      if (steps_[b].type != Step::ItemRule || steps_[b].item != tgt) continue;
      Step mv = steps_[a];
      steps_.erase(steps_.begin() + a);
      if (b > a) b--;
      steps_.insert(steps_.begin() + b, mv);
      break;
    }
  }
  return true;
}

string Model::inventoryJson()
{
  transport_ = 0;
  view_ = 0;
  par_.readOnly = "ReadOnly";
  checkDependency();
  string o = "{\n \"title\": " + jstr(title) + ",\n \"widgets\": [";
  bool first = true;
  for (const Item& it : items_) {
    if (!it.isSetting()) continue;
    o += first ? "\n  " : ",\n  ";
    first = false;
    o += "{\"kind\": " + jstr(it.kind) + ", \"name\": " + jstr(it.name) +
         ", \"label\": " + jstr(it.label) + ", \"type\": " +
         jstr(typeName(it)) + ", \"choices\": " + jlist(it.choices) +
         ", \"default\": " + jstr(it.def) + ", \"value\": " +
         jstr(it.value) + ", \"export\": " +
         std::to_string(exportDeclared(it)) +
         ", \"unit\": " + jstr(unitOf(it)) + ", \"softRange\": " +
         jstr(it.soft) + ", \"hardRange\": " + jstr(it.hard) +
         ", \"enabled\": " + (it.enabled ? "true" : "false") + "}";
  }
  Strings notes;
  for (const Item& it : items_)
    if (it.kind == "note" && it.shown && !trim(it.label).empty())
      notes.push_back(it.label);
  o += "\n ],\n \"notes\": " + jlist(notes) + ",\n \"warnings\": " + jlist(warnings_) + "\n}\n";
  return o;
}

bool makeParams(const std::vector<std::string>& a, Params& p, long& port)
{
  if (a.size() < 17) return false;
  static const char *names[] = {"restore", "port", "restoreflag", "rw",
    "debug", "category", "theory", "runtype", "calc", "rxn", "symmetry",
    "nelec", "mult", "nfrozen", "nocc", "nvirt", "nmodes"};
  for (int i = 0; i < 17; i++) p.vars[names[i]] = a[i];
  p.vars["pointgroup"] = a[10];
  p.vars["calcname"] = a[8];
  p.restoreFile = a[0];
  port = atol(a[1].c_str());
  p.restoreFlag = a[2];
  p.readOnly = a[3];
  p.debug = a[4] == "DebugOn";
  // How many fragments the structure defines (set by the Calculation Editor).
  const char *f = getenv("ECCE_FRAGMENTS");
  p.vars["fragments"] = f && *f ? f : "0";
  // Whether the structure has a unit cell; a caller that does not say so
  // greys nothing.
  const char *cell = getenv("ECCE_CELL");
  p.vars["cell"] = cell && *cell ? cell : "1";
  const char *c = getenv("ECCE_QST_CANDIDATES");
  p.candidatesFile = c ? c : "";
  return true;
}

}  // namespace details
