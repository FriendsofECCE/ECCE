#ifndef STOREDFILES_HH
#define STOREDFILES_HH

#include <string>
#include <vector>

/**
 * Reads the stored/ folders of the example sets.  An installed set has them
 * in one archive, <set>/stored.zip (made by tools/examples/pack_stored.py),
 * because thousands of small files make an installation slow; the source tree
 * and the code packs have plain folders.  A path is the same either way:
 * <set>/[<topic>/]<example>/stored/...  An archive that holds the example is
 * taken before a folder, which may be left over from an older version.
 */
namespace StoredFiles {
  bool isDir(const std::string& path);

  // The files and folders in dir, sorted, without the .ecce-meta sidecars.
  std::vector<std::string> names(const std::string& dir);

  // True if there is such a file, also one that read() finds damaged.
  bool exists(const std::string& path);

  // The bytes of a file; false if it cannot be read or is damaged.
  bool read(const std::string& path, std::string& out);

  // Why an archive with these entries must not be unpacked, "" if it may be:
  // a name that leads out of its folder or that some system cannot write as
  // it is, or two names that are one file there.  An entry that ends in "/"
  // is a folder; X.gz counts as X, the name it is unpacked under.
  std::string badName(const std::vector<std::string>& entries);

  // Why the archive beside this path was refused, "" if none was.
  std::string refused(const std::string& path);
}

#endif
