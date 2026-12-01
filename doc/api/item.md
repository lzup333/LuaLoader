# `mod.item`：自定义物品

> [← API 索引](README.md)

在 `mod.init` 阶段注册：

```lua
mod.item.register{
    name    = "test_sword",        -- 必填，同 Mod 内唯一
    texture = "sword.png",         -- PNG；不放用内核占位贴图
    tooltip = true,                -- 显示简介
    sacrifice = 1,                 -- 研究所需数量；0 不可研究
    defaults = { damage = 25, useTime = 20, useStyle = 1, autoReuse = true,
                 melee = true, rare = 2, maxStack = 1 },
    can_use = function(player, item, ignore_cursed) return true end,
    use_sound = "Item1",           -- Item.UseSound = SoundID.Item1；写 SoundID 字段名
    language = { en = { name = "Test Sword", tooltip = "..." },
                 zh = { name = "测试之剑", tooltip = "..." } },
    recipe  = { result = 1, materials = { { id = 9, count = 10 } }, station = 18 },

    animation = { ticks = 8, frames = 9 },   -- 竖向帧图；texture 高度须被 frames 整除
}
```

> **1.4.6 注意**：`Item.width` / `Item.height` 已被原版移除；写进 `defaults` 会被忽略并打印警告。
> `Projectile` / `NPC` / `TileObjectData` 的 width/height 不受影响。

- `defaults` 字段名与 `Terraria.Item` 一致；值类型不符会打日志忽略。函数形式 `function(item) end`（非托管句柄）。
- **只写 `use` 回调不会让物品自动可用**：必须同时给合法的 `useStyle` / `useTime` / `useAnimation`（建议再加 `autoReuse`）；否则游戏不会进入使用流程，`use` 永远不触发。消耗品再加 `consumable = true`。
- `use_sound`：写 `Terraria.ID.SoundID` 的字段名（如 `"Item1"` / `"Item2"`），内核会写入 `Item.UseSound`；不写则沿用原版默认。
- 语言键：`en/de/it/fr/es/ru/zh/pt/pl/ja/ko/zh-tw`。
- PNG 放 `Resources/Image/` 或 `Resources/lib/Image/`；解码为 RGBA32（Android 自动 Y 翻转,因为不翻转贴图就是反的！翻转是修正处理）。
- `mod.item.runtime_id(name)` 取内核分配的 ID（注册阶段通常为 -1）。
