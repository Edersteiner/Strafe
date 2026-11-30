#pragma once

#include <string>

namespace strafe {

// What Registry::find and the console know an entity by.
struct [[component]] Name {
  std::string value;
};

} // namespace strafe

#include "strafe/components/core/name.gen.h"
