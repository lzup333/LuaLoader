/*******************************************************************************
 * LuaLoader - item_slot_manager
 ******************************************************************************/

#include "item_slot.h"

#include "patchlib/field.h"
#include "patchlib/method.h"
#include "patchlib/property.h"
#include "patchlib/struct/array.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    float x;
    float y;
} xna_vector2_t;

struct terraria_item_slot_t {
    patch_handle_t items;
#if defined(__ANDROID__)
    void *items_root;
    unsigned int items_pin;
#endif
    int context;
};

static patch_handle_t g_item_type = PATCH_NULL;
static patch_handle_t g_item_ctor = PATCH_NULL;
static patch_handle_t g_set_defaults = PATCH_NULL;
static patch_handle_t g_item_type_field = PATCH_NULL;
static patch_handle_t g_item_stack_field = PATCH_NULL;
static patch_handle_t g_prefix = PATCH_NULL;
static patch_handle_t g_apply_prefix = PATCH_NULL;
static patch_handle_t g_handle = PATCH_NULL;
static patch_handle_t g_draw = PATCH_NULL;
static patch_handle_t g_mouse_x_field = PATCH_NULL;
static patch_handle_t g_mouse_y_field = PATCH_NULL;
static patch_handle_t g_inventory_scale_field = PATCH_NULL;
static patch_handle_t g_mouse_x_getter = PATCH_NULL;
static patch_handle_t g_mouse_y_getter = PATCH_NULL;
static patch_handle_t g_inventory_scale_getter = PATCH_NULL;
static patch_handle_t g_local_player_getter = PATCH_NULL;
static patch_handle_t g_mouse_interface_field = PATCH_NULL;
static bool g_ready = false;
static bool g_initialized = false;
#if defined(__ANDROID__)
static patch_handle_t g_array_set_value;
static patch_handle_t g_spawn_item;
static patch_handle_t g_cursor_highlight, g_select_highlight, g_highlight_scale;
static patch_handle_t g_position;
static patch_handle_t g_game_menu_field;
static patch_handle_t g_game_menu_getter;
#endif

static bool store_slot_item(terraria_item_slot_t *slot, patch_handle_t item) {
#if defined(__ANDROID__)
    int index = 0;
    void *args[] = {&item, &index};
    return patchlib_method_invoke_args(g_array_set_value, slot->items, NULL, args);
#else
    return patchlib_array_set(slot->items, 0, &item);
#endif
}

static patch_handle_t property_getter(patch_handle_t type, const char *name) {
    patch_handle_t property = patchlib_type_get_property(type, name);
    if (!patchlib_is_valid(property))
        return PATCH_NULL;
    patch_handle_t getter = patchlib_property_get_get_method(property);
    patchlib_free(property);
    return getter;
}

static int read_static_int(patch_handle_t field, patch_handle_t getter) {
    unsigned char value[16] = {0};
    if (patchlib_is_valid(field))
        patchlib_field_get_value(field, PATCH_NULL, value);
    else if (patchlib_is_valid(getter))
        patchlib_method_invoke_args(getter, PATCH_NULL, value, NULL);
    int result = 0;
    memcpy(&result, value, sizeof(result));
    return result;
}

static float read_static_float(patch_handle_t field, patch_handle_t getter,
                               float fallback) {
    unsigned char value[16] = {0};
    if (patchlib_is_valid(field))
        patchlib_field_get_value(field, PATCH_NULL, value);
    else if (patchlib_is_valid(getter))
        patchlib_method_invoke_args(getter, PATCH_NULL, value, NULL);
    else
        return fallback;
    float result = fallback;
    memcpy(&result, value, sizeof(result));
    return result > 0.0f ? result : fallback;
}

static bool slot_item(const terraria_item_slot_t *slot, patch_handle_t *item) {
    return slot && patchlib_is_valid(slot->items) && item &&
           patchlib_array_at(slot->items, 0, item) && patchlib_is_valid(*item);
}

