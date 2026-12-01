# 常见陷阱

> [← API 索引](README.md)

- **Android 字段读写必须显式写类型**。
- **不要跨帧缓存 hook 里的 `instance`**——用 `retain` 或 `copy = true`。
- `copy`/`retain` 是同对象的另一个句柄，读写仍作用于原对象。
- 想改动**不被原版每帧逻辑覆盖**用 `postfix`；想拦截用 `prefix` 返回 `true`。
- 字段/方法可能因版本差异缺失，取不到记得判空。
