# PolarityTestApp 基础使用说明书

> 本程序是 **双驱动验证壳**（非产线 Host）。  
> 业务集成请直接 `LoadLibrary` 两个 DLL，契约见：  
> - [UDL.SantecPolarity-API.md](UDL.SantecPolarity-API.md)  
> - [UDL.SantecRLM-API.md](UDL.SantecRLM-API.md)  
> - [UDL.SantecPolarity-ILRL编排说明.md](UDL.SantecPolarity-ILRL编排说明.md)

---

## 1. 用途与边界

| 项 | 说明 |
|---|---|
| 作用 | 验证 `UDL.SantecPolarity` + `UDL.SantecRLM` 在 USB 工位上的联调路径 |
| 不做 | MES/条码、产线排程、厂商绿格 UI、胖驱动 API |
| 一键「极性→End A」 | **仅 Host 串行示范**（`SP_RunMapping` → `SP_Close` → `TakeMeasurement`），驱动 ABI 未合并 |

---

## 2. 启动前检查

1. 解压交付包，**整份 `bin` 勿拆散**；在 `bin` 目录启动 `PolarityTestApp.exe`（或保证工作目录能找到同目录 DLL）。  
2. 位数与包一致（`x64` 或 `Win32`）；带 `PolarityTestApp.exe.config`（bindingRedirect）。  
3. **关闭厂商上位机**（Cable Assembly 等），释放 Imaging Source 相机（DMM 37UX178-ML）。  
4. RLM / OSX / RD-SP USB 已接好；.NET 4.8、VC++ 运行库、TIS/IC Imaging 运行时已装。

---

## 3. 界面一览

### 页签

| 页签 | 内容 |
|---|---|
| **连接** | 双 DLL 路径、工位、RLM 序列号、芯数、期望极性、设备信息 |
| **极性** | Mapping 结果表（输入 / 开关 / 期望 / 实测 / 有光 / 状态） |
| **IL/RL** | 通道 / 波长 / IL / RLA / RLB / 长度 |
| **摘要** | Mapping 总判定与统计 |

### 右侧主操作（中文标签）

| 按钮 | 对应能力 |
|---|---|
| 打开极性 / 关闭极性 | `SP_Open` / `SP_Close` |
| 设备信息 | `SP_GetHardwareSnapshot` |
| **参考** | RLM：`Connect` → Bind RD-SP → SW1 路由 → `TakeReferenceOnRoutes` → Disconnect |
| **极性测试** | `SP_RunMapping`（后台线程） |
| **极性→End A** | Host 一键：Mapping → Close → End A 测量 |
| **End A / End B 测量** | RLM `TakeMeasurement`（须先参考成功） |
| 取消 | `SP_Cancel`（仅极性纤间有效；已进入 RLM 段时不能中断测量） |
| 刷新结果 | 再读极性结果缓存 |
| 下一个 DUT | 清结果、准备下一件 |
| 创建会话 / 销毁会话 | `SP_Create` / `SP_Destroy` |

底部：日志、清除 / 保存 / 打开日志目录。保存日志使用界面缓冲（UTF-16），避免空文件。

---

## 4. 推荐联调流程

### 4.1 加载

1. 「连接」页：极性 DLL 默认 `UDL.SantecPolarity.dll`，RLM DLL 默认 `UDL.SantecRLM.dll`。  
2. 分别点两侧 **加载**。  
3. （可选）**创建会话** —— 多数操作会在需要时自动 Create。

### 4.2 填写配置

| 字段 | 建议 |
|---|---|
| 工位 | 任意标签，可空 |
| RLM 序列号 | **建议填真实 SN**（与设备锁键一致） |
| 芯数 | `12` 或 `24` |
| 期望极性 | 直通 / 交叉 / 配置文件 CSV |
| 配置文件 | 选「配置文件」时填写路径 |

不需要输入 **产品 DUT 条码**——那不是驱动联调项。

### 4.3 光学参考（每班 / 换跳线后）

1. 参考跳线接好。  
2. 点 **参考**（需已加载 RLM DLL）。  
3. 成功后「End A/B」「极性→End A」才可用。  
4. 失败看日志中的失败通道号，检查对应纤芯端面/跳线。

### 4.4 极性 Mapping

1. DUT 接好；确认厂商软件已关。  
2. 点 **极性测试**（会先断开可能占用的 RLM，必要时自动 Open）。  
3. 「极性」页出现输入/期望/实测/状态；绿格语义 = PASS 行。  
4. 结束会 **Close 释锁**，便于后续 IL/RL。

### 4.5 End A / End B

1. 参考已成功。  
2. **End A 测量** → 看「IL/RL」表。  
3. 操作员翻面 DUT → **End B 测量**。  
4. 失败通道 > 0：查该纤芯。

### 4.6 一键「极性→End A」（可选）

1. 参考成功 + 极性/RLM DLL 均已加载。  
2. 点 **极性→End A**。  
3. 期望：极性表有数据 → IL/RL 表有 End A → 锁已释放，可再参考 / 下一 DUT。  
4. 极性失败时 **不会**跑 End A，也不应用旧 IL/RL 覆盖判断。

### 4.7 下一个 DUT

点 **下一个 DUT** 清界面结果后，按「极性 → End A → 翻面 End B」循环；换参考跳线时重新 **参考**。

---

## 5. 按钮启用条件（摘要）

| 操作 | 条件 |
|---|---|
| 参考 | RLM 已加载且不 busy |
| 极性测试 | 极性 DLL 已加载且不 busy |
| 极性→End A | 极性 + RLM 均已加载，且参考成功，且不 busy |
| End A / End B | RLM 已加载，且参考成功，且不 busy |
| 取消 | 极性已 Open（对 Mapping 有效） |

---

## 6. 日志与排障

| 来源 | 位置 |
|---|---|
| UI 日志 | 窗口底部；可「保存日志」 |
| 极性 session.log | `%TEMP%\UDL.SantecPolarity\session.log`（「打开日志目录」） |
| 驱动回调 | UI 中 `[信息]` / `[错误]` 等（UTF-8→宽字符） |

| 现象 | 处理 |
|---|---|
| Load 失败 / BadImageFormat | 位数混用；TIS 版本/绑定不对；检查 `.exe.config` |
| `SP_E_DEVICE_BUSY` / RLM 锁忙 | 未 Close/Disconnect；关厂商软件；勿重叠 Open/Connect |
| 相机打不开 | 厂商上位机占用 Imaging Source |
| Mapping 失败后无结果 | 正常：失败清缓存；看返回码与 LastError |
| 参考/测量失败通道 | 查该纤芯跳线；`GetLastFailedChannel` |
| 保存日志为空 | 使用本版（写 `m_logText`）；勿用旧 exe |

---

## 7. 与产线 Host 的关系

```text
业务 Host / PolarityTestApp
        │
        ├─ UDL.SantecPolarity.dll   (SP_*)
        │       └─ UDL.SantecPolarity.Cli + Santec.Hardware
        └─ UDL.SantecRLM.dll        (Driver*)
```

TestApp 的 loader（`SantecPolarityDllLoader.h` / `SantecRlmDllLoader.h`）即同事应抄的动态加载方式。  
**不要**在驱动层加「产品 SN 弹窗」或「极性+IL/RL 胖接口」——Host 编排即可。

---

## 8. 修订记录

| 日期 | 说明 |
|---|---|
| 2026-12-01 | 初版：双驱动联调流程、主按钮、一键极性→End A、排障与边界 |