static void init_item_slots(void) {
    g_initialized = true;
#if defined(__ANDROID__)
    patch_handle_t array_type = patchlib_type_get_type("System", "Array");
    const patch_handle_t set_value_params[] = {
        patchlib_type_get_type("System", "Object"),
        patchlib_type_get_type("System", "Int32")
    };
    if (patchlib_is_valid(array_type) && patchlib_is_valid(set_value_params[0]) &&
        patchlib_is_valid(set_value_params[1]))
        g_array_set_value = patchlib_type_get_method_by_param_types(
            array_type, "SetValue", 2, set_value_params);
    if (!patchlib_is_valid(g_array_set_value))
        return;
#endif
    patch_handle_t item_slot =
            patchlib_type_get_type("Terraria.UI", "ItemSlot");
    patch_handle_t main = patchlib_type_get_type("Terraria", "Main");
    patch_handle_t player = patchlib_type_get_type("Terraria", "Player");
    g_item_type = patchlib_type_get_type("Terraria", "Item");
    if (!patchlib_is_valid(item_slot) || !patchlib_is_valid(main) ||
        !patchlib_is_valid(g_item_type))
        goto cleanup;

    g_item_ctor = patchlib_type_get_method_by_param_count(g_item_type, ".ctor", 0);
    g_set_defaults =
            patchlib_type_get_method_by_param_count(g_item_type, "SetDefaults", 2);
    g_item_type_field = patchlib_type_get_field(g_item_type, "type");
    g_item_stack_field = patchlib_type_get_field(g_item_type, "stack");
    g_prefix = patchlib_type_get_field(g_item_type, "prefix");
    g_apply_prefix = patchlib_type_get_method_by_param_count(g_item_type, "Prefix", 1);
#if defined(__ANDROID__)
    g_spawn_item = patchlib_type_get_method_by_param_count(g_item_type, "NewItem", 9);
    patch_handle_t entity = patchlib_type_get_type("Terraria", "Entity");
    if (patchlib_is_valid(entity))
        g_position = patchlib_type_get_field(entity, "position");
    g_game_menu_field = patchlib_type_get_field(main, "gameMenu");
    if (!patchlib_is_valid(g_game_menu_field))
        g_game_menu_getter = property_getter(main, "gameMenu");
    g_handle = patchlib_type_get_method_by_param_count(item_slot, "Handle", 3);
    g_cursor_highlight = patchlib_type_get_field(item_slot, "CursorHighlight");
    g_select_highlight = patchlib_type_get_field(item_slot, "SelectHighlight");
    g_highlight_scale = patchlib_type_get_field(item_slot, "HighlightScale");
#else
    g_handle = patchlib_type_get_method_by_param_count(item_slot, "Handle", 4);
#endif
    g_draw = patchlib_type_get_method_by_param_count(item_slot, "Draw", 6);

    g_mouse_x_field = patchlib_type_get_field(main, "mouseX");
    g_mouse_y_field = patchlib_type_get_field(main, "mouseY");
    g_inventory_scale_field = patchlib_type_get_field(main, "inventoryScale");
    if (!patchlib_is_valid(g_mouse_x_field))
        g_mouse_x_getter = property_getter(main, "mouseX");
    if (!patchlib_is_valid(g_mouse_y_field))
        g_mouse_y_getter = property_getter(main, "mouseY");
    if (!patchlib_is_valid(g_inventory_scale_field))
        g_inventory_scale_getter = property_getter(main, "inventoryScale");
    g_local_player_getter = property_getter(main, "LocalPlayer");
    if (patchlib_is_valid(player))
        g_mouse_interface_field =
                patchlib_type_get_field(player, "mouseInterface");

    g_ready = patchlib_is_valid(g_item_ctor) &&
              patchlib_is_valid(g_set_defaults) &&
              patchlib_is_valid(g_item_type_field) &&
              patchlib_is_valid(g_item_stack_field) &&
              patchlib_is_valid(g_handle) && patchlib_is_valid(g_draw) &&
              (patchlib_is_valid(g_mouse_x_field) ||
               patchlib_is_valid(g_mouse_x_getter)) &&
              (patchlib_is_valid(g_mouse_y_field) ||
               patchlib_is_valid(g_mouse_y_getter));

cleanup:
    if (patchlib_is_valid(item_slot))
        patchlib_free(item_slot);
    if (patchlib_is_valid(main))
        patchlib_free(main);
    if (patchlib_is_valid(player))
        patchlib_free(player);
}

