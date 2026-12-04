#ifndef LUALOADER_GUI_ITEM_SLOT_H
#define LUALOADER_GUI_ITEM_SLOT_H

#include "patchlib/type.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct terraria_item_slot_t terraria_item_slot_t;
terraria_item_slot_t *terraria_item_slot_create(int context);
void terraria_item_slot_destroy(terraria_item_slot_t *slot);
bool terraria_item_slot_set_item(terraria_item_slot_t *slot, int type, int stack, int prefix);
bool terraria_item_slot_get_item(const terraria_item_slot_t *slot, int *type, int *stack, int *prefix);
void terraria_item_slot_clear(terraria_item_slot_t *slot);
float terraria_item_slot_size(void);
#if defined(__ANDROID__)
bool terraria_item_slot_drop(terraria_item_slot_t *slot);
bool terraria_item_slot_draw_pe(terraria_item_slot_t *slot, patch_handle_t batch,
                               float x, float y, bool interact, bool hover, bool selected);
#endif
bool terraria_item_slot_draw(terraria_item_slot_t *slot, patch_handle_t sprite_batch,
                             float x, float y, bool allow_interact);

#ifdef __cplusplus
}
#endif

#endif
