# 极性 + IL/RL 驱动编排说明（Host 可抄）

> TestApp 只是验证工具。业务上层应直接按本契约调用两个 DLL。

## 角色

| DLL | 能力 |
|---|---|
| `UDL.SantecPolarity` | USB 极性 Mapping（`SP_*`） |
| `UDL.SantecRLM` | 光学参考 + IL/RL（SW1 路由） |

互斥锁：`Global\UDL_SANTEC_RLM100_<serial>`（`SP_Open` / `DriverConnect` 占；`SP_Close` / `DriverDisconnect` 释）。

## 最小序列

```text
# 1) 光学参考（参考跳线在位）
CreateDriverEx("santec", /*visa or empty*/, 0, 0, 2)   # COMM_USB=2
DriverConnect → DriverInitialize
DriverBindRemoteDetector(h, NULL)                      # 或 RD-SP serial
DriverSetChannelRouteMode(h, 1, 1)                     # 外部 SW1
DriverConfigureWavelengths([1310,1550], 2)
DriverConfigureChannels([1..N], N)
DriverTakeReferenceOnRoutes(h, FALSE, 0, 0)
  失败 → DriverGetLastFailedChannel(h)  # 纤芯号
DriverDisconnect

# 2) 极性（DUT）
SP_Create → SP_Open(USB, fibers=N, expect map)
SP_RunMapping → SP_GetSummary / SP_GetFiberResults
SP_Close                                       # 必释锁

# 3) End A IL/RL
DriverConnect → … 同上 Bind + RouteMode + Configure
DriverTakeMeasurement → DriverGetResults
# 操作员翻面
# 4) End B
DriverTakeMeasurement → DriverGetResults
DriverDisconnect → DestroyDriver
```

## 错误要点

| 现象 | 处理 |
|---|---|
| `SP_E_DEVICE_BUSY` / RLM Connect 失败写锁忙 | 另一侧未 Close/Disconnect；关厂商软件 |
| 参考失败通道 > 0 | 检查该纤芯跳线/端面；重试参考 |
| Mapping 相机失败 | 释放 Imaging Source；确认 RD-SP USB |

## 验收（驱动层）

- x64 Debug：`UDL.SantecRLM` / `UDL.SantecPolarity.Cli` / `UDL.SantecPolarity` 均已编译通过（2026-12-01）。
- ABI：`DriverTakeReferenceOnRoutes`、`DriverSetChannelRouteMode(1,1)`、`DriverBindRemoteDetector` 已导出。
- `SP_Close` 失败路径仍释放锁；Cli 优选 `IsRDSP` 探测器填入 `remoteDetectorIndex`。
