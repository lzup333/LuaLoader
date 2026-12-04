#include "companion_save.hpp"

#include "core.hpp"
#include "json.hpp"
#include "logger.hpp"
#include "patchlib/field.h"
#include "patchlib/method.h"
#include "patchlib/struct/string.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace lualoader::companion_save {
namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;

constexpr char magic[] = {'T', 'E', 'F', 'L', 'L', '\1'};
constexpr size_t max_file = 8 * 1024 * 1024;
constexpr size_t max_mod = 1024 * 1024;
constexpr int max_depth = 32;

struct Session {
    lua_State *L;
    bool saving;
    Json previous;
    Json pending;
};
thread_local Session *current = nullptr;
thread_local bool dispatching = false;
std::mutex file_lock;

patch_hook_id_t hooks[] = {PATCH_HOOK_INVALID_ID, PATCH_HOOK_INVALID_ID, PATCH_HOOK_INVALID_ID,
                           PATCH_HOOK_INVALID_ID, PATCH_HOOK_INVALID_ID, PATCH_HOOK_INVALID_ID,
                           PATCH_HOOK_INVALID_ID, PATCH_HOOK_INVALID_ID};
std::atomic<bool> world_exit_pending{false};
#if defined(__ANDROID__)
patch_handle_t quitting_getter{};
#else
std::atomic<bool> save_and_quit_started{false};
#endif
std::atomic<bool> disconnect_pending{false};
std::atomic<bool> client_join_pending{false};
bool server_joined = false;
patch_handle_t net_mode_field{}, game_menu_field{}, game_menu_getter{}, server_character_field{};
patch_handle_t path_getter{}, cloud_getter{}, world_field{}, world_loaded{}, world_failed{};

Json encode(lua_State *L, int i, int depth, size_t &budget) {
    if (depth > max_depth || budget < 16)
        throw std::runtime_error("存档数据过深或过大");
    budget -= 16;
    switch (lua_type(L, i)) {
    case LUA_TBOOLEAN:
        return lua_toboolean(L, i) != 0;
    case LUA_TNUMBER:
        if (lua_isinteger(L, i))
            return lua_tointeger(L, i);
        if (std::isfinite(lua_tonumber(L, i)))
            return lua_tonumber(L, i);
        break;
    case LUA_TSTRING: {
        size_t size = 0;
        const char *str = lua_tolstring(L, i, &size);
        if (size > budget)
            throw std::runtime_error("存档字符串过长");
        budget -= size;
        return std::string(str, size);
    }
    case LUA_TTABLE: {
        if (!lua_checkstack(L, 4))
            throw std::runtime_error("Lua 栈空间不足");
        i = lua_absindex(L, i);
        Json object = Json::object(), array = Json::array();
        const size_t length = lua_rawlen(L, i);
        if (length > budget / 16)
            throw std::runtime_error("存档数组过长");
        size_t count = 0;
        lua_pushnil(L);
        while (lua_next(L, i)) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                auto key = encode(L, -2, depth + 1, budget).get<std::string>();
                object[key] = encode(L, -1, depth + 1, budget);
            } else if (lua_isinteger(L, -2) && lua_tointeger(L, -2) > 0 &&
                       static_cast<size_t>(lua_tointeger(L, -2)) <= length) {
                const auto index = static_cast<size_t>(lua_tointeger(L, -2) - 1);
                array[index] = encode(L, -1, depth + 1, budget);
                ++count;
            } else {
                throw std::runtime_error("存档表只接受字符串键或连续数组");
            }
            lua_pop(L, 1);
        }
        if (count && (!object.empty() || count != length))
            throw std::runtime_error("存档表不能混用数组和字符串键");
        return count ? array : object;
    }
    }
    throw std::runtime_error("不支持的存档值");
}

void decode(lua_State *L, const Json &value, int depth) {
    if (depth > max_depth || !lua_checkstack(L, 4))
        throw std::runtime_error("存档数据过深");
    if (value.is_boolean())
        lua_pushboolean(L, value.get<bool>());
    else if (value.is_number_integer())
        lua_pushinteger(L, value.get<lua_Integer>());
    else if (value.is_number())
        lua_pushnumber(L, value.get<lua_Number>());
    else if (value.is_string()) {
        const auto &s = value.get_ref<const std::string &>();
        lua_pushlstring(L, s.data(), s.size());
    } else if (value.is_array() || value.is_object()) {
        lua_newtable(L);
        lua_Integer i = 1;
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (value.is_object())
                lua_pushlstring(L, it.key().data(), it.key().size());
            decode(L, *it, depth + 1);
            if (value.is_object())
                lua_rawset(L, -3);
            else
                lua_rawseti(L, -2, i++);
        }
    } else {
        throw std::runtime_error("无效的存档值");
    }
}

