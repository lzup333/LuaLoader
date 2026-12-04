#if defined(__ANDROID__)
#include "controls.hpp"
#else
#include "keybind.hpp"
#endif
/*******************************************************************************
 * LuaLoader - core
 * Copyright (C) 2026 lzup333
 * Based on KernelLoader (https://github.com/eternalfuture-e38299/TEFKernel-KernelLoader)
 *   Copyright (C) 2026 eternalfuture-e38299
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

#include "core.hpp"
#include "companion_save.hpp"
#include "lua_api.hpp"

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "json.hpp"
#include "logger.hpp"
#include "tefkernel/terraria/netmanager.h"
#include "tefkernel/patchlib/type.h"
#include "tefkernel/terraria/main.h"
#include "lua_engine.hpp"
#include "platform.hpp"
#ifdef LUALOADER_GUI
#include "gui.hpp"
#endif

#include <cstdint>
#include <set>
#include <stdexcept>
#include <vector>

#include "tefkernel/patchlib/field.h"
#include "tefkernel/patchlib/method.h"
#include "tefkernel/patchlib/property.h"
#include "tefkernel/patchlib/struct/string.h"
#include "tefkernel/patchlib/type.h"
#include "tefkernel/tefstd/vector.h"

API_EXPORT const ml_ops_t *API_CALL ml_create() {
    static ml_ops_t ml_ops{};

    ml_ops.cleanup_ml = lualoader::core::cleanup_ml;
    ml_ops.get_info = lualoader::core::get_info;
    ml_ops.get_multiplayer_info = lualoader::core::get_multiplayer_info;
    ml_ops.init_ml = lualoader::core::init_ml;
    ml_ops.init_mod = lualoader::core::init_mod;
    ml_ops.load_mod = lualoader::core::load_mod;
    ml_ops.reload_mod = nullptr; /* 热重载已移除 */
    ml_ops.unload_mod = lualoader::core::unload_mod;

    return &ml_ops;
}

