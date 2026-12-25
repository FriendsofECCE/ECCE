#ifndef ZIPWRITER_HH
#define ZIPWRITER_HH

#include <zlib.h>

#include <string>

// Makes the zip archives of the tests in memory, bad ones included: any name
// is taken as it is, and nothing is checked.
class ZipWriter {
public:
  void add(const std::string& name, const std::string& data,
           bool deflated = false)
  {
    const unsigned long crc = crc32(
        crc32(0, 0, 0), reinterpret_cast<const Bytef*>(data.data()), data.size());
    const std::string body = deflated ? packed(data) : data;
    const std::string both = le(deflated ? 8 : 0, 2) + le(0, 4) + le(crc, 4) +
        le(body.size(), 4) + le(data.size(), 4) + le(name.size(), 2) + le(0, 2);
    p_dir += "PK\1\2" + le(20, 2) + le(20, 2) + le(0, 2) + both + le(0, 2) +
             le(0, 2) + le(0, 2) + le(0, 4) + le(p_files.size(), 4) + name;
    p_files += "PK\3\4" + le(20, 2) + le(0, 2) + both + name + body;
    p_count++;
  }

  // Changes the first byte of a file that was added.
  void damage(const std::string& name)
  {
    const size_t at = p_files.find(name);
    if (at != std::string::npos && at + name.size() < p_files.size())
      p_files[at + name.size()] ^= 1;
  }

  std::string bytes() const
  {
    return p_files + p_dir + "PK\5\6" + le(0, 4) + le(p_count, 2) +
           le(p_count, 2) + le(p_dir.size(), 4) + le(p_files.size(), 4) + le(0, 2);
  }

private:
  static std::string le(unsigned long v, int n)
  {
    std::string s;
    for (; n > 0; n--, v >>= 8) s += char(v & 255);
    return s;
  }

  static std::string packed(const std::string& data)
  {
    z_stream z = z_stream();
    deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::string out(deflateBound(&z, data.size()) + 16, '\0');
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    z.avail_in = data.size();
    z.next_out = reinterpret_cast<Bytef*>(&out[0]);
    z.avail_out = out.size();
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
  }

  std::string p_files, p_dir;
  unsigned long p_count = 0;
};

#endif
