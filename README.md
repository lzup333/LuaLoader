
> [!TIP]
> **Language Notice / 语言说明**
>
> 为了提高沟通效率，本项目仅接受**英文**或**中文**交流。若您使用其他语言，请先使用翻译工具，感谢理解。
>
> To improve communication efficiency, this project only accepts **English** or **Chinese**. If you use another language, please use a translation tool first. Thanks for understanding.

# LuaLoader

**用 Lua 写 Terraria Mod，不编译，一份脚本全平台通用。**

LuaLoader 是 TEFKernel 的一个 ModLoader：内核负责注入和底层 hook，LuaLoader 把内核的
patchlib 能力封装成一张 `mod` 表交给脚本。

- 📖 完整 API 参考：[`doc/api/README.md`](doc/api/README.md)
- 🎨 图形界面：[`doc/gui.md`](doc/gui.md)

## 版本号规则

LuaLoader 使用 `主.次.修.补` 四段版本号：

| 段位 | 含义 |
|---|---|
| 第一位 | 重大兼容性更新 |
| 第二位 | 普通功能性更新 |
| 第三位 | 一般 bug 修复 |
| 第四位 | 轻微故障 / 轻微修复 / 适配升级 |

> 当前版本：**3.2.3.0**

> 💡 **写内容型 Mod 推荐配合 [LuaModQuickAPI](https://github.com/lzup333/LuaModQuickAPI) 使用。**
> 它在 LuaLoader 的 `mod.patch` / `mod.item` / `mod.projectile` / `mod.buff` / `mod.npc` 之上，
> 提供字段代理、注册简写、AI/位移辅助和五章内容开发指南（合成 / 物品 / 弹幕 / Buff / NPC），
> 能省掉大量 `get_type → get_field → 判空` 样板。纯 Lua，不用重新编译 LuaLoader。

## 快速开始

一个 Mod 就是一个目录：

```
my_mod/
├── Info.json
├── Manifest.json
├── luamod.json
└── Resources/
    └── lib/
        └── main.lua
```

`main.lua`：

```lua
mod.meta = { pkg_id = "lzup.lua.hello", version = "1.0.0" }

function setup()
    mod.info("hello from " .. mod.id)
end

todo_list = { "setup" }   -- 启动时按顺序执行这些函数
```

加载器只跑入口脚本；其它 `.lua` 用 `require("文件名")` 按需加载（`package.path` 已含 Mod 目录）。

`Info.json` / `luamod.json` / `Manifest.json` 三个清单文件的完整模板和字段说明见
[`doc/api/getting-started.md` 的「最小 Mod」](doc/api/getting-started.md#最小-mod)。

## 能力一览

| 能力 | 入口 | 说明 |
|---|---|---|
| 日志 | `mod.info/warn/error/...` | 输出到内核日志 |
| 文件 | `mod.read_file/write_file/file_exists` | 限 `mod.private_dir` 内 |
| 图形界面 | `mod.on_gui` + `mod.gui.*` | 定义 `on_gui` 即得一个可拖动窗口 |
| 反射 | `mod.patch.*` | 类型/字段/方法/数组/钩子，全部内核能力 |
| 自定义物品 | `mod.item.register{...}` | 贴图 + 本地化 + 合成表 |
| 自定义弹幕 | `mod.projectile.register{...}` | 贴图 + AI + 帧图 |
| 自定义 Buff | `mod.buff.register{...}` | 图标 + 本地化 + 每帧回调 |
| 原生按键 | `mod.controls.register{...}` | PC 注入游戏按键菜单；Android 原生触摸按钮 |
| 联机同步 | `mod.net.*` | 服务端权威 RPC |

用法都在 [`doc/api/README.md`](doc/api/README.md)，一个完整示例（每帧补满魔力）：

```lua
-- LuaLoader 示范 Mod：魔力锁定（ManaLock 精简版）
-- 每帧在原版逻辑执行完后，把玩家当前魔力补满。

mod.meta = { pkg_id = "lzup.lua.manalock", version = "1.0.0" }

local stat_mana
local stat_mana_max

function lock_mana(instance)
    -- 显式指定 int32，不依赖内核的字段类型查询（Android 上更稳）
    local max = mod.patch.get_field_value(stat_mana_max, instance, "int32")
    mod.patch.set_field_value(stat_mana, instance, max, "int32")
end

function setup()
    local player = mod.patch.get_type("Terraria", "Player")
    stat_mana = mod.patch.get_field(player, "statMana")
    stat_mana_max = mod.patch.get_field(player, "statManaMax")

    -- postfix：等 ResetEffects（每帧）执行完再锁满，否则会被原版覆盖
    mod.patch.install_hook(mod.patch.get_method(player, "ResetEffects", 0), { postfix = lock_mana })
end

todo_list = { "setup" }
```

## 平台与构建

支持 **Android arm64 / arm、Linux x64 / x86、Windows x64 / x86**。Lua 与 spdlog 已内置。

```bash
# 本地
cmake --preset linux-x86_64-release
cmake --build --preset linux-x86_64-release

# 一次性构建 + 打安装包（需 NDK 与内核库）
export ANDROID_NDK_HOME=~/Android/Sdk/ndk/28.0.13004108
export TEFKERNEL_LIB=./libtefkernel.linux.x86_64.so
./build.sh -r --package
```

> 默认要求选中的平台全部构建成功；任一平台失败或产物缺失会**中止打包**并返回非 0。
> 确实需要生成“缺失平台留空占位”的包时，再加 `--allow-partial`。

## 需要原生代码？

LuaLoader 不提供原生 C/C++ 模块（不再注入 `cpath`、不再分发 SDK）。需要原生能力请直接写 **KernelLoaderMod**。

## 安全提示

LuaLoader 开放了完整 Lua 标准库——Mod 脚本可以读写文件、执行命令。
**只安装信任来源的 Mod**；装前建议打开压缩包看一眼 `.lua` 脚本。

## 许可证

LuaLoader 本体 **AGPL-3.0-or-later**（[`LICENSE`](LICENSE)）。第三方组件见 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。
