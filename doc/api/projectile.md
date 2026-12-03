# `mod.projectile`：自定义弹幕

> [← API 索引](README.md)

```lua
mod.projectile.register{
    name    = "lua_orb",          -- 必填，同 Mod 内唯一
    texture = "orb.png",
    frames  = 0,                  -- 竖向帧图帧数；0 = 单帧整图
    no_ai     = false,            -- true：不接管 AI，沿用 aiStyle
    vanilla_ai= false,            -- true：原版 AI 先跑，再调 ai
    width = 16, height = 16, damage = 18, timeLeft = 300,
    friendly = true, aiStyle = 0,
    ai = function(p) end,         -- 写了 ai 默认跳过原版 AI

    on_hit_npc      = function(p, npc, damage, dir, crit) end,          -- 命中 NPC
    on_hit_player   = function(p, player, damage, dir, pvp, crit) end,  -- 命中玩家
    on_tile_collide = function(p, old_vx, old_vy) end,                  -- 撞到实心块
    on_kill         = function(p) end,                                  -- 销毁
}
```

`Terraria.Projectile` 的实例字段直接写在注册表顶层；未知字段或值类型不符会让注册立即失败。

事件回调（都是可选的）：

| 键 | 触发点 | 说明 |
|---|---|---|
| `on_hit_npc` / `hit_npc` | `Projectile.Damage()` 内 `NPC.StrikeNPC` 之后 | 穿透/多段命中按 NPC 逐个回调 |
| `on_hit_player` / `hit_player` | `Damage()` 内 `Player.Hurt` 之后 | PvP 与敌弹打玩家都触发，带 `pvp` |
| `on_tile_collide` / `tile_collide` | `Projectile.HandleMovement()` 检测到速度被地形修正 | 想反弹就自己写回 `velocity`；回调里 `Kill()` 则本帧不再结算伤害 |
| `on_kill` / `kill` | `Projectile.Kill()` | 命中、超时、手动 Kill 都会触发 |

> 命中回调**不需要**自己调 `Damage()`：`Projectile.Update()` 每帧都会结算，
> 自定义 AI 只是替换了原版 `AI()`，不影响伤害流程。

AI 模式：

| 模式 | 执行顺序 |
|---|---|
| 默认（`ai`） | 只调 `ai`，跳过原版 `Projectile.AI()` |
| `vanilla_ai = true` | 原版 AI 先跑，再调 `ai` |
| `no_ai = true` | 只跑原版 AI，不调 `ai` |

> ⚠️ **写了 `ai` 就要自己算位移**：原版 `Projectile.Update()` 只在 `AI()` 里做 `position += velocity`。
> 只改 `velocity` 不写 `position`，弹幕会停原地。`timeLeft` / 命中判定仍由原版负责。

`mod.projectile.runtime_id(name)` 取实时 ID。卸载 Mod 自动注销。
