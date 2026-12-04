#if defined(__ANDROID__)
#include "controls.hpp"
#else
#include "keybind.hpp"
#endif
/*******************************************************************************
 * LuaLoader - lua engine
 * Copyright (C) 2026 lzup333
 * Author: lzup333
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *******************************************************************************/

#include "lua_engine.hpp"
#include "lua_api.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include "logger.hpp"
#include "platform.hpp"

namespace lualoader::lua_engine {

static int traceback(lua_State *L) {
    const char *msg = lua_tostring(L, 1);
    if (msg) {
        luaL_traceback(L, L, msg, 1);
    } else {
        lua_pushliteral(L, "<error object>");
    }
    return 1;
}

/// 打开全部 Lua 标准库（base/table/string/math/utf8/coroutine/io/os/debug/package）。
/// 说明：LuaLoader 不再限制 Lua 能力；Mod 是否可信由玩家自行审查 Mod 包决定。
static void open_all_libs(lua_State *L) {
    luaL_openlibs(L);
}

/// 配置 package：把 Mod 目录加入 package.path，保证 require 能加载 Mod 自带的 Lua 模块。
/// 原生 C 模块不再支持（不注入 cpath、不分发 SDK，写 C 请用 KernelLoaderMod）；
/// package 库保持 Lua 原样——只"不提供"，不"阻断"。
static void configure_package(lua_State *L, const std::string &mod_dir) {
    lua_getglobal(L, "package");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }

    // 在默认搜索路径前追加 Mod 目录
    lua_getfield(L, -1, "path");
    const char *default_path = lua_tostring(L, -1);
    const std::string mod_pattern = mod_dir + "/?.lua;" + mod_dir + "/?/init.lua;";
    const std::string pattern = mod_pattern + (default_path ? default_path : "");
    lua_pop(L, 1);
    lua_pushstring(L, pattern.c_str());
    lua_setfield(L, -2, "path");

    lua_pop(L, 1);
}

/// 执行入口文件，并把它唯一的返回值留在栈顶。
static bool run_entry(lua_State *L, const std::string &path, std::string &err) {
    if (luaL_loadfile(L, path.c_str()) != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        err = msg ? msg : "failed to load lua file";
        lua_pop(L, 1);
        return false;
    }

    lua_pushcfunction(L, traceback);
    lua_insert(L, 1);
    if (lua_pcall(L, 0, 1, 1) != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        err = msg ? msg : "failed to run lua file";
        lua_pop(L, 2); // error + traceback function
        return false;
    }
    lua_remove(L, 1); // traceback function
    return true;
}

/// 调用生命周期函数，第一个参数是全局 mod 表。
static void protected_call(lua_State *L, const int ref, const char *what,
                           std::optional<bool> server_character = std::nullopt) {
    if (ref == LUA_NOREF)
        return;
    const int base = lua_gettop(L);
    lua_pushcfunction(L, traceback);
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    lua_getglobal(L, "mod");
    if (server_character.has_value())
        lua_pushboolean(L, *server_character);
    if (lua_pcall(L, server_character.has_value() ? 2 : 1, 0, base + 1) != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        LOG_ERROR("[lua] {} failed: {}", what, msg ? msg : "unknown error");
    }
    lua_settop(L, base);
}

/// 从入口模块返回的生命周期表中保存函数引用。字段不存在时允许省略，类型错误则拒绝加载。
static bool ref_lifecycle_field(lua_State *L, const int table_idx, const char *key, int &out,
                                std::string &err) {
    lua_getfield(L, table_idx, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        out = LUA_NOREF;
        return true;
    }
    if (!lua_isfunction(L, -1)) {
        err = std::string("entry lifecycle field '") + key + "' must be a function";
        lua_pop(L, 1);
        return false;
    }
    int ref = LUA_NOREF;
    ref = luaL_ref(L, LUA_REGISTRYINDEX);
    out = ref;
    return true;
}

