#ifndef STOREDCALCCOPY_HH
#define STOREDCALCCOPY_HH

#include <functional>
#include <set>
#include <string>

class EcceURL;
class Resource;

/**
 * Copies a calculation that was parsed once, at packaging time, into a
 * project: files by PUT and properties by PROPPATCH through the EDSI, so it
 * works on the data server and in local mode alike.  The source is a
 * directory in FileEDSI's layout (files plus one .ecce-meta sidecar per
 * directory).  What belongs to the person or machine that made the copy
 * (owner, dates, job directory, launch host) is not copied; the new
 * calculation gets its own.
 */
namespace StoredCalcCopy {
  // "<format> <fnv1a-64 of the output file> <size>": what a pre-parsed copy
  // records about the output it was made from.
  std::string stampOf(const std::string& outputFile);

  // True if dir/stamp says the copy was made from this output by this format.
  bool isCurrent(const std::string& dir, const std::string& outputFile);

  // The first line of dir/stamp, "" if there is none.
  std::string storedStamp(const std::string& dir);

  // The annotation recorded in a stored calculation folder's sidecar.
  std::string annotation(const std::string& calcDir);

  // The name of the one calculation folder inside a pre-parsed copy, or "".
  std::string calcName(const std::string& dir);

  // Decompress the gzip file src into the string out; false if it cannot
  // be read.  A shipped example output or a stored copy's file named
  // <name>.gz stands for <name>.
  bool gunzip(const std::string& src, std::string& out);

  // identity below: "<set>/<topic and example folders>/<calc>", where the
  // example is shipped (data/client/examples), so that a copy is known as
  // the copy of that example and of no other.
  //
  // True if the calculation is still the copy ECCE made of a stored one and
  // of the same input as srcDir: stamped, never run, no file, property or
  // annotation of the user's (note: the text ECCE gave it), the name the same
  // in upper and lower case.  In doubt false, with the reason in why.
  //  A copy that recorded its fingerprint is untouched only while it has it.
  //  One without is untouched as well when its fingerprint is in earlier
  //  ("<calc> <fingerprint>", from data/client/examples/earlier-copies.txt),
  //  so a newer shipped example does not keep an older copy.
  bool untouched(const EcceURL& calc, const std::string& srcDir,
                 const std::string& identity, const std::string& note,
                 std::string& why, const std::set<std::string>* earlier = 0);
  // The same test for a copy of an example the set no longer ships, so there
  // is no stored source to compare with: never run, and exactly what ECCE
  // copied, by the fingerprint it recorded or one in earlier (whole line)
  // taken with the identity the last release that shipped it gave.  In
  // doubt false, with the reason in why.
  bool unchangedSinceCopied(const EcceURL& calc, const std::string& identity,
                            std::string& why,
                            const std::set<std::string>* earlier = 0);
  // "<identity, files, properties> <annotation>" hashes of a calculation:
  // every file's content and every resource's properties count, but not
  // viewing it (reviewed), ECCE's own bookkeeping, nor the picture the
  // viewer renders.  "" if it cannot be read or holds a hidden file.
  std::string fingerprint(const EcceURL& calc, const std::string& identity);
  // Record the calculation's fingerprint as it is now, after ECCE's own
  // additions to a fresh copy (its note, the workflow it joins), so that
  // untouched() sees any later change, a cleared note too.
  bool seal(const EcceURL& calc, const std::string& identity);
  // Copy the tree at srcDir (<example>/stored/<calc>) into project as
  // calcName (a file X.gz as X) and record its stamp and fingerprint.  It
  // takes its name only when complete; with replace, a calculation of that
  // name goes only then, and only while stillUntouched (if given) says so
  // of it right before.  On failure nothing is changed and why says what
  // went wrong.
  bool copy(Resource *project, const std::string& srcDir,
            const std::string& calcName, const std::string& identity,
            std::string& why, bool replace = false,
            const std::function<bool(const EcceURL&)>& stillUntouched = {});
}
#endif