#if defined(__ANDROID__)
unsigned int lualoader_item_slot_retain(patch_handle_t item);
void lualoader_item_slot_release(unsigned int root);
#endif

terraria_item_slot_t *terraria_item_slot_create(const int context) {
    if (!g_initialized)
        init_item_slots();
    if (!g_ready)
        return NULL;
    terraria_item_slot_t *slot = calloc(1, sizeof(*slot));
    if (!slot)
        return NULL;
    slot->items = patchlib_array_create(1, g_item_type);
    slot->context = context;
#if defined(__ANDROID__)
    /* 原生结构体中的对象指针不能阻止 IL2CPP GC 回收数组。 */
    if (patchlib_is_valid(slot->items)) {
        if (patchlib_object_root && patchlib_object_unroot)
            slot->items_root = patchlib_object_root(slot->items);
        if (!slot->items_root)
            slot->items_pin = lualoader_item_slot_retain(slot->items);
    }
    if (!slot->items_root && !slot->items_pin) {
        terraria_item_slot_destroy(slot);
        return NULL;
    }
#endif
    patch_handle_t item = PATCH_NULL;
    if (!patchlib_is_valid(slot->items) ||
        !patchlib_constructor_invoke(g_item_ctor, &item, NULL) ||
        !patchlib_is_valid(item) ||
        !store_slot_item(slot, item)) {
        if (patchlib_is_valid(item))
            patchlib_free(item);
        terraria_item_slot_destroy(slot);
        return NULL;
    }
    patchlib_free(item);
    return slot;
}

void terraria_item_slot_destroy(terraria_item_slot_t *slot) {
    if (!slot)
        return;
#if defined(__ANDROID__)
    if (slot->items_root)
        patchlib_object_unroot(slot->items_root);
    if (slot->items_pin)
        lualoader_item_slot_release(slot->items_pin);
#endif
    if (patchlib_is_valid(slot->items))
        patchlib_free(slot->items);
    free(slot);
}

bool terraria_item_slot_set_item(terraria_item_slot_t *slot, int type,
                                 int stack, int prefix) {
    if (!slot || !patchlib_is_valid(slot->items))
        return false;
    if (type <= 0 || stack <= 0) {
        type = 0;
        stack = 0;
        prefix = 0;
    }
    /* 按钮填充创建独立物品，避免原地修改原版拖放逻辑可能仍持有的实例。 */
    patch_handle_t item = PATCH_NULL;
    if (!patchlib_constructor_invoke(g_item_ctor, &item, NULL) ||
        !patchlib_is_valid(item)) {
        if (patchlib_is_valid(item))
            patchlib_free(item);
        return false;
    }
#if defined(__ANDROID__)
    typedef void (*set_defaults_fn)(void *, int, void *, void *);
    set_defaults_fn set_defaults = (set_defaults_fn)patchlib_method_get_pointer(g_set_defaults);
    bool ok = set_defaults != NULL;
    if (ok)
        set_defaults(item, type, NULL, NULL);
#else
    patch_handle_t variant = PATCH_NULL;
    void *args[2] = {&type, &variant};
    bool ok = patchlib_method_invoke_args(g_set_defaults, item, PATCH_NULL, args);
#endif
    if (ok && prefix > 0) {
        unsigned char applied[16] = {0};
        unsigned char actual = 0;
        void *prefix_args[] = {&prefix};
        ok = patchlib_is_valid(g_apply_prefix) && patchlib_is_valid(g_prefix) &&
             patchlib_method_invoke_args(g_apply_prefix, item, applied, prefix_args) && applied[0];
        if (ok) {
            patchlib_field_get_value(g_prefix, item, &actual);
            ok = actual == prefix;
        }
    }
    if (ok) {
        patchlib_field_set_value(g_item_stack_field, item, &stack);
        ok = store_slot_item(slot, item);
    }
    patchlib_free(item);
    return ok;
}

