# `mod.buff`：自定义 Buff

> [← API 索引](README.md)

注册表只接受本页列出的顶层属性；未知属性会让注册立即失败。

```lua
mod.buff.register{
    name       = "lua_regen",      -- 必填，同 Mod 内唯一
    texture    = "buff.png",       -- 图标 PNG；不放用内核占位图
    debuff     = false,            -- 减益：图标红框、优先被顶掉
    no_time    = false,            -- 不显示剩余时间
    pvp        = false,            -- 仅 PvP 生效
    light_pet  = false,            -- 光源宠物（同类互斥）
    vanity_pet = false,            -- 观赏宠物（同类互斥）
    apply  = function(player, time) end,        -- 被挂上时
    update = function(player, buff_index) end,  -- 每帧，Buff 激活时；buff_index 是 player.buffType[] 槽位
    language = { en = { name = "Lua Regen", description = "+5 life/s" },
                 zh = { name = "Lua 再生", description = "每秒回复 5 点生命" } },
}
```

- **原生 Buff 架构**：自定义 ID 会写进 `Player.buffType` / `buffTime`，由原版 `AddBuff` / `UpdateBuffs`
  和原生 Buff 栏负责计时、绘制、悬停与联机；内核负责扩容按 buff id 索引的原版表。
- **效果要自己在 `update` 里做**：原版 Buff 的效果写死在 `Player.UpdateBuffs` 里，自定义 Buff 原版不知道；
  `update` 每帧回调一次，`buff_index` 就是 `player.buffType[]` 的槽位下标。
- `apply` 在 AddBuff **成功**后调用（目标免疫 / PvP 转发 / 时长为 0 都不会触发）；
  同一 Buff 重复挂会刷新时长并再次调用。
- 名称与说明走 `language`；缺省时显示本地化键名。语言切换后内核会自动刷新已注册的文本。

## ⚠️ 注册返回值与 ID 分配时机（最容易踩的坑）

`mod.buff.register` **返回的不是最终 ID**，而是“登记号”：

- **mod 加载阶段**调 `register` 时，内核只收集注册请求，还没有分配 ID，返回值是 **`-1`**；
- 所有 mod 注册完、内核初始化时，按 `(modloader/mod/name)` 排序后统一分配 `401, 402, …`，
  保证不同机器/服务端加载顺序不同也拿到**同一个 ID**；
- 因此**不要在注册阶段把返回值存起来当 ID 用**，也不要在加载阶段调 `add/time/remove`。

正确做法：**使用时按名字实时查 ID**

```lua
local function buff_id(name)
    local id = mod.buff.runtime_id(name)   -- 游戏内调用，返回已分配的 401+
    return (type(id) == "number" and id >= 0) and id or nil
end

function apply_buff(player, name, seconds)
    local id = buff_id(name)
    if not id then return false end
    local left = mod.buff.add(id, player, seconds * 60)   -- 单位：帧
    return type(left) == "number" and left >= 0
end
```

- `mod.buff.add(id, player, frames)` 返回施加后的**剩余帧数**，失败返回 `-1`（列表满 / ID 无效）；
- `mod.buff.time(id, player)` 查剩余帧数，`mod.buff.remove(id, player)` 立即移除；
- `frames` 单位是帧（60 帧 = 1 秒）；已存在时**取较长者**，不会把已有时间改短。

## 谁在管理什么

| 部分 | 归属 |
| --- | --- |
| 自定义 ID 分配、按 `(modloader/mod/name)` 排序 | 内核 |
| 写入 `Player.buffType` / `buffTime`、计时、到期移除 | **原版** `Player.AddBuff` / `UpdateBuffs` |
| 图标、倒计时、悬停提示、双击/右键取消、联机同步 | **原版** Buff 栏与网络流程 |
| 按 buff id 索引的原版数组扩容（`BuffID.Sets.*`、`TextureAssets.Buff`、`Lang` 缓存、`buffImmune` 等） | 内核 |
| 图标贴图加载与写入 `TextureAssets.Buff` | 内核（贴图由 Lua 的 `texture` 提供） |
| 名字与说明文本 | Lua 提供（`language`），内核写入 `Lang` 缓存 |
| 伴生存档 | 内核（`<角色>.plr.tef`） |
| Buff 的**实际效果**（加属性、扣血、召唤等） | Lua 的 `apply` / `update` 回调 |

原版 Buff 的效果写死在 `Player.UpdateBuffs` 里，自定义 Buff 原版不认识，所以效果必须自己在 `update` 里实现；
- **存档**：自定义 Buff 不写进原版 `.plr`（避免卸载 Mod 后残留 401+ ID 越界），
  由内核的伴生文件 `<角色>.plr.tef` 按 `(modloader/mod/name)` 存读，
  换 ID、增删其它 Mod 都不受影响；卸载本 Mod 则该 Buff 直接丢弃。
- **联机**：自定义 ID 走原版 `Player.AddBuff` 同步；服务端也要装同一个 Mod，
  否则服务端不认识该 ID。
- 卸载 Mod 自动注销。
