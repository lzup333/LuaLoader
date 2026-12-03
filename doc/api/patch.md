# `mod.patch`：调用内核

> [← API 索引](README.md)

所有句柄在 Lua 里是 lightuserdata / GC userdata，可直接互相传参。

## 取类型与成员

```lua
local player = mod.patch.get_type("Terraria", "Player")      -- 命名空间 + 类名 -> 类型句柄
local field  = mod.patch.get_field(player, "statMana")       -- 字段句柄（含父类）
local prop   = mod.patch.get_property(player, "SomeProp")    -- 属性句柄
local method = mod.patch.get_method(player, "ResetEffects", 0)  -- 0 参重载；唯一重载可省略个数
```

改一个字段的最小流程：

```lua
local player = mod.patch.get_type("Terraria", "Player")   -- 1. 取类型
local mana   = mod.patch.get_field(player, "statMana")    -- 2. 取字段
local p      = ...                                         -- 3. 玩家实例（来自 hook 参数等）
mod.patch.set_field_value(mana, p, 999, "int32")          -- 4. 写：字段, 实例, 值, 类型
```

| 函数 | 说明 |
|---|---|
| `get_basic_type(name)` | `"int32"`/`"float"`/`"bool"`/`"object"`… |
| `get_method_by_names(type, name, {参数名...})` | 按参数名精确选重载 |
| `property_get_method/set_method(prop)` | 属性访问器 |
| `type_name / get_parent / get_full_name / get_namespace` | 类型信息 |
| `get_inner_type(parent, name)` | 嵌套类型（如 `ItemID.Sets`，见下） |
| `get_fields/methods/properties/inner_types(type[, 含父类])` | 枚举成员，返回句柄表 |
| `get_method_by_param_types(type, name, {类型句柄...})` | 按参数类型选重载 |
| `get_method_by_signature(type, name, {类型句柄...}, {参数名...})` | 同上 + 参数名 |
| `make_generic_type(def, {type...})` / `make_generic_instance(m, {type...})` | 泛型实例化 |
| `method_name/param_count/token/is_instance/is_static` | 方法信息 |
| `method_signature(m)` / `method_return_type(m)` | 签名（含参数真实类型句柄）/ 返回类型 |
| `field_name/is_const/is_instance/is_static` / `property_name` | 成员信息 |
| `field_type_handle(f)` / `field_is_thread_static(f)` | 字段真实类型句柄 / 线程静态 |
| `type_is_same(a, b)` | 两个类型句柄是否相同 |
| `array_element_size(a)` / `array_element_is_reference(a)` / `array_copy(dst, src, n)` | 数组元素信息 / 复制 |
| `object_root(obj)` / `object_unroot(root)` | （仅 Android）托管对象 GC 强引用 / 释放 |
| `is_valid(handle)` / `free(handle)` | 校验 / 手动释放（一般不用） |

> **嵌套类型**：`ItemID.Sets`、`PrefixLegacy.ItemSets` 在 Android 上不能直接 `get_type("Terraria.ID","ItemID.Sets")`，
> 要先取外层再 `get_inner_type(ItemID, "Sets")`。

## 字段读写

```lua
mod.patch.get_field_value(field, instance[, type])   -- instance=nil 即静态字段
mod.patch.set_field_value(field, instance, value[, type])
```

`type` 可省略（内核查），但 **Android 必须写**。类型名：`int8/16/32/64`、`uint8/16/32/64`、
`bool`、`float`、`double`、`pointer`、`object`、`char`，伪类型 `string`（`System.String`）。

结构体与原始字节：

```lua
local x, y = mod.patch.get_field_vec2(field, instance)   -- Vector2 等两个 float 开头
mod.patch.set_field_vec2(field, instance, x, y)
mod.patch.get_field_raw(field, instance[, size])         -- 原始字节，省略 size 按字段推断
mod.patch.set_field_raw(field, instance, raw)            -- 1~16 字节
```

## 数组

```lua
local n   = mod.patch.array_length(array)
local obj = mod.patch.array_at(array, i)             -- 省略类型只用于对象数组；标量数组返回 nil
local num = mod.patch.array_at(array, i, "float")    -- 值类型数组必须给类型名
mod.patch.array_set(array, i, value[, type])         -- 省略 type 时按 bool/int32/float 推断
mod.patch.array_fill(array, value[, type])           -- 省略 type 时按 bool/int32/float 推断
mod.patch.array_create(size, elem_type)              -- elem_type 为类型句柄或名
mod.patch.array_at_raw(array, i, size)               -- 原始字节读
mod.patch.array_set_raw(array, i, raw)
```

对象数组（如 `Main.npc`）用 `get_field_value(field, nil, "object")` 取：

```lua
local main = mod.patch.get_type("Terraria", "Main")
local npcs = mod.patch.get_field_value(mod.patch.get_field(main, "npc"), nil, "object")  -- 静态字段，instance=nil
for i = 0, mod.patch.array_length(npcs) - 1 do
    local npc = mod.patch.array_at(npcs, i)   -- 对象数组：省略类型，返回句柄
    if mod.patch.is_valid(npc) then
        -- 拿到的是“借用”句柄，只在本次循环里有效；要缓存用 retain
    end
end
```

## 托管字符串 / 创建实例 / 调用方法

```lua
mod.patch.string_create("hello")  -- 句柄由 Lua GC 管理
mod.patch.string_value(h)         -- "hello"
mod.patch.string_empty(h) / mod.patch.string_length(h)

mod.patch.new_instance(type)                 -- 无参
mod.patch.new_instance(type, 1, "x")         -- 按 .ctor 参数个数自动匹配
mod.patch.construct(ctor, 1, "x")            -- 显式构造函数

mod.patch.invoke(method, [instance,] ...)    -- 实例方法传 instance，静态不传

-- 实例方法 Player.Heal(int)：第二个参数是接收者
mod.patch.invoke(heal, player, 20)
-- 静态方法：不传 instance
mod.patch.invoke(some_static_method, arg1, arg2)
```

