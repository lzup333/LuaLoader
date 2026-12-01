# `mod.recipe`：添加任意配方

> [← API 索引](README.md)

不限于自定义物品，**原版物品**也可以加配方：

```lua
mod.recipe.add{
    result    = 8,                              -- 产物 id，或 { id = 8, count = 3 }
    materials = { { id = 9, count = 1 },        -- 材料：{ id, count }；9 = 木材
                  { id = 23, count = 1 } },     -- 23 = 凝胶
    station   = -1,                             -- 合成站方块 id；-1 = 无
}

```

- 可以在 `setup()` 里调用；配方会在**下一次游戏重建配方表**（进世界/加入服务器/换语言）时生效。
- 卸载 Mod 时自动清理它注册的配方，不需要手动删除。
- 一条配方只写一个产物；要多个产物就调多次 `add`。
- `materials` 至少一项；材料数量上限与游戏一致（通常 15 种）。