namespace {

constexpr int LUA_MOD_SCHEMA_VERSION = 2;
constexpr int LUA_MOD_API_VERSION = 2;
patch_hook_id_t g_player_save_hook = PATCH_HOOK_INVALID_ID;

void player_save_postfix(patch_handle_t instance, void **args, void *result,
                         const patch_method_signature_t *signature) {
    (void)instance;
    (void)args;
    (void)result;
    (void)signature;
    lualoader::companion_save::player_saved(args && args[0] ?
        *static_cast<patch_handle_t *>(args[0]) : nullptr);
}

void install_player_save_hook() {
    if (g_player_save_hook != PATCH_HOOK_INVALID_ID)
        return;
    patch_handle_t player = patchlib_type_get_type("Terraria", "Player");
    if (!patchlib_is_valid(player)) {
        LOG_WARN("[lifecycle] Terraria.Player not found; on_save disabled");
        return;
    }
    patch_handle_t save = patchlib_type_get_method_by_param_count(player, "InternalSavePlayerFile", 1);
    patchlib_free(player);
    if (!patchlib_is_valid(save)) {
        LOG_WARN("[lifecycle] Player.InternalSavePlayerFile(1) not found; on_save disabled");
        return;
    }
    g_player_save_hook = patchlib_install_prepost_hook(save, nullptr, player_save_postfix);
    patchlib_free(save);
    if (g_player_save_hook == PATCH_HOOK_INVALID_ID)
        LOG_ERROR("[lifecycle] failed to install Player.SavePlayer postfix");
    else
        LOG_INFO("[lifecycle] on_save hooked to Player.InternalSavePlayerFile");
}

void uninstall_player_save_hook() {
    if (g_player_save_hook == PATCH_HOOK_INVALID_ID)
        return;
    patchlib_uninstall_hook(g_player_save_hook);
    g_player_save_hook = PATCH_HOOK_INVALID_ID;
}

void reject_unknown_keys(const nlohmann::json &object, const std::set<std::string> &allowed,
                         const char *where) {
    for (const auto &[key, value] : object.items()) {
        (void)value;
        if (allowed.find(key) == allowed.end())
            throw std::invalid_argument(std::string(where) + ": unknown field '" + key + "'");
    }
}

std::string require_string(const nlohmann::json &object, const char *key, const char *where) {
    if (!object.contains(key) || !object.at(key).is_string() || object.at(key).get<std::string>().empty())
        throw std::invalid_argument(std::string(where) + ": '" + key + "' must be a non-empty string");
    return object.at(key).get<std::string>();
}

int require_positive_int(const nlohmann::json &object, const char *key, const char *where) {
    if (!object.contains(key) || !object.at(key).is_number_integer())
        throw std::invalid_argument(std::string(where) + ": '" + key + "' must be an integer");
    const int value = object.at(key).get<int>();
    if (value <= 0)
        throw std::invalid_argument(std::string(where) + ": '" + key + "' must be greater than zero");
    return value;
}

void parse_runtime_manifest(const nlohmann::json &root, lualoader::lua_mod_handle_t *handle,
                            bool &multiplayer_safe) {
    if (!root.is_object())
        throw std::invalid_argument("luamod.json: root must be an object");
    reject_unknown_keys(root, {"schema_version", "entry", "api_version", "version", "multiplayer"},
                        "luamod.json");

    if (require_positive_int(root, "schema_version", "luamod.json") != LUA_MOD_SCHEMA_VERSION)
        throw std::invalid_argument("luamod.json: unsupported schema_version (expected 2)");
    if (require_positive_int(root, "api_version", "luamod.json") != LUA_MOD_API_VERSION)
        throw std::invalid_argument("luamod.json: unsupported api_version (expected 2)");

    handle->entry = require_string(root, "entry", "luamod.json");
    const std::filesystem::path entry(handle->entry);
    if (entry.is_absolute() || entry.extension() != ".lua" || handle->entry.find('\\') != std::string::npos)
        throw std::invalid_argument("luamod.json: 'entry' must be a relative .lua path using '/'");
    for (const auto &part : entry) {
        if (part == "..")
            throw std::invalid_argument("luamod.json: 'entry' must not contain '..'");
    }

    if (!root.contains("version") || !root.at("version").is_object())
        throw std::invalid_argument("luamod.json: 'version' must be an object");
    const auto &version = root.at("version");
    reject_unknown_keys(version, {"name", "code"}, "luamod.json.version");
    handle->info.version = require_string(version, "name", "luamod.json.version");
    handle->info.version_code = require_positive_int(version, "code", "luamod.json.version");
    handle->info.api_version = LUA_MOD_API_VERSION;

    if (!root.contains("multiplayer") || !root.at("multiplayer").is_object())
        throw std::invalid_argument("luamod.json: 'multiplayer' must be an object");
    const auto &multiplayer = root.at("multiplayer");
    reject_unknown_keys(multiplayer, {"safe"}, "luamod.json.multiplayer");
    if (!multiplayer.contains("safe") || !multiplayer.at("safe").is_boolean())
        throw std::invalid_argument("luamod.json.multiplayer: 'safe' must be a boolean");
    multiplayer_safe = multiplayer.at("safe").get<bool>();
}

} // namespace

