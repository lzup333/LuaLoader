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

生命周期由入口脚本返回 `{ init, on_save, on_gui }`。`on_save(mod)` 在原版玩家文件保存完成后
调用；Mod 可在其中使用文件 API 写入自己的私有目录，也可以只执行日志等操作。LuaLoader
不会替 Mod 选择数据格式或保存位置。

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
