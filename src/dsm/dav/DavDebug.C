#include <iostream>
  using std::ios;
  using std::endl;
  using std::flush;

#include <fstream>
  using std::ofstream;

#include <stdlib.h>   // free
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <xercesc/util/PlatformUtils.hpp>
using namespace xercesc;

#include "util/TDateTime.H"
#include "util/TempStorage.H"
#include "dsm/DavDebug.H"

char *DavDebug::s_context = NULL;

// The traffic holds credentials: keep it in the user's own temp folder and
// never append through a link or into a file someone else made.
string DavDebug::defaultPath(const char *leaf)
{
  string path = TempStorage::getTempRootPath() + "/" + leaf;
#ifndef _WIN32
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) close(fd);
  } else if (!S_ISREG(st.st_mode) || st.st_uid != getuid()) {
    path = "/dev/null";
  }
#endif
  return path;
}

DavDebug::DavDebug(const char *file)
{
  if (!s_context) s_context = strdup(defaultPath("davtraffic").c_str());

  p_file = 0;
  if (file) {
    p_file = strdup(file);
  } else {
    p_file = strdup(s_context);
  }
  p_lasttime = 0;
}

DavDebug::~DavDebug()
{
  if (p_file) free(p_file);
}

void DavDebug::setDebugContext(const char *context)
{
  if (context) {
    if (s_context) free(s_context);
    s_context = strdup(context);
  } else {
    s_context = strdup(defaultPath("davtraffic").c_str());
  }
}

void DavDebug::dump(const string& value, const char *description)
{
 ofstream davdump(p_file,ios::app);
 davdump << "\n";
 davdump << "----------- \n";
 davdump << "DUMP START: " << description << " " << TDateTime().toString() << "\n";
 davdump << "----------- " << "\n";
 davdump << value;
 davdump << "--------- " << "\n";
 davdump << "DUMP END: " << "\n";
 davdump << "--------- " << "\n";
 davdump.flush();
 davdump.close();
}

void DavDebug::startTimer()
{
  p_lasttime = XMLPlatformUtils::getCurrentMillis();
}

void DavDebug::endTimer(const char * description)
{
  ofstream davdump(p_file,ios::app);
  if (description) davdump << description;
  unsigned long now = XMLPlatformUtils::getCurrentMillis();
  davdump <<  " " << now - p_lasttime << endl;
  davdump.close();
  p_lasttime = now;  // maybe?
}


