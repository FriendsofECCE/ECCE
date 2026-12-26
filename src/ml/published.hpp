#pragma once
// The published MACE models by name, for ecce-mlp-driver.
#include <memory>
#include <string>
#include <vector>

#include "evaluator.hpp"

namespace eccml {

int atomicNumber(const std::string& symbol);  // 0: unknown
const char* symbolOf(int z);

struct Published {
  std::string licence, folder;  // "MIT" or "ASL"; where the file was found, UTF-8
  std::unique_ptr<Evaluator> evaluator;
};

// The model "medium-mpa-0" from the folders where mace-torch and
// ecce-mlp-setup keep it. Never downloads: throws with the name of the file,
// its address and the folders searched.
Published openPublished(const std::string& name, bool single, const std::vector<int>& elements);

// What openPublished would say when the file is absent; "" when it is there.
// Looks for the file only, without reading it.
std::string missingModel(const std::string& name);

}  // namespace eccml
