# `mod` 表

> [← API 索引](README.md)

| 字段 | 说明 |
|---|---|
| `mod.id` | Mod 唯一 id |
| `mod.version` | 版本字符串 |
| `mod.platform` / `mod.arch` | `android/linux/windows/...`、`arm64/arm/x64/x86` |
| `mod.mod_dir` | 入口脚本所在目录（`require` 搜索根） |
| `mod.private_dir` | 私有数据目录，文件 API 的根 |

`mod.meta` 可覆盖包内元信息：`{ pkg_id, version, version_code, api_version }`。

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