bool terraria_item_slot_get_item(const terraria_item_slot_t *slot, int *type,
                                 int *stack, int *prefix) {
    patch_handle_t item = PATCH_NULL;
    if (!type || !stack || !slot_item(slot, &item))
        return false;
    patchlib_field_get_value(g_item_type_field, item, type);
    patchlib_field_get_value(g_item_stack_field, item, stack);
    if (prefix) {
        unsigned char value = 0;
        if (*type > 0 && *stack > 0 && patchlib_is_valid(g_prefix))
            patchlib_field_get_value(g_prefix, item, &value);
        *prefix = value;
    }
    patchlib_free(item);
    return true;
}

void terraria_item_slot_clear(terraria_item_slot_t *slot) {
    terraria_item_slot_set_item(slot, 0, 0, 0);
}

float terraria_item_slot_size(void) {
    if (!g_initialized)
        init_item_slots();
    return 52.0f * read_static_float(g_inventory_scale_field, g_inventory_scale_getter, 1.0f);
}

#if defined(__ANDROID__)
bool terraria_item_slot_drop(terraria_item_slot_t *slot) {
    patch_handle_t item = PATCH_NULL;
    if (!patchlib_is_valid(g_spawn_item) || !patchlib_is_valid(g_position) ||
        !patchlib_is_valid(g_prefix) || !patchlib_is_valid(g_local_player_getter) ||
        (!patchlib_is_valid(g_game_menu_field) && !patchlib_is_valid(g_game_menu_getter)) ||
        read_static_int(g_game_menu_field, g_game_menu_getter) || !slot_item(slot, &item))
        return false;

    int type = 0, stack = 0;
    unsigned char prefix = 0;
    patchlib_field_get_value(g_item_type_field, item, &type);
    patchlib_field_get_value(g_item_stack_field, item, &stack);
    patchlib_field_get_value(g_prefix, item, &prefix);
    if (type <= 0 || stack <= 0)
        return false;

    patch_handle_t player = PATCH_NULL, empty = PATCH_NULL;
    if (!patchlib_method_invoke_args(g_local_player_getter, PATCH_NULL, &player, NULL) ||
        !patchlib_is_valid(player) ||
        !patchlib_constructor_invoke(g_item_ctor, &empty, NULL) ||
        !patchlib_is_valid(empty))
        return false;

    xna_vector2_t position = {0};
    patchlib_field_get_value(g_position, player, &position);
    int x = (int)position.x + 24, y = (int)position.y;
    int width = 1, height = 1, item_prefix = prefix, ownership = 0;
    bool no_broadcast = false;
    int result = -1;
    void *args[] = {&x, &y, &width, &height, &type, &stack, &no_broadcast,
                    &item_prefix, &ownership};
    /* 原版返回 400 表示未能生成。 */
    if (!patchlib_method_invoke_args(g_spawn_item, PATCH_NULL, &result, args) ||
        result < 0 || result >= 400)
        return false;
    return store_slot_item(slot, empty);
}
#endif

