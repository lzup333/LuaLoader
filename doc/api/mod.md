# `mod` 表

> [← API 索引](README.md)

| 字段 | 说明 |
|---|---|
| `mod.id` | Mod 唯一 id |
| `mod.version` | 版本字符串 |
| `mod.platform` / `mod.arch` | `android/linux/windows/...`、`arm64/arm/x64/x86` |
| `mod.mod_dir` | 入口脚本所在目录（`require` 搜索根） |
| `mod.private_dir` | 私有数据目录，文件 API 的根 |

`mod` 是加载器注入的全局 API 表，也是生命周期函数收到的唯一参数。Mod 身份来自
`Info.json.pkgId` / TEFKernel 清单，脚本不能覆盖；`mod.meta` 已移除。

生命周期由入口脚本返回。除 `init`、`on_gui` 外，可以定义下面的存档回调。

## 角色和世界伴生存档

本地角色 `Alice.plr` 对应 `Alice.plr.tef.ll`，本地世界 `Forest.wld` 对应 `Forest.wld.tef.ll`。文件与原版存档同目录，以带版本头的 CBOR 二进制保存。每个 Mod 通过自己的 ID 读写独立条目。

| 回调 | 对应文件 | 调用时机 |
|---|---|---|
| `on_load(ctx)` | `.plr.tef.ll` | 原版激活角色时 |
| `on_save(ctx)` | `.plr.tef.ll` | 原版角色写档方法返回后 |
| `on_world_load(ctx)` | `.wld.tef.ll` | 原版世界加载成功后 |
| `on_world_save(ctx)` | `.wld.tef.ll` | 原版世界写档方法返回后 |
| `on_world_exit(ctx)` | — | 本地世界退出或联机离服后，在主线程调用 |
| `on_server_join(ctx, server_character)` | — | 客户端进入服务器世界后，在主线程调用一次。第二个参数表示服务器是否管理角色数据 |
| `on_server_leave(ctx)` | — | 主动离服保存完成或断线清理结束后，在主线程调用一次，随后调用 `on_world_exit` |

`on_world_exit` 适合清空面板、临时缓存或旧世界的引用。普通保存和自动存档不会触发它。入服、离服和退出世界回调均不打开伴生存档。访客的本地角色数据仍在 `on_load` 和 `on_save` 中读写 `.plr.tef.ll`。远程世界使用入服和离服回调，本地世界伴生存档仍由 `on_world_load` 和 `on_world_save` 管理。

```lua
local visits = 0

return {
    on_world_load = function(ctx)
        local data, version = ctx.save.read()
        visits = version == 1 and (data.visits or 0) or 0
        visits = visits + 1
    end,
    on_world_save = function(ctx)
        local ok, err = ctx.save.write({ visits = visits }, 1)
        if not ok then ctx.error(err) end
    end,
}
```

`ctx.save.read()` 返回上一次写入的数据副本和 Mod 数据版本，没有条目时返回 `nil, nil`。`ctx.save.write(data, version=1)` 只能在保存回调中调用，成功时返回 `true`，失败时返回 `nil, err`。它会替换当前 Mod 的整份数据，支持布尔值、有限数字、字符串、连续数组及字符串键的表。最多嵌套 32 层，单 Mod 的数据预算为 1 MiB。

保存回调报错时保留该 Mod 的旧数据。暂时卸载的 Mod 条目也会保留。伴生文件损坏时会记录错误并保留原文件。云存档不写伴生文件，原有 `on_save` 回调仍会运行。移动或备份本地存档时，请将对应的伴生文件一起带上。

## 日志

```lua
mod.log("info", "x =", 42)   -- level: trace/debug/info/warn/warning/error/critical/fatal 或 0~6
mod.info("已锁定")            -- 快捷方法：trace/debug/info/warn/error/fatal
```

多参数空格拼接，非字符串自动转字符串。

## 文件

限 `mod.private_dir` 内，禁绝对路径和 `..`：

```lua
local data, err = mod.read_file("cfg.txt")   -- 失败 nil, err
mod.write_file("cfg.txt", "x")               -- 成功 true
mod.file_exists("cfg.txt")                   -- true/false
```
