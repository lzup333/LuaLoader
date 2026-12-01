# `mod.net`: 联机同步

> [← API 索引](README.md)

```lua
mod.net.mode()                          -- 0 单机 / 1 客户端 / 2 专用服 / 3 开房
mod.net.send(channel, payload)          -- 客户端 -> 服务端发消息
mod.net.on(channel, function(payload, player) end)  -- 服务端按频道路由到回调
mod.net.tile_kill(x, y[, no_item])      -- 请求服务端挖图格
mod.net.tile_square(x, y, w, h)         -- 请求服务端同步区域
```

> `Main.netMode`：**2 = 专用服务端，3 = 开房**。判断“我是服务端”写 `mode == 2 or mode == 3`。

要点：

- 客户端只发包，世界修改在服务端做；
- 服务端直接 `WorldGen.KillTile` **不会自动广播**（原版靠 `Player.PickTile`），批量改图后要显式 `mod.net.tile_square(...)`；
- 消息走原版已知消息号 + magic 校验，未知消息号在 PC↔Android 传输层会被丢弃。

完整骨架（客户端请求 → 服务端执行并广播）：

```lua
-- 客户端：某处点击后，请求服务端挖掉 (x, y)
function request_mine(x, y)
    if mod.net.mode() == 1 then            -- 只有客户端才发包
        mod.net.send("mine", x .. "," .. y)
    end
end

-- 服务端：给 "mine" 频道注册回调（这段只在服务端运行）
mod.net.on("mine", function(payload, player)
    local sx, sy = payload:match("^(%d+),(%d+)$")
    mod.net.tile_kill(tonumber(sx), tonumber(sy))   -- 服务端权威执行，并广播给所有客户端
end)
```
