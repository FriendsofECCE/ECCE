#pragma once
// ecce-ml as the worker of ecce-mlp-driver: the protocol of
// "scripts/ecce-mlp --worker", requests on stdin and replies on descriptor 3.
#include <string>

namespace eccml {

int atomicNumber(const std::string& symbol);  // 0: unknown

// The file of a published model ("medium-mpa-0"), where mace-torch or
// ecce-mlp-setup stored it; never downloads. Throws with the places tried.
std::string findModel(const std::string& name, std::string* licence);

int runWorker();

}  // namespace eccml
