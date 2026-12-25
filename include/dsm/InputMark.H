/**
 * @file
 *
 * Tells whether the stored input file is the one ECCE wrote, from marks kept
 * as properties of the calculation and copied with it.
 */
#ifndef INPUTMARK_H
#define INPUTMARK_H

#include <string>

class TaskJob;

namespace InputMark {

/// UNSURE: only an older version's mark is there. That version did not renew
/// it when a launch wrote the processor count into the file.
enum State { UNTOUCHED, UNSURE, EDITED };

/// Length and hash of the bytes: the mark every version writes.
std::string raw(const std::string& text);

/// The second mark: raw(text), then the same without line-end differences.
/// It counts only while its first half equals the first mark, so a file
/// written later by an older version is not judged by it.
std::string full(const std::string& text);

/// The text without what the code's launch script adds. launchAdds is the
/// code's <LaunchAdds>: a pattern for one line, "$1" of a match is kept.
std::string withoutLaunchText(const std::string& text,
                              const std::string& launchAdds);

/// No first mark (a calculation from before the marks, an import) is UNTOUCHED.
State compare(const std::string& rawMark, const std::string& fullMark,
              const std::string& text, const std::string& launchAdds);

/// The stored primary input of task against its marks.
State state(TaskJob *task);

/// Marks the stored primary input as ECCE's own; nothing without one.
void store(TaskJob *task);

/// Before the launch script's version of the file is stored: true when the
/// file has a mark that holds, so that store() is due afterwards.
bool holds(TaskJob *task);

}

#endif
