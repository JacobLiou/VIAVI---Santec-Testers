# UDL.SantecPolarity 现场工位分析（照片 + USB 接线结论）

| 项 | 内容 |
|---|---|
| 照片目录 | `SantecPolarity/doc/实际图片/` |
| 照片 | `设备1.jpg`、`通讯接线1.jpg`、`软件1.jpg`、`软件2.jpg` |
| 现场确认（你） | **仪器控制走 USB**（非网口主路径） |
| 驱动状态 | 代码已具备 USB 发现 + 12/24；**尚未用本驱动在真机跑通** |
| 关联 | [周一上机清单](UDL.SantecPolarity-周一上机清单.md)、[SDK 交付说明](UDL.SantecPolarity-SDK交付说明.md)、[API](UDL.SantecPolarity-API.md) |

---

## 1. 总判

现场工位 = 公司 BOM 三件套 **RLM-100 + OSX-100（正面 24 口）+ RD-SP 远端头**，由 PC 旁路控制。

产线 Santec 软件跑的是整段工艺：

```text
24F Polarity  →  IL/RL（1310 + 1550，End A / End B）
```

你们的 `UDL.SantecPolarity`（`SP_*`）**只负责前半段 Polarity Mapping**；表里双波长 IL、参考失败弹窗、登录等属于产线 Host / `UDL.SantecRLM` 范畴。

在你已确认 **USB 接线** 的前提下：

- 本驱动 Open 应走 **`DetectHardwareAsync<IRLM>(USB)`**（`rlmAddressUtf8` **留空**）。
- 面板上的 `192.168.1.5` 是设备具备网口能力的标签，**不是**当前工位主控路径；TestApp **不要填 RLM IP**，否则会误走 `TryDetectIPDeviceAsync`。
- 产线方案名明确 **24F** → 第一枪冒烟应选 **Fibers=24 + Straight**，而不是默认 12。

```mermaid
flowchart LR
  subgraph station [现场工位]
    PC[工控 PC]
    RLM[RLM-100]
    OSX[OSX-100 1x24]
    RDSP[RD-SP 远端头]
  end
  PC -->|"USB-B Device"| RLM
  PC -->|"USB 相机/TIS"| RDSP
  RLM -->|"光/开关编排 SW1"| OSX
  OSX -->|"24 路光纤口"| DUT[被测 MPO]
  RDSP -->|"采图 Mapping"| DUT
```

---

## 2. 四张照片逐张解读

### 2.1 `设备1.jpg` — 正面栈

| 层次 | 识别 | 证据 | 驱动侧含义 |
|---|---|---|---|
| 上 | **OSX-100** | 竖直一列约 24 个光纤口；多色跳线；红框标签 **192.168.1.5** | 物理上就是 1×24；极性时由 Hardware/`IRLM.ChangeSwitchChannelAsync(1, i+1)` 当 SW1 切通道，Host **不必**单独 `LoadLibrary` OSX 驱动 |
| 中 | **RLM-100** | 屏显 Return Loss / 测量 UI；黄光纤从前面板引出 | 激光、波长、切开关、读 IL（RD-SP 路径）的主控；`SP_Open` 发现目标是 **IRLM** |
| 下 | **RD-SP 单元** | 小白盒；黄光纤接入；另有黑线 | Mapping 相机端；`RDPFactory.CheckForCamera()` + TIS 运行时；与机箱背面 USB-B **不是同一条线** |
| 旁 | 键盘 | PC 在旁 | 同进程 `PolarityTestApp` / 业务 Host 场景成立 |

光路直觉（与 RDPSample / 当前 Cli 一致）：

```text
RLM 光源/输出 →（复合）OSX SW1 通道 1..N → DUT → RD-SP 远端探测/成像
```

### 2.2 `通讯接线1.jpg` — 背面（两台同形态主机）

可见接口（两台类似）：

- RJ45 **LAN** + LAN Reset  
- **USB-B Device**（至少一台已插线到 PC）← 与你「USB 接线」结论一致  
- USB-A Host ×4（空）  
- **Trig In / Trig Out**（一台 Trig Out 有同轴）  
- AC 电源  

深度含义：

1. **USB 是当前主控路径**  
   与 Cli 默认分支一致：`rlmAddress` 为空 → USB 枚举。  
2. **网口是能力，不是本工位主路径**  
   正面 `192.168.1.5` 与背面 LAN 说明设备可以太网控；你们代码已支持 IP，但本站第一枪应 **禁用 IP**。  