/// 加载一个 Lua Mod（由内核在安装/启用时调用）。
///
/// 流程：
///   1. 校验 manifest/path，重复加载直接忽略
///   2. 严格读取 schema v2 luamod.json；未知字段和旧格式直接拒绝
///   3. lua_engine::load 创建独立状态机并执行入口脚本
///   4. 成功后才放进 lua_mod_handles / 联机信息表
///
/// 任何一步失败都会走 lua_engine::close，确保状态机/回调/原生库不残留。
ml_result_t lualoader::core::load_mod(mod_manifest_t *mod_manifest) {
    if (!mod_manifest || !mod_manifest->path) {
        LOG_ERROR("load_mod: null manifest or path");
        return ML_ERROR_INVALID_PARAM;
    }

    // 重复加载同一个 Mod 会被忽略（热重载已移除；更换版本请重启游戏）。
    const std::string mod_id = mod_manifest->mod_id ? mod_manifest->mod_id : "";
    if (lua_mod_handles.find(mod_id) != lua_mod_handles.end()) {
        LOG_WARN("Lua mod already loaded: {}", mod_id);
        return ML_SUCCESS;
    }

    LOG_INFO("Starting to load Lua mod: mod_id={}, path={}, private_dir={}",
             mod_manifest->mod_id ? mod_manifest->mod_id : "(null)", mod_manifest->path,
             mod_manifest->private_dir ? mod_manifest->private_dir : "(null)");

    std::filesystem::path config_path(mod_manifest->path);
    if (!std::filesystem::exists(config_path)) {
        LOG_ERROR("Mod config not found: {}", config_path.string());
        return ML_ERROR_NOT_FOUND;
    }

    auto *handle = new lua_mod_handle_t;
    auto *multiplayer_info = new multiplayer_mod_info_t;

    try {
        std::ifstream mod_file(config_path);
        auto json_data = nlohmann::json::parse(mod_file);

        handle->mod_id = mod_manifest->mod_id ? mod_manifest->mod_id : "";
        if (handle->mod_id.empty())
            throw std::invalid_argument("TEFKernel did not provide a mod id");
        handle->config_path = config_path.string();
        handle->logs_dir = mod_manifest->logs_dir ? mod_manifest->logs_dir : "";
        bool multiplayer_safe = false;
        parse_runtime_manifest(json_data, handle, multiplayer_safe);

        std::string err;
        const std::string private_dir =
            mod_manifest->private_dir ? mod_manifest->private_dir : config_path.parent_path().string();
        if (!lua_engine::load(handle, config_path.string(), private_dir, err)) {
            LOG_ERROR("Failed to load Lua mod {}: {}", handle->mod_id, err);
            // load 失败时可能已预加载原生库，必须 close 以释放（否则句柄泄漏/残留）
            lua_engine::close(handle);
            delete handle;
            delete multiplayer_info;
            return ML_ERROR;
        }

        multiplayer_info->mod_id = strdup(handle->mod_id.c_str());
        multiplayer_info->is_multiplayer_safe = multiplayer_safe ? 1 : 0;
        multiplayer_info->version = strdup(handle->info.version.c_str());
        multiplayer_info->version_code = handle->info.version_code;

        lua_mod_handles.emplace(handle->mod_id, handle);
        lua_mod_multiplayer_infos.emplace(handle->mod_id, multiplayer_info);

        LOG_INFO("Lua mod loaded: {} v{}, entry={}", handle->mod_id, handle->info.version, handle->entry);
        return ML_SUCCESS;
    } catch (const nlohmann::json::parse_error &e) {
        LOG_ERROR("JSON parse error while loading mod {}: {}", mod_manifest->mod_id, e.what());
    } catch (const std::filesystem::filesystem_error &e) {
        LOG_ERROR("Filesystem error while loading mod {}: {}", mod_manifest->mod_id, e.what());
    } catch (const std::exception &e) {
        LOG_ERROR("Exception while loading mod {}: {}", mod_manifest->mod_id, e.what());
    }

    lua_engine::close(handle);
    delete handle;
    delete multiplayer_info;
    return ML_ERROR;
}

