# `mod.tile`：自定义图格

> [← API 索引](README.md)

注册表只接受本页列出的顶层属性；未知属性会让注册立即失败。

```lua
local tid = mod.tile.register{
    name           = "purple_ore",    -- 必填，同 Mod 内唯一
    texture        = "purple_ore.png",-- PNG 贴图（按 Terraria 图格图集排列）
    object_style   = "none",          -- 可选预设："none" | "torch" | "platform" | "chair" | "workbench" |
                                      -- "table" | "sapling" | "banner" | "closed_door" | "1x1" | "1x2" |
                                      -- "2x1" | "2x2" | "3x2" | "3x3" | "3x3_wall"
    solid          = true,            -- 实心碰撞（"platform" / "closed_door" 默认 true，其余多格预设默认 false）
    solid_top      = false,           -- 仅顶部可站立（"platform" 默认 true）
    block_light    = true,            -- 遮挡光照（默认同实心方块的 solid；"closed_door" 默认 true）
    frame_important= false,           -- 按帧图摆放（object_style != "none" 时默认 true）
    merge_dirt     = false,           -- 与泥土融合
    min_pick       = 35,              -- 最低镐力要求
    mine_resist    = 1.5,             -- 挖掘耐久系数（默认 1.0）
    cut            = false,           -- 可被挥砍破坏
    no_fail        = false,           -- 一击即碎
    no_attach      = false,
    table          = false,
    lava_death     = false,
    water_death    = false,
    shine          = 1150,            -- 闪光频率（> 0 时启用 tileShine/tileShine2）
    spelunker      = true,            -- 洞穴探险高亮
    bouncy         = false,
    blend_all      = false,
    lava_immune_object = false,
    dust_type      = 14,              -- 挖掘粒子类型（省略则沿用默认）
    hit_sound      = { type = 21, style = 1 }, -- 敲击音效
    drop           = "purple_ore_item", -- false 禁掉落 | 物品 id | 本 Mod 物品名 | { item=..., count=... }
    drop_stack     = 1,
    on_drop        = function(x, y) return "purple_ore_item", 1 end, -- 可选动态掉落覆盖
    merge_with     = { 1, "another_tile" }, -- 双向图格融合（原版 ID 或本 Mod 图格名）
    adj_tiles      = { 18 },          -- 等价合成站列表（如 18 = 工作台，支持自定义图格名）
    light          = { r = 0.65, g = 0.25, b = 0.85 }, -- 静态自发光 RGB (0..1)
    map_color      = { r = 170, g = 65, b = 225 },     -- 小地图颜色 RGB (0..255)
    language       = { en = "Purple Ore", zh = "紫色矿石" }, -- 小地图图例名称
}

-- 取运行时 TileID（支持查本 Mod 或其它 Mod）
local id = mod.tile.runtime_id("purple_ore")
local other = mod.tile.runtime_id("other.mod.pkg", "tile_name")

-- 运行时修改双向图格融合
mod.tile.set_merge("purple_ore", 1, true)
```

- 自定义 TileID 从原版 `TileID.Count` 之后分配；掉落物 `drop` 省略时，内核会自动关联 `createTile == runtime_id` 的自定义物品；
- **渲染线程约束**：游戏光照计算可能运行在渲染工作线程上，为确保线程安全，`light` 只支持静态 `{ r, g, b }` 常量；
- **`on_drop(x, y)`**：返回 `false` 表示阻止本次掉落；返回 `item_id_or_name[, stack]` 表示覆盖静态掉落；返回 `nil` 则回落到 `drop` 配置。