static bool validate_lifecycle_table(lua_State *L, const int table_idx, std::string &err) {
    lua_pushnil(L);
    while (lua_next(L, table_idx) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING) {
            err = "entry lifecycle table only accepts string keys";
            lua_pop(L, 2);
            return false;
        }
        const std::string key = lua_tostring(L, -2);
        if (key != "init" && key != "on_save" && key != "on_gui" &&
            key != "on_load" && key != "on_world_save" && key != "on_world_load" &&
            key != "on_world_exit" && key != "on_server_join" && key != "on_server_leave") {
            err = "entry lifecycle table: unknown field '" + key + "'";
            lua_pop(L, 2);
            return false;
        }
        lua_pop(L, 1); // value，保留 key 给 lua_next
    }
    return true;
}

/// 解析入口脚本路径。优先使用内核部署 Mod 资源的位置 <private_dir>/lib/，
/// 与 KernelLoader 查找动态库的约定保持一致，并提供若干回退路径便于本地开发。
static std::vector<std::filesystem::path> entry_candidates(const lua_mod_handle_t *handle,
                                                           const std::string &config_dir) {
    const std::vector<std::filesystem::path> dirs = {
        std::filesystem::path(handle->private_dir) / "lib",
        std::filesystem::path(handle->private_dir),
        std::filesystem::path(config_dir),
        std::filesystem::path(config_dir) / "Resources" / "lib",
    };
    std::vector<std::filesystem::path> candidates;
    for (const auto &dir : dirs) {
        candidates.push_back(dir / handle->entry);
    }
    return candidates;
}