/// 卸载一个 Lua Mod（由内核在禁用/退出时调用）。
/// 加载器直接统一注销资源并关闭状态机；Mod 不参与退出清理。
ml_result_t lualoader::core::unload_mod(mod_manifest_t *mod_manifest) {
    if (!mod_manifest || !mod_manifest->mod_id) {
        LOG_ERROR("unload_mod: null manifest or mod_id");
        return ML_ERROR_INVALID_PARAM;
    }
    LOG_INFO("Unloading Lua mod: {}", mod_manifest->mod_id);

    const auto it = lua_mod_handles.find(mod_manifest->mod_id);
    if (it == lua_mod_handles.end()) {
        LOG_WARN("Mod not found: {}", mod_manifest->mod_id);
        return ML_ERROR_NOT_FOUND;
    }

    auto *handle = it->second;

    gui::on_mod_unloaded(mod_manifest->mod_id);
    lua_engine::close(handle);
    delete handle;

    const auto info_it = lua_mod_multiplayer_infos.find(mod_manifest->mod_id);
    if (info_it != lua_mod_multiplayer_infos.end()) {
        free(const_cast<char *>(info_it->second->mod_id));
        free(const_cast<char *>(info_it->second->version));
        delete info_it->second;
        lua_mod_multiplayer_infos.erase(info_it);
    }

    lua_mod_handles.erase(it);
    LOG_INFO("Lua mod unloaded: {}", mod_manifest->mod_id);
    return ML_SUCCESS;
}

/// 依次调用所有 Mod 生命周期表的 on_gui(mod)（由 GUI 每帧渲染时调用）。
void lualoader::core::call_all_on_gui() {
    for (auto &kv : lua_mod_handles) {
        lua_engine::call_on_gui(kv.second);
    }
}

void lualoader::core::call_all_on_save() {
    for (auto &kv : lua_mod_handles)
        lua_engine::call_on_save(kv.second);
}

/// 调用入口生命周期表的 init(mod)。
/// 由内核在 load_mod 成功后调用。
ml_result_t lualoader::core::init_mod(mod_manifest_t *mod_manifest) {
    if (!mod_manifest || !mod_manifest->mod_id)
        return ML_ERROR_INVALID_PARAM;
    LOG_INFO("Initializing Lua mod: {}", mod_manifest->mod_id);

    const auto it = lua_mod_handles.find(mod_manifest->mod_id);
    if (it == lua_mod_handles.end()) {
        LOG_ERROR("Cannot initialize mod - not found: {}", mod_manifest->mod_id);
        return ML_ERROR_NOT_FOUND;
    }

    lua_engine::call_init(it->second);
    LOG_INFO("Lua mod initialized: {}", mod_manifest->mod_id);
    return ML_SUCCESS;
}

const multiplayer_mod_info_t *lualoader::core::get_multiplayer_info(mod_manifest_t *mod_manifest) {
    if (!mod_manifest || !mod_manifest->mod_id)
        return nullptr;
    const auto it = lua_mod_multiplayer_infos.find(mod_manifest->mod_id);
    if (it == lua_mod_multiplayer_infos.end()) {
        LOG_WARN("Multiplayer info not found for mod: {}", mod_manifest->mod_id);
        return nullptr;
    }
    return it->second;
}

namespace {
bool g_ml_inited = false; // init_ml 幂等（内核可能调用两次）
} // namespace

/// 内核收到的 Mod 消息 → 对应 Mod 的 mod.net.on(channel)(payload, player)
static void on_mod_message(const char *mod_id, const char *channel, const uint8_t *data, int len, int player) {
    if (!mod_id)
        return;
    const auto it = lualoader::core::lua_mod_handles.find(mod_id);
    if (it == lualoader::core::lua_mod_handles.end() || !it->second)
        return;
    lualoader::lua_mod_handle_t *h = it->second;
    if (!h->L)
        return;

    const auto cb = h->net_recv_refs.find(channel ? channel : "");
    if (cb == h->net_recv_refs.end())
        return; // 该频道没注册回调，忽略

    lua_State *L = h->L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, cb->second);
    lua_pushlstring(L, reinterpret_cast<const char *>(data), (size_t)len);
    lua_pushinteger(L, player);
    if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
        const char *err = lua_tostring(L, -1);
        LOG_ERROR("[net] {}: on({}) failed: {}", mod_id, channel, err ? err : "?");
        lua_pop(L, 1);
    }
}

