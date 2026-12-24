#ifndef WINPIPE_HH
#define WINPIPE_HH

#ifdef _WIN32
#include <atomic>
#include <string>
#include <windows.h>

// Named pipes only this Windows user can open.  One place for the access list
// and the owner check: the shared login (SshMaster) and the hand-over of the
// login cache (AuthCache) must not differ in either.
namespace WinPipe {

// The SID string of this process's user, "" if it cannot be read.
std::string ownSid();

// A pipe server whose access list names only this user, never reachable from
// the network.  INVALID_HANDLE_VALUE when the name is taken (first) or the
// access list cannot be made.
HANDLE create(const std::string& path, DWORD openMode, DWORD pipeMode,
              DWORD maxInstances, bool first);

// Names are first come, first served: true when this user made the pipe.
// Asks the open handle, so it holds also after the server has ended.
bool serverIsUs(HANDLE pipe);

// 128 random bits as hex, "" if the system has none.
std::string randomName();

// How a client opens a pipe: a server that is not ours learns nothing of us.
const DWORD kClientFlags = SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS;

// The one-time hand-over of a secret to a child, which gets only the name.
// offer() makes the pipe; send() waits up to timeoutMs for one reader, writes
// data once and closes, after which the name no longer exists; stop ends it
// early.
HANDLE offer(const std::string& name);
bool send(HANDLE pipe, const std::string& data, int timeoutMs,
          const std::atomic<bool>* stop = 0);
// The reader's side: waits up to timeoutMs for the pipe, reads it to its end.
// data is empty unless that end was reached.
bool receive(const std::string& name, std::string& data, int timeoutMs);

}  // namespace WinPipe
#endif

#endif
