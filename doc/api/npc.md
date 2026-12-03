# `mod.npc`：自定义 NPC

> [← API 索引](README.md)

```lua
mod.npc.register{
    name    = "lua_slime",
    texture = "slime.png",
    frames  = 1,                     -- 竖向帧数，写入 Main.npcFrameCount
    width = 32, height = 32,
    lifeMax = 200, life = 200,
    damage = 10, defense = 0,
    friendly = true,
    aiStyle = 0,
    noTileCollide = true,
    knockBackResist = 0.5,
    boss = false,                    -- true：Boss 血条 + 小地图图标
    vanilla_ai = false,              -- true：原版 AI 先跑，再调 ai
    ai = function(npc) end,          -- 定义后跳过原版 NPC.AI()，位移/重力自己做
    loot = {                         -- 死亡时自动掉落（支持原版 id / 本 Mod 自定义物品名）
        { id = 23, count = 3 },
        { item = "my_slime_gel", min = 1, max = 3, chance = 0.5 },
    },
    language = {                     -- 名称与图鉴简介（也支持 zh = "我的史莱姆" 简写）
        en = { name = "Lua Slime", bestiary = "A gel cube from Lua." },
        zh = { name = "Lua 史莱姆", bestiary = "一只来自 Lua 的凝胶方块。" },
    },
    on_death = function(npc) end,    -- 死亡回调（别名 on_kill），先于 loot 执行
    spawn = {                        -- 省略则不参与自然生成
        weight = 1,                  -- 相对权重；0 禁止自然生成
        time = "day",               -- "day" / "night"，或两者的数组；省略不限
        depth = "surface",          -- surface / underground / cavern / underworld
        biomes = { "forest" },      -- 群系列表，满足任意一项；省略不限
        can_spawn = function(player) return true end, -- 可选附加条件
    },
}

-- 取运行时 ID（已分配时返回 >= 697）
local rid = mod.npc.runtime_id("lua_slime")

-- 生成（世界坐标），返回 Main.npc 下标
local index = mod.npc.spawn("lua_slime", x, y)

-- 手动掉落（世界坐标），返回 Main.item 下标；失败返回 nil
local drop = mod.npc.drop_item(23, x, y, 3)
```

- 自定义 ID 从 `NPCID.Count`（697）之后分配，不占用原版 ID；
- 内核会扩容 `TextureAssets.Npc`、`Main.npcFrameCount`、`NPCID.Sets.*`、`Player.npcTypeNoAggro`、`Lang._npcNameCache` 等按 type 索引的表；
- `language` 会同时注入 `Lang.GetNPCName` 与怪物图鉴简介（`bestiary` / `flavor` / `description` 字段）；
- `loot` 在 NPC 死亡时按尸体中心掉落，支持 `id`/`item`/`name`、`count`/`stack`/`min`/`max`、`chance`（`0..1`）或 `chance_numerator`/`chance_denominator`；`on_death`（`on_kill`）先执行；
- `boss = true` 时内核会自动补 `NPCID.Sets.BossHeadTextures`，Boss 血条与小地图图标随即可用。
- `Terraria.NPC` 的实例字段直接写在注册表顶层；未知字段或值类型不符会让注册立即失败。
- 自然生成只在单人或服务端执行；`spawn.weight` 是进入自定义生成池的相对权重，不是每次刷怪检查的概率。原版全局刷怪速度、数量上限、环境快照和生成位置检查仍由 Terraria 管理。
- `spawn.biomes` 支持 `forest`、`desert`、`snow`、`jungle`、`ocean`、`mushroom`、`hallow`、`corruption`、`crimson`、`meteor`、`dungeon`；多个深度或时间可用数组。`can_spawn` 返回 `false` 可临时排除该 NPC。