int read(lua_State *L) {
    if (!current || current->L != L || current->previous.is_null()) {
        lua_pushnil(L);
        lua_pushnil(L);
        return 2;
    }
    const int top = lua_gettop(L);
    try {
        decode(L, current->previous.at("data"), 0);
        lua_pushinteger(L, current->previous.at("version").get<lua_Integer>());
        return 2;
    } catch (const std::exception &e) {
        lua_settop(L, top);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushstring(L, e.what());
        return 3;
    }
}

int write(lua_State *L) {
    const int top = lua_gettop(L);
    try {
        if (!current || current->L != L || !current->saving)
            throw std::runtime_error("只能在本地存档的保存回调中写入");
        const lua_Integer version = lua_isnoneornil(L, 2) ? 1 :
            (lua_isinteger(L, 2) ? lua_tointeger(L, 2) : 0);
        if (version <= 0 || !lua_istable(L, 1))
            throw std::runtime_error("需要数据表和正整数版本");
        size_t budget = max_mod;
        current->pending = {{"version", version}, {"data", encode(L, 1, 0, budget)}};
        lua_pushboolean(L, true);
        return 1;
    } catch (const std::exception &e) {
        lua_settop(L, top);
        lua_pushnil(L);
        lua_pushstring(L, e.what());
        return 2;
    }
}

Json load_file(const fs::path &path) {
    if (!fs::exists(path))
        return Json::object();
    const auto size = fs::file_size(path);
    if (size <= sizeof(magic) || size > max_file)
        throw std::runtime_error("伴生存档大小异常");
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char *>(bytes.data()), bytes.size()) ||
        !std::equal(std::begin(magic), std::end(magic), bytes.begin()))
        throw std::runtime_error("伴生存档文件头无效");
    auto mods = Json::from_cbor(bytes.begin() + sizeof(magic), bytes.end());
    if (!mods.is_object())
        throw std::runtime_error("伴生存档目录无效");
    return mods;
}

void write_file(const fs::path &path, const Json &mods) {
    const auto bytes = Json::to_cbor(mods);
    if (bytes.size() + sizeof(magic) > max_file)
        throw std::runtime_error("伴生存档超过大小上限");
    auto tmp = path;
    tmp += ".tmp";
    try {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file.write(magic, sizeof(magic));
        file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        file.close();
        fs::rename(tmp, path);
    } catch (...) {
        std::error_code ec;
        fs::remove(tmp, ec);
        throw;
    }
}

enum class Event { PlayerSave, PlayerLoad, WorldSave, WorldLoad };

void dispatch(Event event, const fs::path &path) {
    if (dispatching)
        return;
    struct Guard {
        Guard() { dispatching = true; }
        ~Guard() { current = nullptr; dispatching = false; }
    } guard;
    const bool saving = event == Event::PlayerSave || event == Event::WorldSave;
    if (path.empty()) {
        if (event == Event::PlayerSave)
            core::call_all_on_save();
        return;
    }
    std::lock_guard<std::mutex> lock(file_lock);
    Json mods;
    try {
        mods = load_file(path);
    } catch (const std::exception &e) {
        LOG_ERROR("[伴生存档] {}: {}", path.string(), e.what());
        if (event == Event::PlayerSave)
            core::call_all_on_save();
        return;
    }
    bool changed = false;
    for (const auto &[id, mod] : core::lua_mod_handles) {
        const int ref = event == Event::PlayerSave ? mod->save_ref :
                        event == Event::PlayerLoad ? mod->load_ref :
                        event == Event::WorldSave ? mod->world_save_ref : mod->world_load_ref;
        if (!mod->L || ref == LUA_NOREF)
            continue;
        auto *L = mod->L;
        Session session{L, saving, mods.contains(id) ? mods[id] : Json{}, Json{}};
        const int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
        lua_getglobal(L, "mod");
        current = &session;
        const int status = lua_pcall(L, 1, 0, 0);
        current = nullptr;
        if (status != LUA_OK) {
            const char *msg = lua_tostring(L, -1);
            LOG_ERROR("[伴生存档] {} 回调失败: {}", id, msg ? msg : "Lua 错误");
        } else if (!session.pending.is_null() && session.pending != session.previous) {
            mods[id] = std::move(session.pending);
            changed = true;
        }
        lua_settop(L, top);
    }
    if (changed) {
        try {
            write_file(path, mods);
        } catch (const std::exception &e) {
            LOG_ERROR("[伴生存档] {}: {}", path.string(), e.what());
        }
    }
}

