#ifdef _WIN32
#define _CRT_RAND_S   // rand_s(): before any other header
#include "util/WinPipe.H"

#include <stdlib.h>
#include <stdio.h>
#include <sddl.h>
#include <string>

using std::string;

namespace {

// The SID string of the user a token belongs to.
string tokenSid(HANDLE tok)
{
  DWORD len = 0;
  GetTokenInformation(tok, TokenUser, 0, 0, &len);
  if (!len) return "";
  string buf(len, '\0');
  if (!GetTokenInformation(tok, TokenUser, &buf[0], len, &len)) return "";
  char* s = 0;
  if (!ConvertSidToStringSidA(((TOKEN_USER*)&buf[0])->User.Sid, &s)) return "";
  string r = s;
  LocalFree(s);
  return r;
}

string handoverPath(const string& name) { return "\\\\.\\pipe\\ecce-auth-" + name; }

}  // namespace

namespace WinPipe {

string ownSid()
{
  HANDLE tok = 0;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return "";
  string r = tokenSid(tok);
  CloseHandle(tok);
  return r;
}

HANDLE create(const string& path, DWORD openMode, DWORD pipeMode,
              DWORD maxInstances, bool first)
{
  const string sid = ownSid();
  PSECURITY_DESCRIPTOR psd = 0;
  if (sid.empty() ||
      !ConvertStringSecurityDescriptorToSecurityDescriptorA(
        ("D:P(A;;GA;;;" + sid + ")").c_str(), SDDL_REVISION_1, &psd, 0))
    return INVALID_HANDLE_VALUE;
  SECURITY_ATTRIBUTES sa = { sizeof sa, psd, FALSE };   // never inherited
  HANDLE h = CreateNamedPipeA(path.c_str(),
                              openMode | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                              pipeMode | PIPE_REJECT_REMOTE_CLIENTS,
                              maxInstances, 65536, 65536, 0, &sa);
  LocalFree(psd);
  return h;
}

bool serverIsUs(HANDLE pipe)
{
  ULONG pid = 0;
  if (!GetNamedPipeServerProcessId(pipe, &pid)) return false;
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p) return false;
  HANDLE tok = 0;
  string sid;
  if (OpenProcessToken(p, TOKEN_QUERY, &tok)) {
    sid = tokenSid(tok);
    CloseHandle(tok);
  }
  CloseHandle(p);
  return !sid.empty() && sid == ownSid();
}

string randomName()
{
  string r;
  for (int i = 0; i < 4; i++) {
    unsigned int v = 0;
    if (rand_s(&v) != 0) return "";
    char b[9];
    snprintf(b, sizeof b, "%08x", v);
    r += b;
  }
  return r;
}

HANDLE offer(const string& name)
{
  if (name.empty()) return INVALID_HANDLE_VALUE;
  return create(handoverPath(name), PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED,
                PIPE_TYPE_BYTE | PIPE_WAIT, 1, true);
}

bool send(HANDLE pipe, const string& data, int timeoutMs)
{
  if (pipe == INVALID_HANDLE_VALUE) return false;
  // Overlapped, so that a reader that never comes, or comes and never reads,
  // costs timeoutMs and no more.
  const ULONGLONG until = GetTickCount64() + (ULONGLONG)timeoutMs;
  OVERLAPPED ov;
  ZeroMemory(&ov, sizeof ov);
  ov.hEvent = CreateEventA(0, TRUE, FALSE, 0);
  if (!ov.hEvent) { CloseHandle(pipe); return false; }
  auto finish = [&](DWORD& n) {
    const ULONGLONG now = GetTickCount64();
    if (WaitForSingleObject(ov.hEvent, now < until ? (DWORD)(until - now) : 0) !=
        WAIT_OBJECT_0) {
      CancelIo(pipe);
      GetOverlappedResult(pipe, &ov, &n, TRUE);   // ov must outlive the I/O
      return false;
    }
    return GetOverlappedResult(pipe, &ov, &n, FALSE) != 0;
  };
  DWORD n = 0;
  bool ok = ConnectNamedPipe(pipe, &ov) != 0;
  if (!ok) {
    const DWORD e = GetLastError();
    ok = e == ERROR_PIPE_CONNECTED || (e == ERROR_IO_PENDING && finish(n));
  }
  size_t off = 0;
  while (ok && off < data.size()) {
    ResetEvent(ov.hEvent);
    n = 0;
    ok = WriteFile(pipe, data.data() + off, (DWORD)(data.size() - off), 0, &ov) ||
         GetLastError() == ERROR_IO_PENDING;
    ok = ok && finish(n) && n > 0;
    if (ok) off += n;
  }
  // No DisconnectNamedPipe: that would drop what the reader has not read yet.
  // Bytes in a closed pipe stay readable to its one client.
  CloseHandle(ov.hEvent);
  CloseHandle(pipe);
  return ok;
}

bool receive(const string& name, string& data, int timeoutMs)
{
  data.clear();
  const string path = handoverPath(name);
  const ULONGLONG until = GetTickCount64() + (ULONGLONG)timeoutMs;
  HANDLE h;
  for (;;) {
    // SECURITY_IDENTIFICATION: a server that is not ours cannot act as us.
    h = CreateFileA(path.c_str(), GENERIC_READ, 0, 0, OPEN_EXISTING,
                    SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, 0);
    if (h != INVALID_HANDLE_VALUE) break;
    if (GetTickCount64() >= until) return false;
    Sleep(20);
  }
  if (!serverIsUs(h)) { CloseHandle(h); return false; }
  char buf[4096];
  bool ended = false;
  while (!ended) {
    DWORD avail = 0, got = 0;
    if (!PeekNamedPipe(h, 0, 0, 0, &avail, 0)) { ended = true; break; }
    if (avail == 0) {
      if (GetTickCount64() >= until) break;
      Sleep(5);
      continue;
    }
    if (!ReadFile(h, buf, sizeof buf < avail ? sizeof buf : avail, &got, 0)) {
      ended = true;
      break;
    }
    data.append(buf, got);
  }
  SecureZeroMemory(buf, sizeof buf);
  CloseHandle(h);
  return ended && !data.empty();
}

}  // namespace WinPipe
#endif
