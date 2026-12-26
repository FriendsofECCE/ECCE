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
  bool own = false;             // a file given by its path, not checked
  std::string licence, folder;  // "MIT" or "ASL"; where the file was found, UTF-8
  std::shared_ptr<const Model> model;  // for another evaluator: createOnCard, double precision
  std::string functional;       // of the training data, "pbe" or "r2scan"; "" for a file of one's own
  std::unique_ptr<Evaluator> evaluator;
};

// The model "medium-mpa-0" from the folders where mace-torch and
// ecce-mlp-setup keep it. Never downloads: throws with the name of the file,
// its address and the folders searched, and when the file has another SHA-256
// than the published one.  A name with a "/" is the path of a model of one's own.
Published openPublished(const std::string& name, bool single, const std::vector<int>& elements);

// The functional of a published model's training data; "" for another name.
std::string functionalOf(const std::string& name);

// What openPublished would say when the file is absent or, under a published
// name, not that model; "" otherwise.  A published file is read once only.
std::string missingModel(const std::string& name);

}  // namespace eccml