fs::path companion_path(patch_handle_t file, const char *extension) {
    if (!file || !path_getter || !cloud_getter)
        return {};
    unsigned char cloud[16] = {};
    if (!patchlib_method_invoke_args(cloud_getter, file, cloud, nullptr) || cloud[0])
        return {};
    patch_handle_t value = nullptr;
    if (!patchlib_method_invoke_args(path_getter, file, &value, nullptr) || !value)
        return {};
    char *raw = patchlib_string_cstr(value);
    patchlib_free(value);
    std::string name = raw ? raw : "";
    std::free(raw);
    auto path = fs::u8path(name);
    std::error_code ec;
    if (path.extension() != extension || !fs::is_regular_file(path, ec))
        return {};
    path += ".tef.ll";
    return path;
}

void run(Event event, patch_handle_t file, const char *extension) {
    try {
        dispatch(event, companion_path(file, extension));
    } catch (const std::exception &e) {
        LOG_ERROR("[伴生存档] {}", e.what());
    }
}

void world_event(Event event) {
    if (!world_field)
        return;
    patch_handle_t file = nullptr;
    patchlib_field_get_value(world_field, nullptr, &file);
    run(event, file, ".wld");
    patchlib_free(file);
}

void player_loaded(patch_handle_t file, void **, void *, const patch_method_signature_t *) {
    run(Event::PlayerLoad, file, ".plr");
}

void world_saved(patch_handle_t, void **args, void *, const patch_method_signature_t *) {
    if (!args || !args[0] || *static_cast<const bool *>(args[0]))
        return;
    world_event(Event::WorldSave);
}

void world_load_done(patch_handle_t, void **, void *, const patch_method_signature_t *) {
    if (!world_failed)
        return;
#if defined(__ANDROID__)
    if (!world_loaded)
        return;
    bool loaded = false;
    patchlib_field_get_value(world_loaded, nullptr, &loaded);
    if (!loaded)
        return;
#endif
    bool failed = true;
    patchlib_field_get_value(world_failed, nullptr, &failed);
    if (!failed)
        world_event(Event::WorldLoad);
}

void world_exit_done(patch_handle_t, void **, void *, const patch_method_signature_t *) {
    // 原版可能在后台线程保存并退出，Lua 清理放到主线程执行。
    world_exit_pending.store(true);
}

#if defined(__ANDROID__)
bool read_managed_bool(patch_handle_t getter, bool fallback) {
    // libffi 的窄整数返回值需要一个机器字大小的缓冲区。
    uintptr_t result = 0;
    if (!getter || !patchlib_method_invoke_args(getter, nullptr, &result, nullptr))
        return fallback;
    return static_cast<uint8_t>(result) != 0;
}

bool actively_quitting() {
    return read_managed_bool(quitting_getter, false);
}
#else
bool save_and_quit_start(patch_handle_t, void **, const patch_method_signature_t *, void *) {
    save_and_quit_started.store(true);
    return false;
}

bool actively_quitting() {
    return save_and_quit_started.load();
}
#endif

void client_setup_done(patch_handle_t, void **, void *, const patch_method_signature_t *) {
#if !defined(__ANDROID__)
    save_and_quit_started.store(false);
#endif
    client_join_pending.store(true);
}

void client_loop_done(patch_handle_t, void **, void *, const patch_method_signature_t *) {
    client_join_pending.store(false);
    disconnect_pending.store(true);
}

bool playing_as_client() {
    int mode = 0;
    if (net_mode_field)
        patchlib_field_get_value(net_mode_field, nullptr, &mode);
    if (mode != 1)
        return false;
    bool menu = true;
    if (game_menu_field) {
        patchlib_field_get_value(game_menu_field, nullptr, &menu);
        return !menu;
    }
#if defined(__ANDROID__)
    return !read_managed_bool(game_menu_getter, true);
#else
    return false;
#endif
}

void dispatch_world_lifecycle(patch_handle_t, void **, void *, const patch_method_signature_t *) {
    const bool saved_and_quit = world_exit_pending.exchange(false);
    // 主动退出由保存线程落盘。连接线程可能更早结束，必须等保存回调返回。
    const bool disconnected = disconnect_pending.exchange(false) && server_joined && !actively_quitting();
    const bool left_server = server_joined && (saved_and_quit || disconnected);
    if (left_server)
        server_joined = false;
    if (saved_and_quit || left_server) {
        for (const auto &entry : core::lua_mod_handles) {
            if (left_server)
                lua_engine::call_on_server_leave(entry.second);
            lua_engine::call_on_world_exit(entry.second);
        }
        return;
    }
    if (!server_joined && client_join_pending.load() && !actively_quitting() &&
        playing_as_client() && client_join_pending.exchange(false)) {
        server_joined = true;
        bool server_character = true;
        if (server_character_field)
            patchlib_field_get_value(server_character_field, nullptr, &server_character);
        for (const auto &entry : core::lua_mod_handles)
            lua_engine::call_on_server_join(entry.second, server_character);
    }
}

