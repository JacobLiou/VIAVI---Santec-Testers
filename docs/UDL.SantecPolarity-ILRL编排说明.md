# 极性 + IL/RL 驱动编排说明（Host 可抄）

> **驱动 ABI 已封存（2026-12-01）。**  
> API：[极性](UDL.SantecPolarity-API.md) · [RLM](UDL.SantecRLM-API.md) · [TestApp 说明书](PolarityTestApp-基础使用说明书.md)  
> TestApp 只是验证工具。业务上层应直接按本契约调用两个 DLL。  
> TestApp「极性→End A」= Host 串行示范（`SP_RunMapping` → `SP_Close` → `TakeMeasurement`），非驱动胖 API。

## 角色

| DLL | 能力 |
|---|---|
| `UDL.SantecPolarity` | USB 极性 Mapping（`SP_*`） |
| `UDL.SantecRLM` | 光学参考 + IL/RL（SW1 路由） |

互斥锁：`Global\UDL_SANTEC_RLM100_<serial>`（命名 **semaphore**，非递归：同线程 `SP_Open` 未 `Close` 再 `DriverConnect` 也会失败）。`SP_Open` / `DriverConnect` 占；`SP_Close` / `DriverDisconnect` 释。极性 Open 成功后会按设备 SN 换锁对齐。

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
| `SP_E_DEVICE_BUSY` / RLM Connect 失败写锁忙 | 另一侧未 Close/Disconnect；关厂商软件；勿同线程重叠 Open/Connect |
| `SP_E_PROFILE_MISMATCH` | 检查期望 map 文件与 fiberCount |
| `SP_RunMapping` 失败后 `GetSummary` | 缓存已清空；必须以返回码为准，勿用旧结果 |
| Bind/Open 指定探测器 serial 失败 | INFO 未命中该串；改传正确 serial 或传空自动选 |
| 参考/测量失败通道 > 0 | `DriverGetLastFailedChannel`；检查该纤芯跳线/端面 |
| Mapping 相机失败 | 释放 Imaging Source；确认 RD-SP USB；看 `SP_GetLastErrorUtf8` 全文 |

## 验收（驱动层）

- x64 / Win32 Release：`UDL.SantecRLM` / `UDL.SantecPolarity.Cli` / `UDL.SantecPolarity` / `PolarityTestApp` 已按封存基线编译。
- ABI：`DriverTakeReferenceOnRoutes`、`DriverSetChannelRouteMode(1,1)`、`DriverBindRemoteDetector`、`DriverGetLastFailedChannel` 已导出。
- `SP_Close` 失败路径仍释放锁；Cli 优选 `IsRDSP` 探测器填入 `remoteDetectorIndex`。
- `DriverTakeMeasurement` 读数失败硬失败（不返回假 0 dB）；参考逐纤 `REF:RL`。