`invoke` 引用类型返回**借用句柄**（跨帧要 `retain`），`void` 返回 `nil`，失败返回 `false`。

## 容器（Dictionary / List）

```lua
local int_t = mod.patch.get_basic_type("int32")            -- 类型句柄
local dict  = mod.patch.dictionary_create(int_t, int_t)    -- create 传句柄
mod.patch.dictionary_add(dict, 1, "int32", 100, "int32")   -- 增删改查传类型名
mod.patch.dictionary_get_value(dict, 1, "int32", "int32")  -- 100
```

`dictionary_add/set_value/get_value/remove`、`list_add/remove` 的类型参数是**类型名字符串**；
`dictionary_create/list_create` 用**类型句柄**。另有 `dictionary_length/clear`、
`list_remove_at/clear/copy_from/get_array`、`array_empty`。

## C 快通道（内存 / 指针，仅 Android）

```lua
local ptr = mod.patch.field_pointer(field, instance)    -- 真实指针；桌面端 nil
mod.patch.mem_read(ptr, offset, size) / mod.patch.mem_write(ptr, offset, raw)
mod.patch.ptr_add(ptr, off) / mod.patch.ptr_deref(ptr, off)
mod.patch.mem_read_values(ptr, off, count, type)        -- 批量读 -> 表
mod.patch.mem_write_values(ptr, off, table, type)
mod.patch.field_size(field)
```

把“逐元素跨边界”压成“一次批量读”，适用于任何平坦内存布局（Tile 快通道、内联结构体数组、
对象指针数组等）。桌面端 `field_pointer` 返回 `nil`，退回托管路径即可保持一份脚本全平台。

## 按值结构体 / 引用结构体参数（仅 Android）

```lua
-- 静态方法：invoke_value_args(method, { 参数... })
-- 实例方法：invoke_value_args(method, instance, { 参数... })
local vec = mod.patch.struct_arg({"float","float"}, {x, y})
local ok  = mod.patch.invoke_value_args(method, {vec, 其它参数})
```

热点路径建议复用结构体，避免每帧分配：

```lua
local pos = mod.patch.struct_arg({"float","float"}, {0, 0})
-- 每帧：
mod.patch.struct_arg_set(pos, 1, x)
mod.patch.struct_arg_set(pos, 2, y)
mod.patch.invoke_value_args(draw, spriteBatch, {texture, pos, ...})
```

- `struct_arg` 支持基础标量/指针字段（`bool`、`int32`、`float`、`uint8`、`object`…）；
  嵌套结构体请按内存布局展开成字段列表。
- 参数是**引用/指针**（例如 `ref Rectangle`）时同样传 `struct_arg`，加载器会传递结构体地址。
- 返回值是**结构体**时，`invoke_value_args` 返回原始字节字符串，用 `string.unpack` 解析：

```lua
local m = mod.patch.get_method(runner, "AdjustRealScreenForUI", 1)
local raw = mod.patch.invoke_value_args(m, {mod.patch.struct_arg({"float","float"}, {x, y})})
local nx, ny = string.unpack("<ff", raw)
```

- `method_signature(m)` 可查 `return_type_handle` / 每个参数的 `type_handle`，
  用来确定结构体大小与字段类型。

## 托管对象保活（仅 Android）

Android 的对象句柄是裸指针，长时间缓存（纹理、图标等）需要显式 GC 强引用：

```lua
local root = mod.patch.object_root(texture)   -- 建立强引用
-- ... 跨帧使用 texture ...
mod.patch.object_unroot(root)                  -- 不再使用时释放
```

## Hook

```lua
local hook = mod.patch.install_hook(method, {
    prefix  = function(instance, args, result) return false end,  -- 返回 true 跳过原方法
    postfix = function(instance, args, result) end,               -- result 是原返回值
    -- copy = true,            -- instance/对象参数/返回值包成 GC 托管副本，可跨帧缓存
    -- override_result = true, -- 允许 postfix 返回非 nil 覆盖返回值
})
hook:remove()
```

- `args` 是 1 起始的参数数组；静态方法 `instance` 为 `nil`；`prefix`/`postfix` 至少一个。
- 钩子数量不设固定上限（按需动态分配）；装上后到 `remove()` 或 Mod 卸载前一直有效。

一个真实例子：每次玩家 `ResetEffects` 后把魔力补满（postfix，不被原版覆盖）：

```lua
local stat_mana, stat_mana_max

local function lock_mana(instance)                      -- instance = 这个 Player
    local max = mod.patch.get_field_value(stat_mana_max, instance, "int32")
    mod.patch.set_field_value(stat_mana, instance, max, "int32")
end

local function setup()
    local player = mod.patch.get_type("Terraria", "Player")
    stat_mana     = mod.patch.get_field(player, "statMana")
    stat_mana_max = mod.patch.get_field(player, "statManaMax")
    mod.patch.install_hook(
        mod.patch.get_method(player, "ResetEffects", 0),
        { postfix = lock_mana })
end

return { init = setup }
```

## 句柄生命周期

普通 API 返回的句柄是**借用**的，只在当前调用内有效——**不要**把 hook 里的 `instance`/参数
存起来跨帧用。需要缓存用 `retain`（GC 托管副本，不必 `free`）：

```lua
local npc = mod.patch.retain(instance)
```
