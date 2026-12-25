// The hand-over of the login cache on Windows (#546): one reader, one read,
// then gone; nothing in the temp folder; only this user in the access list.
// The secrets here are made up.
#ifdef _WIN32
#include "util/WinPipe.H"
#include "util/TempStorage.H"
#include "tdat/AuthCache.H"

#include <aclapi.h>
#include <sddl.h>
#include <cstdio>
#include <string>
#include <thread>

static int bad = 0;
static void check(bool ok, const char* what)
{
  printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) bad++;
}

static bool authFiles()
{
  WIN32_FIND_DATAA f;
  HANDLE h = FindFirstFileA((TempStorage::getTempRootPath() + "\\AuthPipe.*").c_str(), &f);
  if (h == INVALID_HANDLE_VALUE) return false;
  FindClose(h);
  return true;
}

int main()
{
  const bool filesBefore = authFiles();
  std::string got;

  // More than one pipe buffer, reader first.
  const std::string big(200000, 'x');
  std::string name = WinPipe::randomName();
  check(name.size() == 32 && name != WinPipe::randomName(), "random names");
  bool read = false;
  std::thread r([&] { read = WinPipe::receive(name, got, 10000); });
  Sleep(200);
  check(WinPipe::send(WinPipe::offer(name), big, 10000), "sent");
  r.join();
  check(read && got == big, "read whole");
  check(!WinPipe::receive(name, got, 300) && got.empty(), "a second read gets nothing");

  // The access list: protected, one entry, this user.
  name = WinPipe::randomName();
  HANDLE h = WinPipe::offer(name);
  check(h != INVALID_HANDLE_VALUE, "offered");
  check(WinPipe::offer(name) == INVALID_HANDLE_VALUE, "the name cannot be taken twice");
  PSECURITY_DESCRIPTOR sd = 0;
  LPSTR text = 0;
  if (GetSecurityInfo(h, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, 0, 0, 0, 0, &sd) ==
        ERROR_SUCCESS &&
      ConvertSecurityDescriptorToStringSecurityDescriptorA(
        sd, SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &text, 0)) {
    const std::string s = text;
    size_t aces = 0;
    for (size_t i = 0; i < s.size(); i++) aces += s[i] == '(';
    check(s.compare(0, 3, "D:P") == 0 && aces == 1 &&
          s.find(WinPipe::ownSid()) != std::string::npos, "only this user may open it");
  } else {
    check(false, "read the access list");
  }
  text = 0;
  if (GetSecurityInfo(h, SE_KERNEL_OBJECT, LABEL_SECURITY_INFORMATION |
                      OWNER_SECURITY_INFORMATION, 0, 0, 0, 0, &sd) == ERROR_SUCCESS &&
      ConvertSecurityDescriptorToStringSecurityDescriptorA(
        sd, SDDL_REVISION_1, LABEL_SECURITY_INFORMATION | OWNER_SECURITY_INFORMATION,
        &text, 0)) {
    const std::string s = text;
    check(s.find("O:" + WinPipe::ownSid()) != std::string::npos, "owned by this user");
    check(s.find("NR") != std::string::npos, "no reading from a sandbox");
  } else {
    check(false, "read the owner and the label");
  }
  DWORD flags = 1;
  check(GetHandleInformation(h, &flags) && !(flags & HANDLE_FLAG_INHERIT), "not inherited");
  const ULONGLONG t0 = GetTickCount64();
  check(!WinPipe::send(h, "secret", 1000) && GetTickCount64() - t0 < 5000,
        "no reader: given up in time");
  check(!WinPipe::receive(name, got, 300), "and nothing is left to read");

  // What ECCE's programs call.
  AuthCache& cache = AuthCache::getCache();
  const std::string pipe = AuthCache::pipeName();
  check(pipe.compare(0, 6, "npipe:") == 0, "a pipe's name, not a file's");
  std::thread w([&] { AuthCache::pipeOutData(pipe, "1\nssh://invented.example|nobody|made-up\n"); });
  cache.pipeIn(pipe);
  w.join();
  check(cache.pipeData().find("ssh://invented.example|nobody|made-up\n") !=
        std::string::npos, "the cache arrives");
  const std::string later = AuthCache::pipeName();
  AuthHandOver handOver(later, cache.pipeData());
  check(WinPipe::offer(later.substr(6)) == INVALID_HANDLE_VALUE,
        "the pipe exists before a program is started");
  check(WinPipe::receive(later.substr(6), got, 5000) && got == cache.pipeData(),
        "the cache handed on by a thread");
  const std::string unread = AuthCache::pipeName();
  AuthHandOver given(unread, cache.pipeData());
  const ULONGLONG t1 = GetTickCount64();
  given.giveUp();
  given.wait();
  check(GetTickCount64() - t1 < 2000 && !WinPipe::receive(unread.substr(6), got, 100),
        "given up when the reader has ended");
  // The two halves a caller uses that starts its program itself.
  const std::string made = AuthCache::pipeName();
  check(AuthCache::makePipe(made) && !AuthCache::makePipe(made), "made once");
  std::thread m([&] { cache.pipeOutMade(made); });
  check(WinPipe::receive(made.substr(6), got, 5000) && got == cache.pipeData(),
        "written after it was made");
  m.join();
  check(AuthCache::makePipe(made), "made again once it was read");
  AuthCache::dropPipe(made);
  check(!WinPipe::receive(made.substr(6), got, 100), "dropped: the pipe is gone");
  const ULONGLONG t2 = GetTickCount64();
  check(!AuthCache::makePipe("") && !WinPipe::receive("", got, 5000) && GetTickCount64() - t2 < 2000, "no name, no pipe");

  // A writer that stops half way.
  name = WinPipe::randomName();
  HANDLE half = WinPipe::offer(name);
  std::thread p([&] {
    DWORD n = 0;
    Sleep(300);
    WriteFile(half, "2\nssh://a|b|c\n", 14, &n, 0);
    Sleep(2000);
    CloseHandle(half);
  });
  check(!WinPipe::receive(name, got, 1000) && got.empty(), "a part is not used");
  p.join();
  check(authFiles() == filesBefore, "no AuthPipe file");
  return bad ? 1 : 0;
}
#else
int main() { return 0; }
#endif