3. **两台大机箱 ≈ RLM + OSX**  
   RD-SP 一般不在这种「大加拿大机箱」背板用 USB-B 控，而是独立相机 USB。  
4. **Trig**  
   硬件同步由厂商组合使用；`SP_*` 不发 Trig，不必在 UDL 里实现 BNC。  
5. **VISA**  
   USB 仪器路径上，工位常需 NI-VISA / 厂商 USB 栈；与 SDK §3.3「USB 才强调 VISA」一致。仅拷贝 `Ivi.Visa.dll` 不够。

### 2.3 `软件1.jpg` / `软件2.jpg` — 产线 Santec UI

| 观察 | 解读 |
|---|---|
| 方案名 `24F Polarity then IL/RL End A and End B` | 产线默认 **24 纤**；极性与 IL/RL **串行**在一个 Test Plan 里 |
| 行 `1a/b` … `24a/b` | 业务以「芯对 / 端」展示；驱动底层仍是 1..24 逻辑纤 + 开关通道 |
| 列 IL 1310 / 1550、Length≈8.1 m | **IL/RL 段**数据；极性 Mapping 成功后才会进入；`SP_GetFiberResults` **不会**填这两列 |
| 红格 IL≈47 dB、Reference 失败弹窗 | 产线参考/阈值逻辑；不在 `SP_*` 最小冒烟路径内 |
| Santec Logo、参考/测量、操作员登录 | Cable Assembly 类产品；**不是** `PolarityTestApp` |
| 显示器标签 `HU3-MPG-BF-H12-03`、Molex 现场 | 工位资产与客户环境，与驱动 ABI 无关 |

---

## 3. 与当前实现的对照矩阵

实现位置：`UDL.SantecPolarity`（Native）+ `UDL.SantecPolarity.Cli`（`PolarityCliSession.cpp`）+ `PolarityTestApp`。

| 现场事实 | 当前实现 | 上机动作 |
|---|---|---|
| USB 主控 | `rlmAddress` 空 → `DetectHardwareAsync(USB)` | TestApp：**RLM IP 留空** |
| 可选网口 | `rlmAddress` 非空 → `TryDetectIPDeviceAsync` | 本站不用；勿填 `192.168.1.5` 除非明确改网口联调 |
| 24 口 OSX / 24F 方案 | `fiberCount` 12\|24；默认曾偏 12 | **选 24**；`StartMappingPolarityAsync(24)` + 切通道 1..24 |
| 12 通道可选 | 同样支持 | 仅当工位/样品明确 12F 时再改 |
| RD-SP 相机 | `CheckForCamera` → `CreateRDP(rlm)` | 装 TIS；设备管理器见相机；失败 → `SP_E_RDSP_NOT_FOUND` |
| 极性波长 | 优先 1310/1300 | 与产线「先极性」一致；1550 属后续 IL |
| 期望映射 | straight / reverse / CSV | 第一枪 Straight；交叉线用 Reverse/CSV |
| 与 RLM 驱动互斥 | `Global\UDL_SANTEC_RLM100_<serial>` | 退出产线软件；填真实 RLM SN |
| 诊断图 | 失败 PNG → `%TEMP%\UDL.SantecPolarity\` | Mapping 失败时查 Log `Diag[n]` |
| 过程日志 | `SP_SetLogCallback` + `session.log` | 卡住时看每芯 `Fiber i/N Collect=`；TestApp **Open Log Dir** |
| 产线整表 IL/参考 | **未实现于 SP_*** | 勿用 SP 冒烟结果对比整表绿格 |

### 3.1 USB 发现路径（本站应走的代码）

```text
SP_Open
  → Cli Open
      → CheckForCamera()          // RD-SP / TIS
      → DetectHardwareAsync(USB)  // 枚举 IRLM
      →（可选）按 rlmSerial 过滤
      → CheckIfRLMMeetsHardwareRequirements
      → CreateRDP(rlm) + Initialize
  → RunMapping
      → MPO / Connector / StartMappingPolarityAsync(N)
      → 激光 1310、输出通道 1
      → for i in 1..N: ChangeSwitchChannel(1,i) + Collect
      → ProcessMappingData(expected) → End
