#ifndef STOREDCALCCOPY_HH
#define STOREDCALCCOPY_HH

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
  // records about the output it was made from.  dir/stamp may add " <number>":
  // the same output stored anew, so that users get the better copy.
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

  // True if the calculation is still the copy ECCE made of a stored one and
  // of the same input as srcDir: stamped, never run, no file, property or
  // annotation of the user's (note: the text ECCE gave it), the name the same
  // in upper and lower case.  In doubt false, with the reason in why.
  bool untouched(const EcceURL& calc, const std::string& srcDir,
                 const std::string& note, std::string& why);
  // Copy the tree at srcDir (<example>/stored/<calc>) into project as
  // calcName (a file X.gz as X) and record its stamp.  It takes its name only
  // when complete; with replace, a calculation of that name goes only then.
  // On failure nothing is changed and why says what went wrong.
  bool copy(Resource *project, const std::string& srcDir,
            const std::string& calcName, std::string& why,
            bool replace = false);
}
#endif
