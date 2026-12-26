// SPDX-License-Identifier: ECL-2.0
#ifndef SOLVENTCARRY_H
#define SOLVENTCARRY_H

#include <string>
#include <utility>
#include <vector>

class GUIValues;

// The implicit solvent of a set-up under one name for all codes, so that a
// recipe or a calculation made in another code keeps it.  `code` is the name
// of the application or the one a recipe uses ("Gaussian-16", "G16").
namespace SolventCarry {

/// Shared names, in the order a list shows them; without "none".
std::vector<std::string> names();
/// The spelling of a shared name in the editor of `code`; "" if it has none.
std::string nameIn(const std::string& code, const std::string& shared);
/// The model `code` is set to; "" for a code whose solvent is not mapped.
std::string model(const std::string& code);
/// The editor keys that select `shared`, or the gas phase for "none".
std::vector<std::pair<std::string, std::string> > settings(
    const std::string& code, const std::string& shared);

/// What a set-up says: model "None" is the gas phase, "" an unmapped code.
/// `epsilon` is filled for a solvent given by its dielectric constant.
struct Choice { std::string model, name, epsilon; };
Choice read(const std::string& code, const GUIValues& values);

/// Puts the solvent of one set-up into another.  Returns a sentence saying
/// what was or could not be carried; "" when the source is in the gas phase.
std::string carry(const std::string& fromCode, const GUIValues& from,
                  const std::string& toCode, GUIValues& to);
/// The same sentence without changing anything.
std::string note(const std::string& fromCode, const GUIValues& from,
                 const std::string& toCode);

}

#endif
