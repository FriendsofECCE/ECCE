/**
 * @file
 * Carrying a finished calculation's final orbitals into another one as its
 * initial guess.  Free of the GUI, so the Organizer, the tests and a
 * future second code share one path.
 */
#ifndef ORBITALGUESS_HH
#define ORBITALGUESS_HH

#include <string>

class TaskJob;
class Fragment;
class GUIValues;

namespace OrbitalGuess {

/** True when the code of `source` writes an orbital file that a later
    calculation of the same code can read, and `source` has kept it.
    Otherwise `why` says which of the two is missing. */
bool available(const TaskJob *source, std::string &why);

/** Copy the orbitals of `source` into `target` as its input guess and
    record where they came from (calculation name, basis set name).
    `target` is normally a fresh duplicate of `source`. */
bool attach(TaskJob *target, TaskJob *source, std::string &why);

/** True when `source` kept the Hessian (.hess) of its run. */
bool hessianAvailable(const TaskJob *source);

/** Copy the Hessian of `source` into `target` as its initial Hessian file
    (inhess.hess) and record the source, without the orbitals.  Both must
    be of a code that reads a Hessian. */
bool attachHessian(TaskJob *target, TaskJob *source, std::string &why);

/** The same from a .hess file on disk (an example ships the Hessian of its
    source step next to the output); `sourceName` is recorded. */
bool attachHessianFile(TaskJob *target, const std::string &path,
                       const std::string &sourceName, std::string &why);

/** The stored record, "" when `calc` has no guess attached. */
std::string sourceName(const TaskJob *calc);
std::string sourceBasis(const TaskJob *calc);

/** Launch-time note when the orbital file of `calc` was made by another major
    version of the program than the one at `programPath` (version taken from
    the registered path).  "" when they agree or either is unknown. */
std::string versionWarning(const TaskJob *calc, const std::string &programPath);

/** Compatibility note for the editor's current atoms and basis settings. */
std::string compatibilityWarning(const TaskJob *calc, const Fragment *fragment,
                                 const GUIValues *settings);

}

#endif
