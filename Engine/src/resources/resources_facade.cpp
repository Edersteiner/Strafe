#include "strafe/resources.h"

#include <cassert>

namespace strafe {

resources::ResourceManager *Resources::manager_ = nullptr;

resources::ResourceManager &Resources::manager() {
  assert(manager_ && "Resources is only usable from App::onInit until App::onShutdown returns");
  return *manager_;
}

} // namespace strafe
