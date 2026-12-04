# Mod 规范（schema 2）

> [← API 索引](README.md)

LuaLoader 4 使用严格的 Mod 规范。入口是普通 Lua 模块：它必须返回生命周期表，
不再使用 `todo_list`、`mod.meta` 或向全局 `mod` 表写入回调。

## 最小目录

```text
my_mod/
├── Info.json
├── Manifest.json
├── luamod.json
└── Resources/
    └── lib/
        └── main.lua
```

`Resources/lib/main.lua`：

```lua
local lifecycle = {}

function lifecycle.init(ctx)
    -- ctx 与全局 mod 指向同一张 API 表。
    ctx.info("hello from " .. ctx.id)
end

function lifecycle.on_save(ctx)
    -- 存储格式和位置由 Mod 自己决定。
    ctx.write_file("last-save.txt", os.date("!%Y-%m-%dT%H:%M:%SZ"))
end

return lifecycle
```

也可以采用更紧凑的声明式写法：

```lua
return {
    init = function(ctx)
        ctx.info("hello")
    end,
}
```

入口脚本顶层应只加载模块、声明局部函数并构造返回表。物品注册、Hook 安装等有副作用的操作
统一放进 `init`，这样加载失败时不会留下半初始化状态。

## luamod.json

```json
{
  "schema_version": 2,
  "entry": "main.lua",
  "api_version": 2,
  "version": {
    "name": "1.0.0",
    "code": 1
  },
  "multiplayer": {
    "safe": true
  }
}
```

| 字段 | 说明 |
|---|---|
| `schema_version` | 清单格式版本，固定为 `2` |
| `entry` | 相对 `Resources/lib/` 的 `.lua` 入口；用 `/` 分隔，禁止绝对路径和 `..` |
| `api_version` | LuaLoader API 版本，固定为 `2` |
| `version.name` | 展示及联机协商使用的版本字符串 |
| `version.code` | 正整数版本代码，每次发布必须递增 |
| `multiplayer.safe` | 是否允许进入联机兼容检查 |

清单采用严格校验：缺少字段、类型错误、未知字段、旧版扁平字段都会使 Mod 拒绝加载。
这借鉴了 QuickAPI“解析可以返回 nil、执行错误必须清楚失败”的原则，避免拼错字段后静默使用默认值。

Mod ID 不在这里重复声明。`Info.json.pkgId` 经 TEFKernel 解析后是唯一身份来源，运行时通过
`mod.id` 获取。Lua 脚本不能再用 `mod.meta` 覆盖身份或版本。

## 生命周期

入口返回表支持下列可选字段，未知字段会被拒绝，存在的字段必须是函数。LuaLoader
不提供退出回调，运行时资源由加载器统一回收：

| 回调 | 调用时机 |
|---|---|
| `init(mod)` | Mod 成功加载后初始化；注册内容和安装 Hook 应放在这里 |
| `on_save(mod)` | 原版玩家文件保存完成后；Mod 可自行写私有数据、刷新缓存或记录日志 |
| `on_load(mod)` | 激活本地角色时读取角色伴生存档 |
| `on_world_load(mod)` | 本地世界加载成功后读取世界伴生存档 |
| `on_world_save(mod)` | 本地世界写档方法返回后保存世界伴生数据 |
| `on_world_exit(mod)` | 退出本地世界或离服后，在主线程清理运行状态 |
| `on_server_join(mod, server_character)` | 联机客户端进入世界后，在主线程调用。第二个参数表示是否使用服务端角色 |
| `on_server_leave(mod)` | 主动离服保存完成或断线清理结束后，在主线程调用，随后调用 `on_world_exit` |
| `on_gui(mod)` | GUI 帧内调用；未定义则不给 Mod 创建默认窗口 |

读写伴生存档请看 [角色和世界伴生存档](mod.md#角色和世界伴生存档)。

`mod` 仍是全局 API 表，同时也作为参数传给回调。库代码可以沿用全局 `mod`，入口回调则推荐使用
参数名 `ctx`，依赖更清楚，也方便单独测试：

```lua
return {
    init = function(ctx)
        ctx.item.register {
            name = "example_item",
            damage = 12,
            useTime = 20,
            useStyle = 1,
            maxStack = 1,
            language = { zh = { name = "示例物品" } },
        }
        ctx.info("registered example_item")
    end,
}
```

平台差异不再通过 `todo_list_android_arm64` 等魔法全局名称表达，直接判断明确的运行时属性：

```lua
local lifecycle = {}

function lifecycle.init(ctx)
    if ctx.platform == "android" and ctx.arch == "arm64" then
        require("platform.android_arm64").init(ctx)
    end
end

return lifecycle
```

## Info.json

`Info.json` 属于 TEFManager 的安装与展示协议。`pkgId` 是唯一 Mod ID；`version` 与 `versionCode`
应和 `luamod.json.version` 保持一致。LuaLoader 不再允许第三处脚本元数据覆盖它们。

```json
{
  "pkgId": "lzup.lua.hello",
  "name": "你好世界",
  "author": "你的名字",
  "version": "1.0.0",
  "versionCode": 1,
  "brieflyDescribe": "最小 LuaLoader Mod",
  "description": "演示 schema 2 生命周期。",
  "features": [],
  "sizeCategory": "TINY",
  "targetGameVersion": "1.4.6",
  "minGameVersion": "1.4.5.8",
  "maxGameVersion": "1.4.6",
  "support": {
    "android": { "arm64": true, "arm": true, "x64": false, "x86": false },
    "windows": { "arm64": false, "arm": false, "x64": true, "x86": true },
    "linux": { "arm64": false, "arm": false, "x64": true, "x86": true }
  },
  "dependence": [],
  "conflicts": []
}
```

## Manifest.json

`Manifest.json` 属于 TEFKernel 包协议，负责把该包交给 LuaLoader：

```json
{
  "type": "Mod",
  "file": "luamod.json",
  "parentLoader": "lzup333.lualoader",
  "resources": "Resources",
  "modloader": { "type": "null" },
  "plugins": { "type": "null" },
  "tefkernel": { "minVersion": "1.1.1" }
}
```

## 从 schema 1 迁移

```lua
-- 旧写法（不再支持）
mod.meta = { pkg_id = "lzup.lua.example", version = "1.0.0" }
function setup() end
todo_list = { "setup" }
function mod.cleanup() end
```

改为：

```lua
local lifecycle = {}
function lifecycle.init(ctx) end
-- 只有确实需要随玩家存档执行的逻辑才定义 on_save：
function lifecycle.on_save(ctx) end
return lifecycle
```

旧 `cleanup` 不需要迁移：资源由加载器统一回收。若旧回调承担了数据持久化，可把其中真正的
保存逻辑移到 `on_save`。同时把 `luamod.json` 换成上面的 schema 2 嵌套结构；旧格式不会被
猜测或自动迁移。

## 发布前校验

仓库提供无第三方依赖的校验器，会同时检查 schema、入口文件、包关系以及两份版本号是否一致：

```bash
python3 tools/validate_lua_mod.py /path/to/my_mod
```