#if defined(__ANDROID__)
bool terraria_item_slot_draw_pe(terraria_item_slot_t *slot,
                             patch_handle_t sprite_batch, float x, float y,
                             bool allow_interact, bool hover, bool selected) {
#else
bool terraria_item_slot_draw(terraria_item_slot_t *slot,
                             patch_handle_t sprite_batch, const float x,
                             const float y, const bool allow_interact) {
#endif
    if (!slot || !patchlib_is_valid(slot->items) ||
        !patchlib_is_valid(sprite_batch) || !g_ready)
        return false;

    const float scale = read_static_float(
            g_inventory_scale_field, g_inventory_scale_getter, 1.0f);
    const int mouse_x = read_static_int(g_mouse_x_field, g_mouse_x_getter);
    const int mouse_y = read_static_int(g_mouse_y_field, g_mouse_y_getter);
    const float size = 52.0f * scale;
#if defined(__ANDROID__)
    /* LuaLoader 已按当前触点位置和窗口归属判定命中。 */
    if (allow_interact) {
#else
    if (allow_interact && mouse_x >= x && mouse_x < x + size &&
        mouse_y >= y && mouse_y < y + size) {
#endif
        if (patchlib_is_valid(g_local_player_getter) &&
            patchlib_is_valid(g_mouse_interface_field)) {
            patch_handle_t player = PATCH_NULL;
            patchlib_method_invoke_args(g_local_player_getter, PATCH_NULL,
                                        &player, NULL);
            if (patchlib_is_valid(player)) {
                const bool mouse_interface = true;
                patchlib_field_set_value(g_mouse_interface_field, player,
                                         (void *) &mouse_interface);
                patchlib_free(player);
            }
        }
        int index = 0;
        void *handle_args[4] = {
                &slot->items, &slot->context, &index, (void *) &allow_interact};
        patchlib_method_invoke_args(g_handle, PATCH_NULL, PATCH_NULL,
                                    handle_args);
    }

    int index = 0;
    /* 默认槽只在绘制时避开背包快捷栏上下文，交互仍使用调用方指定的上下文。 */
#if defined(__ANDROID__)
    // PE 的箱子格支持原版选中高亮，也不受合成过滤和复制模式的格子样式影响。
    int draw_context = slot->context == 0 ? 3 : slot->context;
#else
    int draw_context = slot->context == 0 ? 22 : slot->context;
#endif
    xna_vector2_t position = {x, y};
    unsigned char transparent[16] = {0};
    void *draw_args[6] = {&sprite_batch, &slot->items, &draw_context,
                          &index, &position, transparent};
#if defined(__ANDROID__)
    typedef struct { unsigned char a, b, g, r; } xna_color_t;
    typedef void (*draw_fn_t)(void *, void *, int, int, xna_vector2_t, xna_color_t, void *);
    draw_fn_t draw = (draw_fn_t) patchlib_method_get_pointer(g_draw);
    if (!draw) return false;
    // 与原版 UI 一样，在交互完成后、绘制之前设置高亮。
    bool old_hover = false, old_selected = false;
    float old_scale = 0, highlight_scale = -1;
    const bool highlight_available = patchlib_is_valid(g_cursor_highlight) &&
        patchlib_is_valid(g_select_highlight) && patchlib_is_valid(g_highlight_scale);
    if (highlight_available) {
        patchlib_field_get_value(g_cursor_highlight, NULL, &old_hover);
        patchlib_field_get_value(g_select_highlight, NULL, &old_selected);
        patchlib_field_get_value(g_highlight_scale, NULL, &old_scale);
        patchlib_field_set_value(g_cursor_highlight, NULL, &hover);
        patchlib_field_set_value(g_select_highlight, NULL, &selected);
        patchlib_field_set_value(g_highlight_scale, NULL, &highlight_scale);
    }
    draw(sprite_batch, slot->items, draw_context, index, position,
         (xna_color_t) {0, 0, 0, 0}, NULL);
    if (highlight_available) {
        patchlib_field_set_value(g_cursor_highlight, NULL, &old_hover);
        patchlib_field_set_value(g_select_highlight, NULL, &old_selected);
        patchlib_field_set_value(g_highlight_scale, NULL, &old_scale);
    }
    return true;
#else
    return patchlib_method_invoke_args(g_draw, PATCH_NULL, PATCH_NULL, draw_args);
#endif
}
