///////////////////////////////////////////////////////////////////////////
// JobFailureReason.H
//
// Pure, dependency-free extraction of a specific "why did this job fail"
// reason from a code's primary output file (and, opportunistically, any
// stderr file already fetched alongside it -- e.g. Slurm's "slurm.err").
//
// This exists so JobStore.C's cleanup() can show something more useful
// than gensub's own "setting status to failed" line (which names the
// symptom gensub detected -- missing marker, missing file, unexpected
// core -- not the underlying cause).  Kept header-only, with no ECCE/X11
// dependencies, so it can be compiled and unit-tested with plain g++
// (see tests/jobstore).
///////////////////////////////////////////////////////////////////////////
#ifndef JOBFAILUREREASON_H
#define JOBFAILUREREASON_H

#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <regex>
#include <algorithm>

namespace JobFailureReason {

// ------------------------------------------------------------------------
// Read a whole file into a vector of lines.  Returns an empty vector if
// the file can't be opened -- callers just get no match from it, same as
// any other file with no recognizable content.
// ------------------------------------------------------------------------
inline std::vector<std::string> readLines(const std::string& path)
{
  std::vector<std::string> lines;
  std::ifstream ifs(path.c_str());
  if (!ifs)
    return lines;
  std::string line;
  while (std::getline(ifs, line))
    lines.push_back(line);
  return lines;
}

// Trim trailing '\r' (files fetched off a remote box are sometimes
// CRLF) and surrounding whitespace, for quoting a line cleanly.
inline std::string trimmed(const std::string& s)
{
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos)
    return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// Join lines [from, from+count) with spaces, for regexing across a
// short window when a real message wraps onto more than one line.
inline std::string window(const std::vector<std::string>& lines,
                           size_t from, size_t count)
{
  std::ostringstream oss;
  for (size_t i = from; i < lines.size() && i < from + count; i++) {
    if (i > from) oss << ' ';
    oss << lines[i];
  }
  return oss.str();
}

// Andy, 2026-09-27 (live feedback): "Now organizer bottom window is
// very verbose with failures" -- every reason returned by this header
// must fit on one line of the feedback bar, so callers never see a
// multi-line block.  Keep this short; truncate a raw quoted line
// rather than let it run on.
const size_t kMaxReasonLen = 140;

inline std::string truncate(const std::string& s, size_t maxLen = kMaxReasonLen)
{
  if (s.size() <= maxLen)
    return s;
  return s.substr(0, maxLen > 3 ? maxLen - 3 : maxLen) + "...";
}

// ------------------------------------------------------------------------
// Open MPI: "A request was made to bind that would require binding
// processes to more cpus than are available in your allocation" --
// gensub's own new ORCA "normal termination" marker check turns this
// into exit code 231 ("no ORCA TERMINATED NORMALLY"), which is truthful
// but tells the user nothing about *why* -- this is why (#-- Andy,
// 2026-09-27: "it doesn't tell us WHY... too many cores").
// ------------------------------------------------------------------------
inline bool matchOpenMpiBindOversubscribe(const std::vector<std::string>& lines,
                                           std::string& reason)
{
  static const std::regex trigger(
      "A request was made to bind that would require binding");
  static const std::regex procs("#processes:\\s*([0-9]+)");

  for (size_t i = 0; i < lines.size(); i++) {
    if (!std::regex_search(lines[i], trigger))
      continue;

    std::string blob = window(lines, i, 12);
    std::smatch m;
    std::ostringstream oss;
    if (std::regex_search(blob, m, procs)) {
      oss << m[1].str() << " MPI processes requested but not enough CPU "
          << "cores available -- lower the processor count.";
    } else {
      oss << "More MPI processes requested than CPU cores available -- "
          << "lower the processor count.";
    }
    reason = oss.str();
    return true;
  }
  return false;
}

// ------------------------------------------------------------------------
// Open MPI's other common startup refusal: not enough slots configured
// for the requested process count (as opposed to the binding-vs-cpus
// check above).
// ------------------------------------------------------------------------
inline bool matchOpenMpiNotEnoughSlots(const std::vector<std::string>& lines,
                                        std::string& reason)
{
  static const std::regex trigger("There are not enough slots available");
  static const std::regex slots("not enough slots available[^0-9]*([0-9]+)");

  for (size_t i = 0; i < lines.size(); i++) {
    if (!std::regex_search(lines[i], trigger))
      continue;

    std::string blob = window(lines, i, 6);
    std::smatch m;
    std::ostringstream oss;
    oss << "Not enough job slots";
    if (std::regex_search(blob, m, slots))
      oss << " for the " << m[1].str() << " process(es) requested";
    oss << " -- lower the processor count.";
    reason = oss.str();
    return true;
  }
  return false;
}

// ------------------------------------------------------------------------
// Slurm cancellations -- these come from slurm.err/slurm.out, not the
// code's own output file, when the queue itself killed the job.
// ------------------------------------------------------------------------
inline bool matchSlurmCancellation(const std::vector<std::string>& lines,
                                    std::string& reason)
{
  static const std::regex timeLimit("CANCELLED.*DUE TO TIME LIMIT");
  static const std::regex memLimit("[Ee]xceeded job memory limit");

  for (size_t i = 0; i < lines.size(); i++) {
    if (std::regex_search(lines[i], timeLimit)) {
      reason = "Job cancelled by the queue for exceeding its time limit "
                "-- request more walltime.";
      return true;
    }
    if (std::regex_search(lines[i], memLimit)) {
      reason = "Job killed by the queue for exceeding its memory limit "
                "-- request more memory.";
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------------
// Gaussian: "Error termination via Lnk1e in .../lNNN.exe", plus whatever
// specific error line precedes it (e.g. "QPErr --- A syntax error...").
// ------------------------------------------------------------------------
inline bool matchGaussianError(const std::vector<std::string>& lines,
                                std::string& reason)
{
  static const std::regex lnk1e("Error termination via Lnk1e in (\\S+)");

  for (size_t i = 0; i < lines.size(); i++) {
    std::smatch m;
    if (!std::regex_search(lines[i], m, lnk1e))
      continue;

    // Gaussian's actual diagnostic (QPErr, a route-card parse error,
    // etc) is somewhere in the handful of non-blank lines right before
    // the Lnk1e termination line -- there can be a line or two of
    // parser-internal context (a quoted fragment of the bad input, a
    // cursor position) in between.  Collect a short backward window and
    // prefer whichever line names an actual error over the nearest one.
    std::vector<std::string> backLines;
    for (size_t j = i; j-- > 0 && backLines.size() < 5; ) {
      std::string t = trimmed(lines[j]);
      if (!t.empty())
        backLines.push_back(t);
    }
    std::string preceding;
    static const std::regex errWord("[Ee]rr(or)?\\b");
    for (size_t k = 0; k < backLines.size(); k++) {
      if (std::regex_search(backLines[k], errWord)) {
        preceding = backLines[k];
        break;
      }
    }
    if (preceding.empty() && !backLines.empty())
      preceding = backLines[0];

    // No general translation table for Gaussian's own error text (it's
    // one of many parser/runtime diagnostics) -- quote whichever single
    // line actually names the problem, truncated so it can never turn
    // into a multi-line block in the feedback bar.
    reason = "\"" + truncate(!preceding.empty() ? preceding
                                                 : trimmed(lines[i])) + "\"";
    return true;
  }
  return false;
}

// ------------------------------------------------------------------------
// NWChem: "There is an error in the input file" and the block naming
// what's wrong that follows it.
// ------------------------------------------------------------------------
inline bool matchNWChemInputError(const std::vector<std::string>& lines,
                                   std::string& reason)
{
  static const std::regex trigger("There is an error in the input file");

  for (size_t i = 0; i < lines.size(); i++) {
    if (!std::regex_search(lines[i], trigger))
      continue;

    // NWChem prints the offending directive/module name on the first
    // non-blank, non-separator line right after this banner (the
    // banner itself is usually followed by a row of dashes) -- that
    // single line is the useful part, not the banner or the dashes.
    static const std::regex separator("^[-=]+$");
    std::string detail;
    for (size_t j = i + 1; j < lines.size(); j++) {
      std::string t = trimmed(lines[j]);
      if (t.empty() || std::regex_match(t, separator)) continue;
      detail = t;
      break;
    }
    reason = "\"There is an error in the input file: " +
             truncate(detail, kMaxReasonLen - 12) + "\"";
    return true;
  }
  return false;
}

// ------------------------------------------------------------------------
// ORCA's own generic error markers, used only once the more specific
// Open MPI checks above have had a chance to fire (ORCA's startup abort
// on an MPI oversubscribe is exit-0 and prints no "ERROR" of its own --
// see the Open MPI matchers).
// ------------------------------------------------------------------------
inline bool matchOrcaError(const std::vector<std::string>& lines,
                            std::string& reason)
{
  static const std::regex fileError("\\[file [^\\]]*\\]:\\s*$");
  static const std::regex errorWord("\\bERROR\\b");

  static const std::regex thirdDeriv("Third functional derivative");

  // Analytic Raman with a B88 functional. Checked first: the "INPUT ERROR"
  // box above the sentence would otherwise be the whole reason.
  for (size_t i = 0; i < lines.size(); i++) {
    if (std::regex_search(lines[i], thirdDeriv)) {
      std::string text = trimmed(lines[i]);
      for (size_t j = i + 1; j < lines.size() && j < i + 4 &&
                             text.back() != '.'; j++) {
        std::string t = trimmed(lines[j]);
        if (t.empty()) break;
        text += " " + t;
      }
      reason = "\"" + truncate(text) + "\"";
      return true;
    }
  }

  for (size_t i = 0; i < lines.size(); i++) {
    if (std::regex_search(lines[i], fileError)) {
      // ORCA's "[file orca_tools/qcmsg.cpp, line 394]:" is a source
      // pointer with no message of its own -- the actual text ("....
      // aborting the run" or similar) is the next non-blank line, and
      // is the only part worth showing.
      std::string detail;
      for (size_t j = i + 1; j < lines.size(); j++) {
        std::string t = trimmed(lines[j]);
        if (t.empty()) continue;
        detail = t;
        break;
      }
      reason = "\"" + truncate(!detail.empty() ? detail
                                                 : trimmed(lines[i])) + "\"";
      return true;
    }
    if (std::regex_search(lines[i], errorWord)) {
      // A boxed "ERROR !!!" says nothing itself; its first sentence below
      // ("The optimization did not converge but reached ...") is the reason.
      std::string text = trimmed(lines[i]);
      if (std::regex_match(text, std::regex("ERROR[\\s!:]*"))) {
        std::string sentence;
        for (size_t j = i + 1; j < lines.size(); j++) {
          std::string t = trimmed(lines[j]);
          if (t.empty() || t.find_first_not_of("-=*") == std::string::npos) {
            if (sentence.empty()) continue;
            break;
          }
          sentence += (sentence.empty() ? "" : " ") + t;
          if (t.back() == '.') break;
        }
        if (!sentence.empty()) text = sentence;
      }
      reason = "\"" + truncate(text) + "\"";
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------------
// Quantum ESPRESSO (pw.x).  Without convergence it prints "convergence NOT
// achieved after N iterations: stopping" and exits with status 2, which
// would otherwise be shown as "job exited with status 2".  Its other
// failures are boxed: "Error in routine <name> (<code>):" and the message.
// ------------------------------------------------------------------------
inline bool matchQuantumEspressoError(const std::vector<std::string>& lines,
                                       std::string& reason)
{
  static const std::regex noConv(
      "convergence NOT achieved after\\s+([0-9]+) iterations");
  static const std::regex routine("Error in routine\\s+(\\S+)");

  for (size_t i = 0; i < lines.size(); i++) {
    std::smatch m;
    if (std::regex_search(lines[i], m, noConv)) {
      reason = "The self-consistent field did not converge in " + m[1].str() +
               " iterations -- check the structure, lower the mixing factor "
               "or raise the iteration limit in Theory Details.";
      return true;
    }
    if (std::regex_search(lines[i], m, routine)) {
      std::string detail;
      for (size_t j = i + 1; j < lines.size(); j++) {
        std::string t = trimmed(lines[j]);
        if (t.empty()) continue;
        detail = t;
        break;
      }
      reason = "pw.x stopped in " + m[1].str() + ": \"" +
               truncate(detail, 90) + "\"";
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------------
// CP2K.  Every error ends the run with a box:
//    * [ABORT]
//    *  \___/     <message, wrapped over lines>
//    *    |
//    *  O/|
// An SCF that does not converge in MAX_SCF steps is the common one and gets
// advice; the others show the message.
// ------------------------------------------------------------------------
inline bool matchCp2kError(const std::vector<std::string>& lines,
                           std::string& reason)
{
  static const std::regex leaving(
      "Leaving inner SCF loop after reaching\\s+([0-9]+) steps");
  std::string steps;
  for (size_t i = 0; i < lines.size(); i++) {
    std::smatch m;
    if (std::regex_search(lines[i], m, leaving))
      steps = m[1].str();
    if (lines[i].find("[ABORT]") == std::string::npos)
      continue;
    std::string text;
    for (size_t j = i + 1; j < lines.size() && j < i + 12; j++) {
      if (lines[j].find("O/|") != std::string::npos)
        break;
      std::string t = lines[j];
      size_t at = t.find("\\___/");
      if (at != std::string::npos)
        t = t.substr(at + 5);
      // Drop the box's own frame: a leading and a trailing '*', the
      // source position at the end, and the drawing's '|'.
      t = trimmed(t);
      while (!t.empty() && (t[0] == '*' || t[0] == '|'))
        t = trimmed(t.substr(1));
      while (!t.empty() && t[t.size() - 1] == '*')
        t = trimmed(t.substr(0, t.size() - 1));
      if (t.empty())
        continue;
      text += (text.empty() ? "" : " ") + t;
    }
    if (text.find("SCF run NOT converged") != std::string::npos) {
      reason = "The self-consistent field did not converge" +
               (steps.empty() ? std::string() : " in " + steps + " steps") +
               " -- raise Max. SCF Iterations, or try the CG minimizer with "
               "the FULL_ALL preconditioner, in Theory Details.";
      return true;
    }
    if (!text.empty()) {
      reason = "CP2K stopped: \"" + truncate(text, 110) + "\"";
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------------
// GROMACS tools end a failure with a box:
//   Program:     gmx pdb2gmx, version ...
//   Fatal error:
//   <paragraph>
// The paragraph is the reason.  grompp's own box only counts its errors
// ("There was 1 error in input file(s)"); the cause is the "ERROR n [file
// ..., line ...]:" paragraph above it, so that is quoted instead.
// ------------------------------------------------------------------------
inline std::string paragraphAfter(const std::vector<std::string>& lines,
                                   size_t i)
{
  std::string text;
  for (size_t j = i + 1; j < lines.size(); j++) {
    std::string t = trimmed(lines[j]);
    if (t.empty()) {
      if (text.empty()) continue;
      break;
    }
    text += (text.empty() ? "" : " ") + t;
  }
  return text;
}

inline bool matchGromacsError(const std::vector<std::string>& lines,
                               std::string& reason)
{
  static const std::regex program("^Program:\\s+(gmx\\S*)\\s+([A-Za-z0-9_]+)");
  static const std::regex grompErr("^ERROR\\s+[0-9]+\\s+\\[file ");
  static const std::regex fatal("^Fatal error:\\s*$");

  for (size_t i = 0; i < lines.size(); i++) {
    std::smatch m;
    if (!std::regex_search(lines[i], m, program))
      continue;
    std::string tool = m[1].str() + " " + m[2].str();
    // Program: is followed by "Source file:" and a blank line, then
    // "Fatal error:".
    size_t f = i + 1;
    while (f < lines.size() && f < i + 6 && !std::regex_search(lines[f], fatal))
      f++;
    if (f >= lines.size() || !std::regex_search(lines[f], fatal))
      continue;
    std::string detail;
    if (m[2].str() == "grompp") {
      for (size_t e = 0; e < i; e++) {
        if (std::regex_search(lines[e], grompErr)) {
          detail = paragraphAfter(lines, e);
          break;
        }
      }
    }
    if (detail.empty())
      detail = paragraphAfter(lines, f);
    if (detail.empty())
      continue;
    if (m[2].str() == "genion" &&
        detail.find("No more replaceable solvent") != std::string::npos) {
      // short enough to survive truncate(): the advice is the point
      reason = tool + ": no more replaceable solvent. Lower the Minimum ion "
               "distance in the Prepare editor.";
      return true;
    }
    reason = tool + ": \"" + truncate(detail, kMaxReasonLen - tool.size() - 6) +
             "\"";
    return true;
  }
  return false;
}

// ------------------------------------------------------------------------
// CREST stops after its first optimisation when the bonding changed ("A
// topology change was seen in the initial geometry optimization"); its own
// ERROR STOP line says nothing of that.  With --noreftopo CREST goes on
// ("Taking new topology as reference"), which is not an error.
// ------------------------------------------------------------------------
inline bool matchCrestTopologyStop(const std::vector<std::string>& lines,
                                   std::string& reason)
{
  bool stop = false, goOn = false;
  size_t atomsAt = lines.size();
  for (size_t i = 0; i < lines.size(); i++) {
    if (lines[i].find("A topology change was seen in the initial geometry "
                      "optimization") != std::string::npos)
      stop = true;
    if (lines[i].find("Taking new topology as reference") != std::string::npos)
      goOn = true;
    if (atomsAt == lines.size() &&
        lines[i].find("Topology change compared to the input affects atoms")
            != std::string::npos)
      atomsAt = i;
  }
  if (!stop || goOn)
    return false;
  // The atom numbers follow on the next line(s), up to the first text line.
  std::string atoms;
  for (size_t j = atomsAt + 1; j < lines.size() && j < atomsAt + 6; j++) {
    const std::string t = trimmed(lines[j]);
    if (t.empty() || t.find_first_not_of("0123456789 \t,") != std::string::npos)
      break;
    std::string u = t, tok;
    for (size_t k = 0; k < u.size(); k++) if (u[k] == ',') u[k] = ' ';
    std::istringstream in2(u);
    while (in2 >> tok) atoms += (atoms.empty() ? "" : " ") + tok;
  }
  reason = "CREST: bonding changed in the first optimisation" +
           (atoms.empty() ? std::string() : " (atoms " + atoms + ")") +
           "; check the start structure (crestopt.log) or use --noreftopo";
  return true;
}

// ecce-qm says why it stopped on one "ecce-qm: " line.  Its stderr shares the
// file with a buffered stdout, so the line need not be the last one, and the
// lines that report no failure are passed over.  ts_no_barrier is the same
// sentence on stdout, where no other output can cut into it.
// ------------------------------------------------------------------------
inline bool matchEcceQmError(const std::vector<std::string>& lines,
                             std::string& reason)
{
  static const std::string kBarrier = "ts_no_barrier ", kSelf = "ecce-qm: ";
  static const char *kHarmless[] = {"warning:", "note:", "starting orbitals",
                                    "results.h5", "analytic Hessian"};
  std::string found;
  for (size_t i = lines.size(); i-- > 0; ) {
    if (lines[i].compare(0, kBarrier.size(), kBarrier) == 0) {
      found = trimmed(lines[i].substr(kBarrier.size()));
      break;
    }
    if (!found.empty() || lines[i].compare(0, kSelf.size(), kSelf) != 0)
      continue;
    const std::string text = trimmed(lines[i].substr(kSelf.size()));
    bool harmless = false;
    for (const char *h : kHarmless)
      harmless = harmless || text.compare(0, std::string(h).size(), h) == 0;
    if (!harmless) found = text;
  }
  if (found.empty())
    return false;
  reason = "ECCE-QM: " + found;
  return true;
}

// ------------------------------------------------------------------------
// A module that is missing on the node the job ran on.  The job script says
// which and where (scripts/gensub, ecce_module); in outputs from before that,
// Lmod's or the Tcl modules' own words are there, without the node.
// ------------------------------------------------------------------------
inline std::string moduleReason(const std::string& names, const std::string& node)
{
  std::string shown;
  size_t count = 0;
  std::istringstream in(names);
  for (std::string one; in >> one; count++)
    shown += (count ? ", " : "") + one;
  const std::string head = count > 1 ? "The modules " : "The module ";
  const std::string tail = " could not be loaded on " +
      (node.empty() ? std::string("the compute node") : "the node " + node) +
      "; choose other nodes or another module in Register Machines";
  // Shorten the names, not the advice.
  const size_t used = head.size() + tail.size();
  const size_t room = used + 20 < kMaxReasonLen ? kMaxReasonLen - used : 20;
  return head + truncate(shown, room) + tail;
}

// The script's own lines, in the last log block of an output or in a stderr
// file.  `stopped`: the script ended the job there, so this is the cause.
inline bool findModuleNote(const std::vector<std::string>& lines,
                           std::string& names, std::string& node, bool& stopped)
{
  static const std::string kNote = "ECCE: could not load on the node ";
  static const std::string kStop = "was not found without the module; the job stops here";
  names.clear(); node.clear(); stopped = false;
  for (const std::string& line : lines) {
    // An output that is appended to still has the log of the run before.
    if (line.find("-----ECCE Log Information-----") != std::string::npos) {
      names.clear(); node.clear(); stopped = false;
    } else if (line.compare(0, kNote.size(), kNote) == 0) {
      const size_t at = line.find(": module ", kNote.size());
      if (at == std::string::npos) continue;
      node = line.substr(kNote.size(), at - kNote.size());
      node = node.substr(0, node.find('.'));
      const std::string more = trimmed(line.substr(at + 9));
      if ((" " + names + " ").find(" " + more + " ") == std::string::npos)
        names += (names.empty() ? "" : " ") + more;
    } else if (line.compare(0, 6, "ECCE: ") == 0 &&
               line.find(kStop) != std::string::npos) {
      stopped = true;
    }
  }
  return !names.empty();
}

inline std::string unknownModules(const std::vector<std::string>& lines)
{
  static const std::regex quoted("\"([^\"\\s]+)\"");
  static const std::regex tcl("Unable to locate a modulefile for '([^']+)'");
  std::string names;
  auto add = [&](const std::string& one) {
    if ((" " + names + " ").find(" " + one + " ") == std::string::npos)
      names += (names.empty() ? "" : " ") + one;
  };
  for (size_t i = 0; i < lines.size(); i++) {
    std::smatch m;
    if (std::regex_search(lines[i], m, tcl)) { add(m[1]); continue; }
    if (lines[i].find("module(s) are unknown:") == std::string::npos &&
        lines[i].find("exist but cannot be loaded as requested:") == std::string::npos)
      continue;
    // The names follow, on this line or the next ones up to an empty line.
    std::string text = lines[i].substr(lines[i].rfind("ed:") != std::string::npos
                                       ? lines[i].rfind("ed:") : lines[i].find("unknown:"));
    for (size_t j = i + 1; j < lines.size() && j < i + 5 && !trimmed(lines[j]).empty(); j++)
      if (lines[j].find("module spider") == std::string::npos)
        text += " " + lines[j];
    for (std::sregex_iterator it(text.begin(), text.end(), quoted), end; it != end; ++it)
      add((*it)[1]);
  }
  return names;
}

// The shell, mpirun or the loader did not find a program or its library.
inline bool programNotFound(const std::vector<std::string>& lines)
{
  static const std::regex shell(
      ": (line )?[0-9]+: (\\S+): (not found|command not found|"
      "No such file or directory)\\s*$");
  for (const std::string& line : lines) {
    if (line.size() > 1000) continue;
    std::smatch m;
    if (line.find("ound") == std::string::npos && line.find("No such file") == std::string::npos &&
        line.find("shared libraries") == std::string::npos &&
        line.find("unable to find the specified executable") == std::string::npos)
      continue;
    if (std::regex_search(line, m, shell)) {
      if (m[2] != "module" && m[2] != "ml") return true;
      continue;
    }
    if (line.find("error while loading shared libraries") != std::string::npos ||
        line.find("unable to find the specified executable") != std::string::npos)
      return true;
  }
  return false;
}

inline std::string moduleStopReason(const std::vector<std::string>& filePaths)
{
  for (const std::string& path : filePaths) {
    std::string names, node;
    bool stopped = false;
    if (findModuleNote(readLines(path), names, node, stopped) && stopped)
      return moduleReason(names, node);
  }
  return "";
}

inline std::string moduleMissingReason(const std::vector<std::string>& filePaths)
{
  std::string names, node, old;
  bool absent = false;
  for (const std::string& path : filePaths) {
    const std::vector<std::string> lines = readLines(path);
    absent = absent || programNotFound(lines);
    bool stopped = false;
    std::string n, where;
    if (names.empty() && findModuleNote(lines, n, where, stopped)) {
      names = n;
      node = where;
    }
    if (old.empty()) old = unknownModules(lines);
  }
  if (!absent || (names.empty() && old.empty())) return "";
  return names.empty() ? moduleReason(old, "") : moduleReason(names, node);
}

// ------------------------------------------------------------------------
// Try every known pattern, in priority order (most specific/actionable
// first), across the primary output file and then any auxiliary files
// (stderr, etc) already available locally.  Returns "" if nothing
// recognizable was found -- callers should fall back to gensub's own
// line, and ultimately the generic numeric-status decode.
// ------------------------------------------------------------------------
inline std::string extractReason(const std::vector<std::string>& filePaths)
{
  typedef bool (*Matcher)(const std::vector<std::string>&, std::string&);
  static const Matcher matchers[] = {
    matchCrestTopologyStop,   // before ORCA's loose "ERROR" match
    matchOpenMpiBindOversubscribe,
    matchOpenMpiNotEnoughSlots,
    matchSlurmCancellation,
    matchGaussianError,
    matchNWChemInputError,
    matchQuantumEspressoError,
    matchCp2kError,
    matchGromacsError,
    matchEcceQmError,
    matchOrcaError,
  };

  const std::string stop = moduleStopReason(filePaths);
  if (!stop.empty())
    return stop;

  for (size_t f = 0; f < filePaths.size(); f++) {
    // Before stderr is read for a loose "ERROR", which the Tcl modules print,
    // but after the code's own words: a code that ran was found.
    if (f == 1) {
      const std::string missing = moduleMissingReason(filePaths);
      if (!missing.empty())
        return missing;
    }
    std::vector<std::string> lines = readLines(filePaths[f]);
    if (lines.empty())
      continue;
    for (size_t m = 0; m < sizeof(matchers)/sizeof(matchers[0]); m++) {
      std::string reason;
      if (matchers[m](lines, reason))
        return truncate(reason);
    }
  }
  return filePaths.size() == 1 ? moduleMissingReason(filePaths) : "";
}

// ------------------------------------------------------------------------
// Pointer to the queue system's stderr file, which is kept in Outputs:
// " (see slurm.err in Outputs: <its last non-empty line>)".  Empty when the
// file is missing or has no text, so the reason is left as it was.
// ------------------------------------------------------------------------
inline std::string schedulerErrNote(const std::string& name,
                                    const std::string& path,
                                    bool schedulerLine = false)
{
  std::vector<std::string> lines = readLines(path);
  std::string last;
  // For a job the scheduler ended, its own message (slurmstepd: ... oom_kill,
  // ... DUE TO TIME LIMIT) follows the code's stderr; prefer it.
  for (int pass = schedulerLine ? 0 : 1; pass < 2 && last.empty(); pass++)
    for (size_t i = lines.size(); i > 0 && last.empty(); i--) {
      const std::string& l = lines[i-1];
      if (pass == 0 && l.find("slurmstepd") == std::string::npos)
        continue;
      size_t b = l.find_first_not_of(" \t\r");
      if (b != std::string::npos)
        last = l.substr(b, l.find_last_not_of(" \t\r") - b + 1);
    }
  if (last.empty())
    return "";
  if (last.size() > 160)
    last = last.substr(0, 157) + "...";
  return " (see " + name + " in Outputs: " + last + ")";
}

// ------------------------------------------------------------------------
// The reason as the Progress box shows it: the scheduler note's quoted line
// is shortened to ~100 characters so the "Incomplete:" line stays readable
// (the full line is in slurm.err in Outputs), while everything else -- in
// particular CP2K's HFX estimate sentence, which callers append after the
// note -- stays whole.  Display-only: the stored reason (run log, ecce-*
// tools) is not changed.
// ------------------------------------------------------------------------
inline std::string reasonForProgressBox(const std::string& reason)
{
  static const std::string kNote = " (see ";
  static const std::string kInOutputs = " in Outputs: ";
  static const std::string kHfx = " CP2K's HFX estimate: ";
  const size_t at = reason.find(kNote);
  if (at == std::string::npos)
    return reason;
  const size_t outputs = reason.find(kInOutputs, at);
  if (outputs == std::string::npos)
    return reason;
  const size_t lineStart = outputs + kInOutputs.size();
  // The note's quoted line runs to its closing ')'.  A ')' inside the quoted
  // slurm line -- the OOM killer's "(1234 MB > 1024 MB)" -- is not that, so
  // take the LAST ')' before the CP2K HFX sentence when one follows the note
  // (the sentence's own ')' is after its "estimate: "), else the last one.
  const size_t hfx = reason.find(kHfx, lineStart);
  const size_t lineEnd = hfx == std::string::npos ? reason.rfind(')')
                                                  : reason.rfind(')', hfx);
  if (lineEnd == std::string::npos || lineEnd <= lineStart)
    return reason;
  const size_t len = lineEnd - lineStart;
  if (len <= 100)
    return reason;
  return reason.substr(0, lineStart) + reason.substr(lineStart, 100) +
         "\xe2\x80\xa6" + reason.substr(lineEnd);
}

// ------------------------------------------------------------------------
// CP2K hybrids print an HFX_MEM_INFO block each SCF step.  When the
// scheduler killed the job for out of memory, the LAST block's two
// program-size lines and its ERI RAM line make a short estimate; "" when
// the text has no complete block.  Takes the raw output text.
// ------------------------------------------------------------------------
inline std::string hfxMemoryNote(const std::string& text)
{
  const std::string tag = "HFX_MEM_INFO|";
  std::istringstream in(text);
  std::string line, before, after, ram;
  while (std::getline(in, line)) {
    size_t at = line.find(tag);
    if (at == std::string::npos)
      continue;
    const std::string rest = trimmed(line.substr(at + tag.size()));
    size_t colon = rest.find_last_of(':');
    if (colon == std::string::npos)
      continue;
    const std::string value = trimmed(rest.substr(colon + 1));
    if (rest.find("Est. max. program size before HFX") != std::string::npos) {
      before = value;   // a new block starts here
      after.clear();
      ram.clear();
    } else if (rest.find("Est. max. program size after HFX") !=
               std::string::npos) {
      after = value;
    } else if (rest.find("Total memory consumption ERI's RAM") !=
               std::string::npos) {
      ram = value;
    }
  }
  if (before.empty() || after.empty() || ram.empty())
    return "";
  return "CP2K's HFX estimate: program size " + before + " MiB before HFX, " +
         after + " MiB after; ERIs in RAM " + ram +
         " MiB (set the memory per rank, or fewer ranks per node).";
}

// ------------------------------------------------------------------------
// A job that runs all umbrella windows, from its table (one line per window,
//   ECCE-WINDOW <number> <distance> <state> <phase> <ps> <of ps> [reason]):
// how many are finished, and what became of each of the others.  "" when
// there is no table.  "running" means stopped here: the job is over.
// ------------------------------------------------------------------------
inline std::string windowsNote(const std::string& path)
{
  const size_t maxNamed = 6;
  int total = 0, done = 0;
  std::vector<std::string> named;
  std::string idle;                 // the windows never begun: "4-9, 12"
  int first = 0, last = 0;
  size_t idleCount = 0;
  auto closeRange = [&]() {
    if (first == 0) return;
    idle += (idle.empty() ? "" : ", ") + std::to_string(first);
    if (last > first) idle += "-" + std::to_string(last);
    first = last = 0;
  };
  for (const std::string& line : readLines(path)) {
    std::istringstream in(line);
    std::string tag, distance, state, phase, ps, of, reason;
    int number = 0;
    if (!(in >> tag >> number >> distance >> state >> phase >> ps >> of) ||
        tag != "ECCE-WINDOW")
      continue;
    std::getline(in, reason);
    reason = trimmed(reason);
    total++;
    if (state == "done") {
      done++;
    } else if (state == "waiting") {
      idleCount++;
      if (first != 0 && number != last + 1) closeRange();
      if (first == 0) first = number;
      last = number;
    } else {
      std::string text = "window " + std::to_string(number) + " at " + distance + " nm ";
      if (state == "failed")
        text += "failed (" + phase + ")" + (reason.empty() ? "" : ": " + truncate(reason, 160));
      else
        text += "was stopped in the " + phase + " at " + ps + " of " + of + " ps";
      named.push_back(text);
    }
  }
  closeRange();
  if (total == 0) return "";
  std::string note = std::to_string(done) + " of " + std::to_string(total) +
                     " umbrella windows are finished";
  for (size_t i = 0; i < named.size() && i < maxNamed; i++)
    note += "; " + named[i];
  if (named.size() > maxNamed)
    note += "; " + std::to_string(named.size() - maxNamed) + " more did not finish";
  if (idleCount > 0)
    note += std::string("; window") + (idleCount > 1 ? "s " : " ") + idle +
            (idleCount > 1 ? " were" : " was") + " not run";
  return note + ".";
}

// The job's own script says it was told to stop.  A crash of the machine
// leaves the same table but not this line.
inline bool windowsStopped(const std::string& outputPath)
{
  for (const std::string& line : readLines(outputPath))
    if (line.compare(0, 21, "ECCE-WINDOWS stopped:") == 0) return true;
  return false;
}

} // namespace JobFailureReason

#endif // JOBFAILUREREASON_H