void hook(size_t index, const char *ns, const char *type, const char *name, int argc,
          postfix_callback_t postfix, prefix_callback_t prefix = nullptr) {
    auto cls = patchlib_type_get_type(ns, type);
    auto method = cls ? patchlib_type_get_method_by_param_count(cls, name, argc) : nullptr;
    if (method)
        hooks[index] = patchlib_install_prepost_hook(method, prefix, postfix);
    if (hooks[index] == PATCH_HOOK_INVALID_ID)
        LOG_WARN("[伴生存档] 无法挂接 {}.{}", type, name);
    patchlib_free(method);
    patchlib_free(cls);
}
} // namespace

void register_api(lua_State *L) {
    lua_newtable(L);
    lua_pushcfunction(L, read);
    lua_setfield(L, -2, "read");
    lua_pushcfunction(L, write);
    lua_setfield(L, -2, "write");
    lua_setfield(L, -2, "save");
}

void player_saved(patch_handle_t file) {
    run(Event::PlayerSave, file, ".plr");
}

void install() {
    auto data = patchlib_type_get_type("Terraria.IO", "FileData");
    auto main = patchlib_type_get_type("Terraria", "Main");
    auto gen = patchlib_type_get_type("Terraria", "WorldGen");
    if (data) {
        path_getter = patchlib_type_get_method_by_param_count(data, "get_Path", 0);
        cloud_getter = patchlib_type_get_method_by_param_count(data, "get_IsCloudSave", 0);
    }
    if (main) {
        world_field = patchlib_type_get_field(main, "ActiveWorldFileData");
        net_mode_field = patchlib_type_get_field(main, "netMode");
        server_character_field = patchlib_type_get_field(main, "ServerSideCharacter");
#if defined(__ANDROID__)
        game_menu_getter = patchlib_type_get_method_by_param_count(main, "get_gameMenu", 0);
        quitting_getter = patchlib_type_get_method_by_param_count(main, "get_Quitting", 0);
#else
        game_menu_field = patchlib_type_get_field(main, "gameMenu");
#endif
    }
    if (gen) {
#if defined(__ANDROID__)
        world_loaded = patchlib_type_get_field(gen, "loadSuccess");
#endif
        world_failed = patchlib_type_get_field(gen, "loadFailed");
    }
    patchlib_free(data);
    patchlib_free(main);
    patchlib_free(gen);

    hook(0, "Terraria.IO", "PlayerFileData", "SetAsActive", 0, player_loaded);
    hook(3, "Terraria", "Main", "Update", 1, dispatch_world_lifecycle);
    if (hooks[3] != PATCH_HOOK_INVALID_ID) {
        hook(4, "Terraria", "WorldGen", "SaveAndQuitCallBack", 1, world_exit_done);
#if !defined(__ANDROID__)
        hook(5, "Terraria", "WorldGen", "SaveAndQuit", 1, nullptr, save_and_quit_start);
#endif
        hook(6, "Terraria", "Netplay", "InnerClientLoop", 0, client_loop_done);
        hook(7, "Terraria", "Netplay", "ClientLoopSetup", 1, client_setup_done);
    }
#if defined(__ANDROID__)
    hook(1, "Terraria.IO", "WorldFile", "InternalSaveWorld", 2, world_saved);
    hook(2, "Terraria.IO", "WorldFile", "LoadWorld", 1, world_load_done);
#else
    hook(1, "Terraria.IO", "WorldFile", "InternalSaveWorld", 3, world_saved);
    hook(2, "Terraria.IO", "WorldFile", "LoadWorld", 0, world_load_done);
#endif
}

void shutdown() {
    for (auto &id : hooks) {
        if (id != PATCH_HOOK_INVALID_ID)
            patchlib_uninstall_hook(id);
        id = PATCH_HOOK_INVALID_ID;
    }
    world_exit_pending.store(false);
#if defined(__ANDROID__)
    patchlib_free(quitting_getter);
    quitting_getter = nullptr;
#else
    save_and_quit_started.store(false);
#endif
    disconnect_pending.store(false);
    client_join_pending.store(false);
    server_joined = false;
    for (auto *handle : {&path_getter, &cloud_getter, &world_field, &world_loaded, &world_failed,
                         &net_mode_field, &game_menu_field, &game_menu_getter, &server_character_field}) {
        patchlib_free(*handle);
        *handle = nullptr;
    }
}
} // namespace lualoader::companion_save
