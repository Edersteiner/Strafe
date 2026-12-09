#include "strafe/world.h"

#include "strafe/world/world.h"

#include <cassert>
#include <string>

namespace strafe {

world::World *World::world_ = nullptr;

world::World &World::instance() {
  assert(world_ && "World is only usable from App::onInit until App::onShutdown returns");
  return *world_;
}

ecs::Registry &World::entities() { return instance().entities(); }

void World::load(std::string_view path) { instance().load(std::string(path)); }

void World::saveState(std::string_view name) { instance().saveState(std::string(name)); }

void World::loadState(std::string_view name) { instance().loadState(std::string(name)); }

std::string_view World::mapName() { return instance().map().name; }

std::string_view World::mapPath() { return instance().map().path; }

} // namespace strafe
