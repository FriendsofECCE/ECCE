#pragma once
// SHA-256 (FIPS 180-4) of a stream, in lower-case hexadecimal digits.
// ECCE links no cryptography library on every platform.

#include <istream>
#include <string>

namespace eccml {
std::string sha256(std::istream& in);
}  // namespace eccml
