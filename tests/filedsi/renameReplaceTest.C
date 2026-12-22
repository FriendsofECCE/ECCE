/*
 * renameReplace() while another reader has the target open (#1479).  On
 * Windows the replace is refused until the reader closes the file; without
 * the wait a job's last state change was dropped and it stayed "running".
 */
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#include "util/PosixCompat.H"

static int failures = 0;

static void check(bool ok, const std::string& name)
{
  std::cout << (ok ? "PASS " : "FAIL ") << name << std::endl;
  if (!ok) failures++;
}

static void write(const std::string& path, const std::string& text)
{
  std::ofstream(path.c_str(), std::ios::binary) << text;
}

static std::string first(const std::string& path)
{
  std::string s;
  std::ifstream in(path.c_str());
  std::getline(in, s);
  return s;
}

int main()
{
  const std::string to = "rename-replace-" + std::to_string((long)getpid());
  const std::string from = to + ".new";

  write(to, "running");
  write(from, "completed");
  check(renameReplace(from.c_str(), to.c_str()) == 0 && first(to) == "completed",
        "a file nobody reads is replaced");

  write(to, "running");
  write(from, "completed");
  std::ifstream reader(to.c_str());
  std::thread closer([&]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    reader.close();
  });
  const int rc = renameReplace(from.c_str(), to.c_str());
  closer.join();
  check(rc == 0 && first(to) == "completed", "a file being read is replaced");

  unlink(from.c_str());
  unlink(to.c_str());
  return failures ? 1 : 0;
}
