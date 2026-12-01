# `mod.controls`：原生按键绑定

> [← API 索引](README.md)

同一个接口在两端映射到不同实现：

- **PC（Windows / Linux）**：注册进游戏原生「设置 -> 控制」菜单，玩家可直接改键。
- **Android（PE）**：注册原生触摸按钮（需要 `icon` / `show_label`）。

```lua
local ok, err = mod.controls.available()

mod.controls.register {
    id = "chat_test",             -- 1-64 个 ASCII 字母/数字/_.-，Mod 内唯一
    name = "按键测试（F6）",       -- PC：菜单显示名 + 唯一 trigger；Android：按钮文字
    key = "F6",                   -- PC 默认键（可省略 = 未绑定）；Android 忽略
    on_press = function(id) end,  -- 可选，按下时回调
    on_release = function(id) end,-- 可选，松开时回调
    enabled = true,               -- 可选，默认 true
}

if mod.controls.down("chat_test") then end      -- 是否按住
if mod.controls.pressed("chat_test") then end   -- 本帧刚按下
if mod.controls.released("chat_test") then end  -- 本帧刚松开

mod.controls.set_enabled("chat_test", false)
mod.controls.set_visible("chat_test", true)     -- PC 为兼容空操作
mod.controls.unregister("chat_test")
```

| 字段 / 方法 | PC | Android |
|---|---|---|
| `id` | Mod 内唯一标识 | 同左 |
| `name` | **全局唯一** trigger + 菜单显示名 | 按钮文字 |
| `key` / `default_key` | 默认键名，如 `"F6"`、`"K"`、`"LeftShift"` | 忽略 |
| `on_press` / `on_release` | `Main.Update` 后置回调，参数为 `id` | 按钮按下 / 松开 |
| `down/pressed/released` | 读取游戏 `PlayerInput.Triggers` | 读取按钮状态 |
| `set_enabled` | 禁用后不触发回调 | 同左 |
| `set_visible` | 空操作 | 显示 / 隐藏按钮 |
| `icon` / `show_label` | 忽略 | PNG 图标（放 `Image/` 下，旧路径仍兼容）/ 是否显示文字 |

注意事项：

- Android 图标路径：`icon` 写相对路径（如 `icon = "attack.png"`），统一放 `Image/` 下；查找顺序为
  `<private>/lib/Image/` → `<private>/lib/` → `<private>/Image/` → `<private>/Resources/Image/` → `<private>/`。
  也就是**新 Mod 请把 PNG 放进 `Image/`，老 Mod 原来放的位置（Mod 根目录等）不用改动也能继续用**。
  绝对路径和 `..` 一律拒绝，解析后还会校验最终文件仍在 Mod 目录内。
- Android 的 `on_press` / `on_release` 由加载器在 `Main.Update` 之后每帧轮询派发（内核只维护状态），
  回调参数是按钮 `id`；回调会**消费**同一帧的按下/松开状态，所以同一个按钮不要既注册回调又用
  `pressed()` / `released()` 轮询（二选一）。`enabled = false` 时注册后即禁用，回调也不会触发。
- PC 端 `name` 会写入 `PlayerInput.KnownTriggers` 和 `KeyStatus`，必须全局唯一；建议带 Mod 名前缀。
- 改键后 Mod 不需要重新注册：`on_press` / `down` 读取的是游戏当前绑定。
- PC 端改键会自动持久化到 `<tefkernel_working_dir>/tefkernel.keybinds.tef`，下次启动恢复。
- 聊天输入或 GUI 文本框激活时，PC 端会自动抑制回调，避免打字误触。
- 回调在游戏主线程执行；不要在回调里做阻塞操作。
- 需要桌面内核包含 `keybind_manager`（`terraria_keybind_manager_*` 符号）。
