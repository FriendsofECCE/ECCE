#ifndef LOGINRECORD_H_
#define LOGINRECORD_H_

#include <ctime>
#include <string>
#include <vector>

/**
 *  How the last login to a machine went, per user name and host: one small
 *  file each in ~/.ECCE/logins.  RCommand writes it, whatever the login used
 *  (a password, a key, a connection already open); it holds a date and, after
 *  a failure, the first line of the error, never a password.
 */
class LoginRecord
{
public:
  enum State {
    UNTESTED,   // nothing recorded
    EARLIER,    // set up before ECCE kept this record
    WORKED,
    FAILED
  };

  State       state;
  std::time_t when;     // of the last login, worked or failed
  std::time_t worked;   // of the last one that worked, 0: none recorded
  std::string reason;   // of a failure

  LoginRecord() : state(UNTESTED), when(0), worked(0) {}

  static LoginRecord read(const std::string& host, const std::string& user);
  static void record(const std::string& host, const std::string& user,
                     bool ok, const std::string& reason = "");

  /** Called with the machines whose settings are complete. The first call
      ever marks them EARLIER; later calls do nothing. */
  static void begin(const std::vector<std::pair<std::string, std::string> >&
                        hostsAndUsers);

  /** One plain sentence for the user. */
  std::string text() const;
};

#endif