/// 为单个 Mod 建立独立的 Lua 状态机并执行入口脚本。
///
/// 顺序很重要：
///   1. 定位入口脚本（同时确定 mod_dir，package.path 依赖它）
///   2. 创建 Lua 状态机
///   3. 打开标准库 → 配置 package.path（不注入 Mod 原生库目录）
///   4. 注入全局 mod 表（日志/文件/patch/gui...）
///   5. 执行入口脚本；失败时走 close()，先注销回调/钩子再关状态机
///   6. 要求入口返回生命周期表，并缓存 init/on_save/on_gui 的注册表引用
bool load(lua_mod_handle_t *handle, const std::string &config_path, const std::string &private_dir, std::string &err) {
    handle->private_dir = private_dir;
    handle->platform = LUALOADER_PLATFORM_NAME;
    handle->arch = LUALOADER_ARCH_NAME;
    if (handle->entry.empty())
        handle->entry = "main.lua";

    // 1) 找入口脚本：优先内核部署位置 <private_dir>/lib，再逐级回退。
    const std::string config_dir = std::filesystem::path(config_path).parent_path().string();
    std::string entry_path;
    for (const auto &candidate : entry_candidates(handle, config_dir)) {
        if (std::filesystem::exists(candidate)) {
            entry_path = candidate.string();
            break;
        }
    }
    if (entry_path.empty()) {
        err = "entry script not found: " + (std::filesystem::path(private_dir) / "lib" / handle->entry).string();
        return false;
    }
    handle->mod_dir = std::filesystem::path(entry_path).parent_path().string();

    // 2) 每个 Mod 一份独立的 lua_State，Mod 之间互不影响。
    lua_State *L = luaL_newstate();
    if (!L) {
        err = "failed to create Lua state";
        return false;
    }
    handle->L = L;

    // 3) 标准库 + package.path（不再注入 Mod 原生库目录）。
    open_all_libs(L);
    configure_package(L, handle->mod_dir);

    // 4) 注入 mod 表；必须在执行入口脚本之前完成。
    lua_api::register_api(L, handle);

    // 5) 执行入口脚本。
    LOG_INFO("Running Lua entry: {}", entry_path);
    if (!run_entry(L, entry_path, err)) {
        LOG_ERROR("Failed to run Lua mod {}: {}", handle->mod_id, err);
        // 入口可能已经装了钩子/注册了回调；必须在 Lua 状态机还活着时统一注销。
        close(handle);
        return false;
    }

    // 6) 入口必须显式返回生命周期对象，禁止依赖魔法全局函数和 todo_list。
    if (!lua_istable(L, -1)) {
        err = "entry script must return a lifecycle table";
        lua_pop(L, 1);
        close(handle);
        return false;
    }
    const int lifecycle = lua_gettop(L);
    if (!validate_lifecycle_table(L, lifecycle, err) ||
        !ref_lifecycle_field(L, lifecycle, "init", handle->init_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_save", handle->save_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_load", handle->load_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_world_save", handle->world_save_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_world_load", handle->world_load_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_world_exit", handle->world_exit_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_server_join", handle->server_join_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_server_leave", handle->server_leave_ref, err) ||
        !ref_lifecycle_field(L, lifecycle, "on_gui", handle->gui_ref, err)) {
        lua_pop(L, 1);
        close(handle);
        return false;
    }
    lua_pop(L, 1);
    return true;
}

void call_init(lua_mod_handle_t *handle) {
    if (!handle || !handle->L)
        return;
    protected_call(handle->L, handle->init_ref, "lifecycle.init");
}

void call_on_save(lua_mod_handle_t *handle) {
    if (!handle || !handle->L)
        return;
    protected_call(handle->L, handle->save_ref, "lifecycle.on_save");
}

void call_on_gui(lua_mod_handle_t *handle) {
    if (!handle || !handle->L)
        return;
    protected_call(handle->L, handle->gui_ref, "lifecycle.on_gui");
}

void call_on_world_exit(lua_mod_handle_t *handle) {
    if (handle && handle->L)
        protected_call(handle->L, handle->world_exit_ref, "lifecycle.on_world_exit");
}

void call_on_server_join(lua_mod_handle_t *handle, bool server_character) {
    if (handle && handle->L)
        protected_call(handle->L, handle->server_join_ref, "lifecycle.on_server_join", server_character);
}

void call_on_server_leave(lua_mod_handle_t *handle) {
    if (handle && handle->L)
        protected_call(handle->L, handle->server_leave_ref, "lifecycle.on_server_leave");
}

void uninstall_hooks(lua_mod_handle_t *handle) {
    lua_api::uninstall_all_hooks(handle);
}

/// 关闭一个 Mod 的全部运行时资源。
///
/// 顺序不能反：
///   1. 先卸载钩子；
///   2. 再注销物品/弹幕/Buff/NPC/配方等 C++ 侧回调（此时 Lua 状态机必须还活着，
///      因为注销过程可能要读 Lua 注册表/引用）；
///   3. 最后 lua_close：触发 Lua 的 __gc，Lua 自己打开的动态库（CLIBS）也由它释放。
///
/// 如果先 lua_close 再注销，C++ 侧持有的引用/句柄就会指向已释放的状态机。
void close(lua_mod_handle_t *handle) {
    if (!handle)
        return;
    // 1) 卸载钩子（同时释放全局 hook slot）。
    lua_api::uninstall_all_hooks(handle);
    // 2) 注销各类注册回调，避免 C++ 侧继续调用已销毁的 Lua 函数。
    lua_api::unregister_items(handle);
    lua_api::unregister_buffs(handle);
    lua_api::unregister_projectiles(handle);
    lua_api::unregister_npcs(handle);
    lua_api::unregister_tiles(handle);
    lua_api::unregister_recipes(handle);
    // 3) 关状态机；原生库句柄由 Lua 自己管理并在这里一并释放。
    if (handle->L) {
#if defined(__ANDROID__)
        controls::unregister_owner(handle);
#else
        keybind::unregister_owner(handle);
#endif
        lua_close(handle->L);
        handle->L = nullptr;
    }
    // 4) 清掉注册表引用/网络回调，避免悬垂。
    handle->init_ref = LUA_NOREF;
    handle->save_ref = LUA_NOREF;
    handle->load_ref = handle->world_save_ref = handle->world_load_ref = LUA_NOREF;
    handle->world_exit_ref = handle->server_join_ref = handle->server_leave_ref = LUA_NOREF;
    handle->gui_ref = LUA_NOREF;
    handle->net_recv_refs.clear();
}

} // namespace lualoader::lua_engine
