#pragma once

#include "lua_engine.hpp"
#include "patchlib/type.h"

namespace lualoader::companion_save {
void install();
void shutdown();
void register_api(lua_State *L);
void player_saved(patch_handle_t file);
}
