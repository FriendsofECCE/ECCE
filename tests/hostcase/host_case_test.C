// This computer's name in another case is still this computer: macOS's
// uname says "Name-MacBook.local" where the registered machine says
// "name-macbook.local", and a remote decision there opens an ssh login to
// yourself. A different host must stay remote.
//
//   host_case_test

#include <ctype.h>
#include <stdlib.h>

#include <iostream>
#include <string>

#include "comm/RCommand.H"

using namespace std;

static int g_fail = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "PASS  " : "FAIL  ") << what << endl;
  if (!ok) g_fail++;
}

static string upper(string s)
{
  for (char& c : s) c = (char)toupper((unsigned char)c);
  return s;
}

static string flip(string s)
{
  for (char& c : s)
    c = (char)(isupper((unsigned char)c) ? tolower((unsigned char)c)
                                          : toupper((unsigned char)c));
  return s;
}

int main()
{
  const string here = RCommand::whereami();
  if (flip(here) == here) {
    cout << "SKIP  no host name with letters" << endl;
    return 77;
  }
  const string other = "not-" + here;

  check(!RCommand::isRemote(here, "ssh", ""), "own name is local: " + here);
  check(!RCommand::isRemote(upper(here), "ssh", ""),
        "own name upper case is local: " + upper(here));
  check(!RCommand::isRemote(flip(here), "ssh", ""),
        "own name case flipped is local: " + flip(here));
  check(!RCommand::isRemote(flip(here) + ".Example.ORG", "ssh", ""),
        "own name with a domain, other case, is local");
  check(!RCommand::isRemote("LocalHost", "ssh", ""), "LocalHost is local");

  check(RCommand::isRemote(other, "ssh", ""), "another host is remote: " + other);
  check(RCommand::isRemote(upper(other), "ssh", ""),
        "another host upper case is remote");
  check(RCommand::isRemote(flip(here) + "x", "ssh", ""),
        "own name plus a letter is remote");
  check(RCommand::isRemote(flip(here) + "-2.local", "ssh", ""),
        "own name plus a suffix is remote");
  check(RCommand::isRemote(flip(here), "ssh", "someone-else-xyz"),
        "own name as another user is remote");
  check(RCommand::localityNote(flip(here), "ssh", "").find("runs locally") == 0,
        "the Launch note says locally for the other case");

  cout << (g_fail ? "FAILED" : "ALL PASS") << endl;
  return g_fail ? 1 : 0;
}
