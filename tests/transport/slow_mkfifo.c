/* Preloaded by testPipeFirst: every FIFO is made 0.5 s late, so that a
   program that is started before its pipe is made does not find one. */
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

int mkfifo(const char* path, mode_t mode)
{
  usleep(500000);
  return mknod(path, S_IFIFO | mode, 0);
}
