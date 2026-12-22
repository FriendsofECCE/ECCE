// Built-in parameter sets with their sources, as text of the input's own
// types and molecule blocks.
#pragma once
#include <string>
#include <vector>

namespace md {

struct Model { std::string name, source, text; };
const std::vector<Model>& models();

}  // namespace md