```

若误填 IP：会走 `TryDetectIPDeviceAsync`，在「只插了 USB、网口未用于控制」的工位上容易 Open 失败，造成「驱动坏了」的假象。

### 3.2 12 vs 24（深度）

| | 12 | 24（本站产线） |
|---|---|---|
| OSX 物理口 | 仍是 24 口面板，只用前 12 | 用满 1..24 |
| 产线方案 | 可能另有 12F Plan | 照片上的 **24F Polarity then IL/RL** |
| `fiberCount` | 12 | **24** |
| 第一枪样品 | 12 芯直通 MPO | **24 芯直通**（或确认线序的 24F） |

面板能插 24 线 ≠ 必须测 24；但 **产线软件标题已锁 24F**，用 12 冒烟只能证明「半套通道」，不能代表本站工艺。

---

## 4. 职责边界（避免和产线软件比错）

```text
┌─────────────────────────────────────────────────────────┐
│ 产线 Santec UI（照片中的软件）                            │
│  Test Plan = Polarity + IL/RL EndA/B + 参考 + 账号      │
└───────────────┬─────────────────────────┬───────────────┘
                │                         │
                ▼                         ▼
     UDL.SantecPolarity (SP_*)     UDL.SantecRLM + 业务
     Open / RunMapping / Fibers    参考、双波长 IL/RL、长度
                │
                ▼
     Santec.Hardware 2.3.1.0
     RLM(USB) + OSX(SW1) + RD-SP(TIS)
```

对比原则：

- `SP_RunMapping` → `overallPass` / 逐芯 PASS·WRONG·MISSING：**只评价极性映射**。  
- 产线红格 47 dB IL、Reference 失败：**不能**用来判定 SP 驱动失败。  
- 业务 Host / 测试工具：光学参考与 IL/RL 走 `UDL.SantecRLM`（`DriverTakeReferenceOnRoutes` + SW1）；极性走 `SP_*`；遵守锁交接。见 [UDL.SantecPolarity-ILRL编排说明.md](UDL.SantecPolarity-ILRL编排说明.md)。  
- `PolarityTestApp` 是**驱动验证工具**，不是产线 Cable Assembly Host。

---

## 5. 上机前风险清单（USB 工位专用）

| 风险 | 现象 | 缓解 |
|---|---|---|
| 产线软件仍占用 RLM/相机 | `SP_E_DEVICE_BUSY` / Open 失败 / 相机 Check 失败 | 先退出 Santec 测软件 |
| TestApp 误填 IP | 网口探测失败 | **IP 留空** |
| Fibers 仍为 12 | 只测 12 路，与 24F 工艺不符 | 选 **24** |
| TIS 未装 | `SP_E_RDSP_NOT_FOUND` | 装 IC Imaging Control；认相机 |
| USB 枚举到多台 RLM | 选错机 | 填 **RLM SN**（`*IDN?` 第三段） |
| 交叉线 + Straight | 整表 WRONG | 第一枪用直通件 |
| 强杀 Mapping 进程 | 激光可能仍开 | 用 Close；Cancel 在纤芯间隙生效 |
| 与产线比整表 | 误判驱动 | 只比 Mapping 结果 |

---

## 6. 建议的首次真机步骤（尚未上机时的执行稿）

1. 工控机：退出产线 Santec Session。  
2. 确认 Device Manager：RLM（USB）+ RD-SP 相机均在。  
3. 解压/使用 `dist/UDL.SantecPolarity-x64/bin`，工作目录=`bin`。  
4. `PolarityTestApp`：Load → Create。  
5. RLM SN=真串号；**RLM IP 空**；Fibers=**24**；Expect=**Straight**。  
6. Open → Snapshot → Run Mapping → Get Results → Close。  
7. 记录：状态码、LastError、Summary、前几行纤芯表；失败则 `%TEMP%\UDL.SantecPolarity\` 下 PNG。  

通过标准（第一枪）：不是「产线整表全绿」，而是 **Open 成功 + Mapping 返回明确结果（OK 或可读设备错误）+ 进程可 Close 不崩**。

---

## 7. 照片未能直接证明、仍需现场口述的点

- RLM 与 OSX 是否各自一根 USB，还是仅 RLM USB、OSX 由 RLM 内部/复合总线管理（Hardware 黑盒）。  
- RD-SP 相机 USB 插在工控机哪个口、是否经过 Hub。  
- 24F 的期望线序是 A-A 直通还是客户特定 map（决定 Straight 是否够用）。  
- 产线「Reference」步骤是否在极性前插入、是否占用同一把设备锁。  

这些不影响「USB + 24 + 直通」第一枪方向，但影响第二枪与同事集成话术。

---

## 8. 修订记录

| 日期 | 说明 |
|---|---|
| 2026-11-30 | 初版：四张现场照片深度分析；现场确认 USB 主控；建议第一枪 24F Straight；划清 SP_* vs 产线 IL/RL |
