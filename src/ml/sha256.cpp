#include "sha256.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace eccml {
namespace {

const uint32_t kRound[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

uint32_t turn(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void block(std::array<uint32_t, 8>& h, const unsigned char* p) {
  uint32_t w[64];
  for (int k = 0; k < 16; ++k)
    w[k] = uint32_t(p[4 * k]) << 24 | uint32_t(p[4 * k + 1]) << 16 | uint32_t(p[4 * k + 2]) << 8 | p[4 * k + 3];
  for (int k = 16; k < 64; ++k)
    w[k] = w[k - 16] + (turn(w[k - 15], 7) ^ turn(w[k - 15], 18) ^ (w[k - 15] >> 3)) + w[k - 7] +
           (turn(w[k - 2], 17) ^ turn(w[k - 2], 19) ^ (w[k - 2] >> 10));
  std::array<uint32_t, 8> s = h;
  for (int k = 0; k < 64; ++k) {
    const uint32_t a = s[0], e = s[4];
    const uint32_t t1 = s[7] + (turn(e, 6) ^ turn(e, 11) ^ turn(e, 25)) + ((e & s[5]) ^ (~e & s[6])) + kRound[k] + w[k];
    const uint32_t t2 = (turn(a, 2) ^ turn(a, 13) ^ turn(a, 22)) + ((a & s[1]) ^ (a & s[2]) ^ (s[1] & s[2]));
    s = {t1 + t2, s[0], s[1], s[2], s[3] + t1, s[4], s[5], s[6]};
  }
  for (size_t k = 0; k < 8; ++k) h[k] += s[k];
}

}  // namespace

std::string sha256(std::istream& in) {
  std::array<uint32_t, 8> h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  std::vector<unsigned char> b(size_t(1) << 20);
  uint64_t total = 0;
  size_t have = 0;
  do {  // every read but the last fills the buffer, a whole number of blocks
    in.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
    have = size_t(in.gcount());
    total += have;
    for (size_t at = 0; at + 64 <= have; at += 64) block(h, b.data() + at);
  } while (have == b.size());
  std::vector<unsigned char> end(b.begin() + std::ptrdiff_t(have - have % 64), b.begin() + std::ptrdiff_t(have));
  end.push_back(0x80);
  while (end.size() % 64 != 56) end.push_back(0);
  for (int k = 56; k >= 0; k -= 8) end.push_back(static_cast<unsigned char>((total * 8) >> k));
  for (size_t at = 0; at < end.size(); at += 64) block(h, end.data() + at);
  std::string out;
  for (uint32_t v : h) for (int k = 28; k >= 0; k -= 4) out += "0123456789abcdef"[(v >> k) & 15];
  return out;
}

}  // namespace eccml
