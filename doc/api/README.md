# LuaLoader API 参考

用 Lua 写 Mod；每个 Mod 跑在独立的 Lua 状态机里，通过全局表 `mod` 访问一切能力。

> 💡 **内容型 Mod 推荐用 [LuaModQuickAPI](https://github.com/lzup333/LuaModQuickAPI) 编写。**
> 它在本文档的底层 API 之上提供字段代理、注册简写和 AI 辅助，并附带
> **合成 / 物品 / 弹幕 / Buff / NPC / 图格** 六章开发指南（说明 + 示例 + 注意事项）。
> 本文档仍然适合查底层 API 的精确签名；日常写内容 Mod 可以先看 QuickAPI 的章节。

## 章节

| 章节 | 内容 |
| --- | --- |
| [快速开始](getting-started.md) | 目录结构、`Info.json` / `luamod.json` / `Manifest.json`、生命周期 |
| [`mod` 表](mod.md) | `mod.id`、日志、文件读写 |
| [`mod.patch`](patch.md) | 取类型/字段、数组、容器、Hook、句柄生命周期 |
| [`mod.item`](item.md) | 自定义物品注册与回调 |
| [`mod.projectile`](projectile.md) | 自定义弹幕注册与回调 |
| [`mod.npc`](npc.md) | 自定义 NPC 注册、AI、掉落、图鉴 |
| [`mod.tile`](tile.md) | 自定义图格、掉落、交互 |
| [`mod.buff`](buff.md) | 自定义 Buff、原生 Buff 栏、语言与存档 |
| [`mod.recipe`](recipe.md) | 添加任意配方 |
| [`mod.controls`](controls.md) | 原生按键绑定 |
| [`mod.net`](net.md) | 联机同步辅助 |
| [常见陷阱](pitfalls.md) | 容易踩坑的行为与约束 |

