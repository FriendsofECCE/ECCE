/**
 * @file
 *
 * Takes passwords, keys and tokens out of text that leaves the computer in a
 * problem report (#1100). packaging/ecce-diagnose has the same rules as a
 * shell function for people who run it by itself. No wx here.
 */
#ifndef SECRETMASK_HH
#define SECRETMASK_HH

#include <cstdio>
#include <string>

namespace SecretMask
{
  /// The text with every secret-looking value replaced by "<masked>": what
  /// follows a name such as password, token, secret or key and "=" or ":",
  /// the password in a URL, the argument of --password and the like, a bearer
  /// token, tokens of known shape and private key blocks. Rather too much
  /// than too little; tests/reportproblem/masking.txt has examples.
  std::string mask(const std::string& text);

  /// The same from one open file to another, with one line at a time in
  /// memory. False when reading or writing fails.
  bool mask(std::FILE* in, std::FILE* out);
}

#endif