/// 加载器初始化（内核启动时调用；幂等，重复调用直接忽略）。
///
/// 负责：日志、联机消息回调、原生按键（Android 触摸 / PC 键盘）、GUI 渲染钩子。
/// 注意：服务端没有 GraphicsDevice/spriteBatch，必须跳过 GUI 安装。
ml_result_t lualoader::core::init_ml(ml_entry_t *ml_entry) {
    LOG_INFO("Initializing LuaLoader...");
    LOG_DEBUG("Platform: {}, Architecture: {}", LUALOADER_PLATFORM_NAME, LUALOADER_ARCH_NAME);

    if (g_ml_inited) {
        LOG_DEBUG("[init] init_ml called again, ignored");
        return ML_SUCCESS;
    }
    g_ml_inited = true;

    logger::init();
    logger::init_mod();

    install_player_save_hook();
    companion_save::install();

    // 联机：注册内核 Mod 消息回调（客户端发包 → 服务端这里分发）
    terraria_net_set_mod_message_handler(on_mod_message);

#if defined(__ANDROID__)
    if (ml_entry && ml_entry->private_dir)
        controls::configure_storage(ml_entry->private_dir);
    controls::install();
#else
    keybind::install();
#endif
    // 读取加载器隐藏配置（<private_dir>/config.json），按需开启调试工具
    if (ml_entry && ml_entry->private_dir) {
#ifdef LUALOADER_GUI
        gui::configure_storage(ml_entry->private_dir);
#endif
    }

#ifdef LUALOADER_GUI
    // 原生 GUI 对 Mod 永久开放：入口生命周期表定义 on_gui 的 Mod 都会被绘制。
    // 绘制走游戏自身的 XNA/Unity SpriteBatch。
    // 服务端（TerrariaServer）没有 GraphicsDevice / spriteBatch，
    // 安装 GUI 钩子会空指针崩溃，必须跳过。
    if (terraria_main_is_server())
        LOG_INFO("[gui] server mode: native GUI disabled");
    else
        gui::install();
#endif

    LOG_INFO("LuaLoader initialized successfully");
    return ML_SUCCESS;
}

/// 加载器关闭（内核退出/重载时调用）。
/// 逆序拆掉 init_ml 建立的东西：联机回调 → GUI → 所有 Mod → 全局回调 → 日志。
ml_result_t lualoader::core::cleanup_ml(ml_entry_t *ml_entry) {
    LOG_INFO("Cleaning up LuaLoader...");

    terraria_net_set_mod_message_handler(nullptr);
    uninstall_player_save_hook();
    companion_save::shutdown();

#ifdef LUALOADER_GUI
    gui::shutdown();
#endif

#if !defined(__ANDROID__)
    /* 必须在关闭 Mod 之前调用：内核 shutdown 会把当前键位写盘，
     * 先 unregister 会让注册项为空，保存出空配置。 */
    keybind::shutdown();
#endif

    for (auto &entry : lua_mod_handles) {
        lua_engine::close(entry.second);
        delete entry.second;
    }
    lua_mod_handles.clear();

    lua_api::shutdown_global_hooks();

    for (auto &entry : lua_mod_multiplayer_infos) {
        free(const_cast<char *>(entry.second->mod_id));
        free(const_cast<char *>(entry.second->version));
        delete entry.second;
    }
    lua_mod_multiplayer_infos.clear();

    LOG_INFO("LuaLoader cleaned up successfully");

    logger::shutdown_mod();
    logger::shutdown();

    g_ml_inited = false;
    return ML_SUCCESS;
}

/// 返回加载器自身的元信息（版本号需与 Info.json 保持一致）。
const ml_info_t *lualoader::core::get_info() {
    static ml_info_t info = {
        "lzup333.lualoader", 61, "4.0.0.0", 1, 0, nullptr,
    };
    return &info;
}
