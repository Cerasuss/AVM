# AVM
360°around view monitor for car

# AVM 架构设计方案

| 项目 | 内容 |
|---|---|
| 文档名称 | AVM 架构设计方案 |
| 适用平台 | Windows（Visual Studio/MSVC）、Linux（GCC/Clang） |
| 运行形态 | Windows/Linux 用户态单进程应用程序 |
| 核心技术基线 | C++17、CMake、进程内模块化、可选 DLL/SO 插件 |
| 文档状态 | 初版，作为详细设计与开发拆分依据 |

## 1. 引言

### 1.1 背景

本项目用于实现四路环视 AVM 的基础软件框架，支持四张静态图片和实时视频流两种输入方式，完成标定参数加载、图像投影与拼接、场景渲染、UI 叠加和结果输出。

架构需要优先保证：

- 同一套源码可在 Visual Studio 和 Linux 环境构建、运行；
- 静态图片与实时视频共用下游处理代码；
- 状态机、标定、渲染、UI 等模块职责清晰；
- 日志实时、分级、不影响主处理链路；
- 标定文件独立存储，支持加密、解密、校验和版本管理；
- 单个模块可独立编译、替换和验证；
- 后续功能模块可以通过配置增加，不修改主程序。

### 1.2 系统定位

AVM 本体是一个普通的用户态进程，不是分布式系统，不默认包含多个服务进程。

本文中的 `Host`、`Runtime`、`ModuleManager`、`Service` 均指 **AVM 进程内部的软件组件**。

只有在以下情况下才引入进程间通信：

- 视频由其他进程或设备服务提供；
- 需要接收外部控制信号；
- 需要向其他进程输出图像或状态。

上述交互均通过独立适配模块实现，不改变 AVM 核心架构。

### 1.3 设计范围

本方案包含：

- 进程内总体架构；
- 核心数据协议；
- 模块划分和生命周期；
- 输入、状态机、标定、拼接、渲染、UI、输出设计；
- 日志、配置、诊断和加密存储；
- 跨平台构建、插件加载和发布；
- 测试、验收和实施计划。

本方案不规定：

- 具体鱼眼相机型号和采集硬件；
- 具体标定算法和离线标定流程；
- 具体拼接融合算法的数学实现；
- 量产车型、车辆信号和信息安全规范；
- 具体性能数值指标，相关指标在硬件和分辨率确定后补充。

### 1.4 设计原则

1. **单进程、进程内模块化**：不引入微服务和不必要的 IPC。
2. **固定核心数据流，开放确定扩展点**：避免完全自由的数据流和通用消息总线。
3. **输入归一化**：静态图和实时视频最终都生成统一 `FrameSet`。
4. **接口稳定、实现可替换**：公共 SDK 不暴露 OpenCV、FFmpeg、OpenGL 等具体实现类型。
5. **平台差异集中处理**：业务代码不直接调用 Win32、Linux 专有 API。
6. **数据面与控制面分离**：高频图像数据走固定流水线，低频事件走明确的控制接口。
7. **不可变快照**：标定、视图状态等跨线程数据采用带版本的只读快照。
8. **有界队列和显式背压**：不允许视频延迟导致内存无限增长。
9. **失败可见**：不静默使用错误标定、过期视频帧或备用输入。
10. **避免过度设计**：首版不支持运行中热卸载，不构建通用插件数据流图。

---

## 2. 需求与约束

### 2.1 功能需求

| 编号 | 需求 |
|---|---|
| FR-01 | 支持四张静态图片输入，顺序对应前、后、左、右四路相机 |
| FR-02 | 支持实时视频流输入，并可扩展到视频文件和设备输入 |
| FR-03 | 两种输入方式使用相同的标定、拼接、渲染和 UI 代码 |
| FR-04 | 支持加载、校验和使用标定数据 |
|  | 支持根据标定数据生成 LUT、mesh、融合掩码等运行时数据 |
| FR-05 | 支持状态机管理启动、待机、激活、降级和故障状态 |
| FR-06 | 支持 2D 鸟瞰等基础场景渲染，并保留其他视图扩展能力 |
| FR-07 | 支持 UI 叠加，包括辅助线、图标、文本和故障提示 |
| FR-08 | 支持窗口输出，并支持图片输出用于无显示环境和自动化测试 |
| FR-09 | 支持日志分级、异步输出、滚动文件和运行诊断 |
| FR-10 | 标定文件独立落盘，支持加密、解密、完整性校验和版本识别 |
| FR-11 | 支持模块独立编译为 DLL/SO，并通过替换插件进行验证 |
| FR-12 | 支持通过配置增加录像、诊断等扩展模块 |

### 2.2 非功能需求

| 编号 | 需求 |
|---|---|
| NFR-01 | Windows/MSVC 与 Linux/GCC 或 Clang 共用主体源码 |
| NFR-02 | 日志和文件 IO 不阻塞图像处理与渲染线程 |
| NFR-03 | 实时视频链路有明确的同步、超时、丢帧和降级策略 |
| NFR-04 | 模块异常必须有错误码、日志和健康状态，不允许静默失败 |
| NFR-05 | 启动、停止和插件替换过程不得残留线程、帧缓冲和 GPU 资源 |
| NFR-06 | 使用固定输入和标定可重复生成结果，支持自动化回归 |
| NFR-07 | 第三方依赖版本可锁定，发布包具备完整运行依赖 |
| NFR-08 | 性能目标以持续运行、P95/P99 延迟和资源稳定性评价 |

### 2.3 首版约束

- 插件替换采用“停止进程、替换文件、重新启动验证”的方式；
- 配置原则上启动时加载，标定更新等少量能力可单独支持运行时更新；
- GPU 渲染不作为所有验证环境的强制条件，CPU 处理与图片输出应可独立运行；
- 不支持插件初始化失败后随意改变核心流水线拓扑。

---

## 3. 总体架构

### 3.1 进程内逻辑架构

```text
┌──────────────────────────── AVM 进程 ────────────────────────────┐
│                                                                  │
│  AvmApp                                                          │
│   ├─ 命令行和启动参数                                            │
│   ├─ 配置加载与校验                                              │
│   ├─ 日志初始化                                                  │
│   ├─ 模块加载、依赖检查与生命周期管理                            │
│   ├─ 核心流水线组装                                              │
│   └─ 退出与资源回收                                              │
│                                                                  │
│  控制面                                                          │
│   配置 / 控制事件 / StateMachine / HealthMonitor / Diagnostics   │
│                                                                  │
│  数据面                                                          │
│   IInputSource                                                   │
│        │ FrameSet                                                │
│        ▼                                                         │
│   FrameSynchronizer（实时输入需要）                              │
│        │                                                         │
│        ▼                                                         │
│   IStitcher ──────────────► IRenderer ─────────────► IOutputSink │
│        ▲                       ▲    ▲                     │      │
│        │                       │    └──── IUiOverlay      │      │
│        │                       │                            │      │
│   RuntimeCalibration        ViewState                 窗口/图片等 │
│        ▲                                                   │      │
│   CalibrationProvider / CalibrationStore                          │
│                                                                  │
│  进程内基础设施                                                  │
│   Config / AsyncLog / Crypto / PAL / ModuleLoader / Metrics      │
│                                                                  │
│  可选扩展模块                                                    │
│   Recorder / DebugDumper / NetControl / DiagnosticsExporter      │
└──────────────────────────────────────────────────────────────────┘
```

### 3.2 核心数据流与控制流

核心数据流固定为：

```text
Input → FrameSet → Stitch/Process → Scene/Canvas → Render → Output
```

控制流为：

```text
输入健康、用户事件、标定状态
             │
             ▼
       StateMachine
             │ ViewState / HealthState
             ▼
       Renderer + UI Overlay
```

标定流为：

```text
加密标定文件
   → 解密
   → 格式与参数校验
   → CalibrationData
   → 生成 RuntimeCalibration
   → 帧边界原子切换
   → Stitcher / Renderer 使用
```

高频图像帧不通过通用事件总线传输；通用事件机制仅用于低频控制、健康和诊断事件。

### 3.3 模块与线程的关系

模块是资源和职责边界，不等于线程。

一个模块可以：

- 仅提供同步函数，例如状态机；
- 持有工作线程，例如视频输入；
- 仅在 Host 调用线程执行，例如 CPU 拼接；
- 将资源限定在指定线程，例如 OpenGL 渲染。

状态机、配置解析、标定格式校验等纯逻辑应能够脱离 Host 独立进行单元测试。

### 3.4 推荐源码目录

```text
avm/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/
├── sdk/
│   └── include/avm/
│       ├── module_api.h
│       ├── frame.h
│       ├── calibration_types.h
│       ├── view_state.h
│       ├── services.h
│       └── status.h
├── app/
│   └── main.cpp
├── runtime/
│   ├── avm_app/
│   ├── module_manager/
│   ├── pipeline/
│   ├── frame_sync/
│   └── health/
├── pal/
│   ├── dynlib/
│   ├── time/
│   ├── path/
│   └── thread/
├── services/
│   ├── config/
│   ├── logging/
│   ├── crypto/
│   ├── calibration_store/
│   └── metrics/
├── modules/
│   ├── input_static/
│   ├── input_ffmpeg/
│   ├── state_machine/
│   ├── calibration/
│   ├── stitch_cpu/
│   ├── render_gl/
│   ├── ui_overlay/
│   ├── output_window/
│   ├── output_image/
│   └── recorder/               # 可选扩展示例
├── tools/
│   ├── calib_tool/
│   └── module_test_host/
├── configs/
│   ├── static_demo.yaml
│   └── live_demo.yaml
├── assets/
├── tests/
│   ├── unit/
│   ├── contract/
│   ├── integration/
│   ├── golden/
│   └── fault_injection/
└── docs/
```

---

## 4. 核心数据契约

### 4.1 时间基准

系统使用两类时间：

- **单调时钟**：计算帧龄、处理耗时、超时和端到端延迟；
- **系统 Wall Clock**：日志文件、问题追溯和人工查看。

不得使用 Wall Clock 直接计算帧处理超时，避免系统时间跳变影响结果。

不同输入源的时间戳由输入适配器转换到统一时间基准。无法获得可靠采集时间时，必须标记时间戳来源，并记录接收时间。

### 4.2 Frame 与 FrameSet

概念定义如下，实际 SDK 使用明确的数据布局和释放机制：

```text
Frame
├── camera_id              # FRONT / REAR / LEFT / RIGHT
├── width / height
├── stride                 # 每行字节数，不可默认等于宽度×像素大小
├── pixel_format           # RGBA / BGR / NV12 等
├── capture_timestamp
├── received_timestamp
├── timestamp_source
├── valid
└── buffer + release_callback

FrameSet
├── frame_set_id           # 单调递增
├── source_id              # static / live / file / replay
├── capture_timestamp
├── received_timestamp
├── cameras[4]
├── dropped_camera_mask
├── synchronization_state
└── trace_id
```

要求：

1. 相机通过 `camera_id` 标识，不仅依赖数组下标；
2. 静态图输入也必须生成合法 `frame_set_id` 和时间戳；
3. 静态图片素内容可复用，但帧序号和调度信息必须更新；
4. 图像帧进入流水线后只读；
5. 缓冲区使用引用计数或 Host 统一持有，禁止模块擅自延长裸指针生命周期；
6. 帧释放回调必须明确由哪个模块或运行时执行；
7. 不支持的像素格式在输入边界转换或明确报错，不允许下游隐式猜测。

### 4.3 处理结果元信息

拼接或渲染结果应关联：

```text
frame_set_id
trace_id
calibration_id
view_state_version
input_receive_time
stitch_start/end_time
render_start/end_time
dropped_camera_mask
health_flags
```

这些元信息用于日志关联、性能统计、问题回放和标定版本追踪。

### 4.4 标定和状态快照

`RuntimeCalibration` 和 `ViewState` 应满足：

- 建立后不可变；
- 带版本号或 ID；
- 通过智能指针或等价机制共享；
- 使用方在一次处理周期内持有同一版本；
- 更新时创建新版本，不原地修改正在使用的数据。

### 4.5 队列、背压与丢帧

实时显示链路采用有界队列：

- 每路解码输入队列有固定上限；
- 显示主链路优先低延迟，通常丢弃旧帧、保留新帧；
- 四路组帧配置同步窗口和组帧超时；
- 超过最大帧龄的数据不得继续作为正常实时画面输出；
- 录像等扩展模块使用独立队列，不能反压主显示链路；
- 所有丢弃行为均生成计数，不逐帧刷高优先级日志。

需记录：

```text
received_frame_count
composed_frame_set_count
dropped_frame_count
sync_timeout_count
latest_frame_age
queue_depth
```

---

## 5. 模块设计

### 5.1 模块分类

#### 核心角色模块

| 接口 | 职责 | 默认实现 |
|---|---|---|
| `IInputSource` | 获取和归一化输入，生成 `FrameSet` | `input_static`、`input_ffmpeg` |
| `ICalibrationProvider` | 标定加载、校验、运行时数据准备 | `calibration` |
| `IStitcher` | 去畸变、投影、拼接和融合 | `stitch_cpu` |
| `IRenderer` | 场景、纹理和最终画面绘制 | `render_gl` |
| `IUiOverlay` | 根据状态生成 UI 绘制指令 | `ui_overlay` |
| `IOutputSink` | 窗口、图片或其他结果输出 | `output_window`、`output_image` |

Host 对核心角色有明确约束，例如：

- 同时仅允许一个主输入源；
- 同时仅允许一个主拼接器和主渲染器；
- 可启用多个输出模块；
- 标定未就绪时不得进入正常 AVM 拼接状态。

#### 扩展模块

包括：

- 录像；
- 调试中间图导出；
- 性能统计导出；
- 网络控制；
- 外部信号适配；
- 其他诊断功能。

扩展模块通过只读快照、明确的数据副本或低频事件工作，不改变核心流水线的数据所有权。

### 5.2 输入模块

#### 静态图片输入

功能要求：

- 配置四张图片及其相机映射；
- 启动时解码并校验尺寸和格式；
- 支持单帧模式与循环模式；
- 循环模式按配置频率生成 `FrameSet`；
- 支持固定结果输出，用于黄金图回归；
- 可配合调试模块导出去畸变图、单路投影图、融合图。

#### 实时视频输入

功能要求：

- 支持四路 URI、文件或设备地址；
- 解码、像素格式转换在模块内部完成；
- 输出携带采集时间和接收时间；
- 按时间戳或序号组帧；
- 配置同步容差、输入超时和最大帧龄；
- 单路断流、恢复和持续失步均上报健康事件；
- 打开实时流失败后不得无提示切换到静态图片。

FFmpeg 等第三方依赖只存在于该模块内部，不进入公共 SDK。

### 5.3 拼接处理模块

职责：

- 检查输入与标定分辨率匹配关系；
- 使用对应 `RuntimeCalibration` 完成投影与拼接；
- 输出处理结果和时间统计；
- 输入无效时返回明确状态，不生成看似正常的画面。

建议保留 CPU 实现作为：

- 算法参考；
- 无 GPU 环境验证手段；
- 几何正确性测试基线；
- GPU 结果问题定位工具。

### 5.4 UI 模块

UI 不直接操作输入和标定文件，其输入为：

```text
ViewState + HealthState + 必要的布局配置
```

输出为抽象绘制指令：

```text
UiDrawList
├── Line
├── Text
├── Icon
├── TextureRegion
└── Visibility / Style
```

渲染器负责执行绘制指令。这样可使 UI 逻辑独立测试，并避免 UI 模块持有 OpenGL 上下文。

---

## 6. 状态机与健康管理

### 6.1 状态定义

建议基础状态：

```text
Boot
  → SelfCheck
  → Standby
  → Active
       ├─→ Degraded → Active
       ├─→ Fault
       └─→ Standby
```

典型事件：

```text
CalibReady
CalibInvalid
InputReady
InputTimeout
InputRecovered
SynchronizationLost
Activate
Deactivate
UserSwitchView
RendererReady
RendererFailed
CriticalError
Shutdown
```

状态机不直接执行文件加载、OpenGL 调用等操作，而是输出目标状态和动作请求，由对应模块执行。

### 6.2 三类状态分离

不得将以下信息混合为一个大型状态枚举：

1. **期望状态**：用户是否希望激活 AVM、希望使用哪种视图；
2. **实际状态**：输入、标定、渲染是否 Ready，当前运行阶段；
3. **健康状态**：丢帧、单路超时、标定异常、渲染异常等。

`ViewState` 至少包含：

```text
system_state
view_mode
active_camera
show_guidelines
warning_level
calibration_id
state_version
```

### 6.3 异常与降级矩阵

| 异常 | 系统行为 |
|---|---|
| 标定文件不存在或解密失败 | 不进入正常 AVM；输出明确故障，不使用未验证参数拼接 |
| 新标定格式或参数校验失败 | 按策略保留当前已验证快照，或进入故障状态 |
| 标定分辨率与输入不匹配 | 拒绝直接套用；不得静默缩放掩盖错误 |
| 单路视频超时 | 标记该路无效，进入 Degraded，不长期展示旧帧 |
| 多路视频全部超时 | 停止输出正常拼接假象，显示输入故障 |
| 持续组帧失败 | 上报诊断；按配置降级为单路显示或故障界面 |
| 渲染初始化失败 | 输出 OpenGL/驱动错误；无窗口验证可使用图片输出 |
| 必需插件失败 | 启动回滚并退出，禁止半初始化运行 |
| 可选插件失败 | 记录错误，主流程可继续 |
| 日志队列满 | 丢弃低优先级日志并计数，不阻塞主链路 |

---

## 7. 标定子系统

### 7.1 标定数据模型

标定文件至少应能表达：

- 四路相机 ID 与安装位置；
- 图像原始分辨率；
- 相机内参；
- 畸变模型和参数顺序；
- 相机外参；
- 车辆坐标系定义；
- 输出鸟瞰图物理范围、分辨率和原点；
- 拼接区域和融合参数；
- 车型或配置标识；
- 标定版本；
- 文件格式版本；
- 生成工具或算法版本。

必须书面规定：

- 长度和角度单位；
- 坐标轴方向；
- 旋转和平移约定；
- 内参对应原始分辨率还是归一化坐标；
- 车辆、相机、图像和渲染坐标系之间的转换；
- 哪些参数变化必须重新生成 LUT、mesh 或融合掩码。

### 7.2 运行时标定加载

```text
Encrypted Calibration File
        │
        ▼
读取容器头、版本和 KeyId
        │
        ▼
认证解密
        │
        ▼
Schema 校验、相机数量校验、参数范围校验
        │
        ▼
CalibrationData
        │
        ▼
结合输出分辨率、后端和视图参数生成
        │
        ▼
RuntimeCalibration
  ├── CalibrationData
  ├── LUT / Mesh
  ├── Blend Mask
  ├── GPU Resources（如适用）
  └── calibration_id
```

更新流程：

1. 后台线程读取、解密和校验；
2. 生成完整运行时资源；
3. 所有步骤成功后，在帧边界原子替换；
4. 老快照由仍持有它的处理任务继续使用，结束后释放；
5. 更新失败不得留下半套 LUT、纹理和参数。

### 7.3 独立文件存储

标定文件不进入日志滚动目录：

```text
data/
├── logs/
│   └── avm_YYYYMMDD.log
└── calibration/
    ├── current.avmcal
    └── backup.avmcal
```

写入要求：

- 临时文件完整写入并校验；
- 使用原子替换；
- 保留必要备份；
- 写入失败不破坏当前文件；
- 不明文临时落盘；
- 文件权限按运行环境限制。

### 7.4 加密格式与解密

建议使用 AES-256-GCM 或同等级认证加密算法。

逻辑容器：

```text
Magic
ContainerVersion
CalibrationSchemaVersion
CalibrationVersion
KeyId
Nonce
PayloadLength
Ciphertext
AuthenticationTag
```

要求：

- 每次加密写入使用新的随机 Nonce；
- 同时验证完整性与真实性；
- 解密后继续执行业务参数校验；
- 不采用自制 XOR、固定密钥硬编码等方案；
- 日志不得输出密钥、敏感配置和完整标定内容；
- 可记录 `calibration_id`、版本和非敏感摘要。

密钥通过 `KeyProvider` 接口获取：

- 开发环境：环境变量或受限密钥文件；
- 更高安全环境：KMS、HSM、安全芯片或设备派生密钥；
- 密钥不与密文简单存放在同一普通配置中。

认证加密不能替代参数合法性检查；解密成功只代表文件可信和完整，不代表现实几何参数正确。

### 7.5 工具

提供 `calib_tool`：

```text
import      导入原始标定并校验
encrypt     生成加密标定文件
inspect     查看非敏感元数据
decrypt     受控解密，供离线工具使用
verify      校验完整性、格式和参数合法性
```

---

## 8. 渲染与 UI 设计

### 8.1 渲染后端

默认桌面跨平台实现可采用 GLFW + OpenGL。后续需要嵌入式 EGL/GLES 时新增后端插件，不修改核心数据协议。

渲染器只负责：

- 管理 GPU 上下文和资源；
- 使用标定生成的 mesh、LUT、纹理等数据；
- 绘制场景；
- 执行 `UiDrawList`；
- 将结果交给输出模块。

渲染器不负责解析标定文件，也不负责决定系统是否激活。

### 8.2 线程约束

- OpenGL 对象在固定渲染线程创建、使用和销毁；
- 其他线程不得直接操作该上下文；
- 插件停止前先停止产生新渲染任务；
- GPU 资源完全释放后才允许卸载渲染插件；
- 标定后台线程准备的数据通过明确任务提交给渲染线程。

### 8.3 多平台结果差异

Windows 与 Linux 的 GPU 驱动、栅格化和浮点结果可能存在细微差异：

- CPU 几何处理可做严格结果比较；
- GPU 图片使用容差、PSNR/SSIM 或关键区域检查；
- 不将 GPU 输出逐字节一致作为跨平台要求。

### 8.4 无窗口输出

`output_image` 用于：

- Linux 无显示环境；
- CI；
- 静态图黄金用例；
- 渲染故障时区分算法问题与窗口问题。

---

## 9. 日志与运行诊断

### 9.1 日志设计

日志为进程内基础设施，通过统一接口注入模块。

等级：

```text
TRACE / DEBUG / INFO / WARN / ERROR / FATAL
```

字段建议：

```text
wall_time
monotonic_time
level
thread_id
module_id
trace_id
frame_set_id
calibration_id
message
```

实现要求：

- 业务线程执行等级判断和轻量消息入队；
- 使用有界 MPSC 队列；
- 独立日志线程消费并写入；
- 支持控制台和滚动文件；
- 支持全局等级和模块级等级；
- `WARN/ERROR` 可唤醒写线程尽快处理；
- 正常退出前完成停止和 flush；
- 队列满时优先丢弃低等级日志，并累计丢弃数量；
- 不在每帧热路径输出高频率 INFO 日志。

“主链路绝不阻塞”“所有日志绝不丢失”“异常时磁盘立即写入”无法无条件同时满足，必须以溢出策略和持久化策略明确取舍。

### 9.2 启动摘要

启动时记录：

- AVM 版本、构建信息和平台；
- 生效配置摘要，敏感字段脱敏；
- 输入模式和输出模式；
- 插件名称、版本和 API 版本；
- 标定文件版本与 `calibration_id`；
- 渲染后端和关键运行参数。

### 9.3 运行指标

日志之外维护轻量内存指标：

```text
input_fps[camera]
frames_received
frames_dropped
frames_sync_timeout
latest_frame_age_ms
stitch_time_ms
render_time_ms
end_to_end_latency_ms
log_messages_dropped
current_calibration_id
current_state
plugin_health
```

指标可每秒输出摘要，或由调试 UI、诊断模块查询，避免逐帧打印。

---

## 10. 配置系统

### 10.1 基本规则

- 顶层包含 `config_version`；
- 启动时进行完整 Schema 校验；
- 重复 ID、角色冲突、依赖不支持和关键字段错误直接报错；
- 必需参数缺失时不得静默使用危险默认值；
- 配置路径有统一解析规则，不依赖启动时当前目录；
- 实时输入失败不静默切换到静态图；
- 密钥、流密码等敏感信息不明文写入普通配置和启动日志；
- 首版配置以启动只读为主，运行时更新能力逐项开放。

### 10.2 配置示例

```yaml
config_version: 1
plugin_dir: plugins

input:
  selected: input_static

modules:
  - id: input_static
    library: avm_input_static
    provides: input
    enabled: true
    required: true
    config:
      cameras:
        front: assets/front.png
        rear: assets/rear.png
        left: assets/left.png
        right: assets/right.png
      mode: loop
      repeat_fps: 10

  - id: input_live
    library: avm_input_ffmpeg
    provides: input
    enabled: false
    required: false
    config:
      uris:
        front: rtsp://example/front
        rear: rtsp://example/rear
        left: rtsp://example/left
        right: rtsp://example/right
      sync_tolerance_ms: 30
      input_timeout_ms: 300
      max_frame_age_ms: 300

  - id: state_machine
    library: avm_state_machine
    enabled: true
    required: true

  - id: calibration
    library: avm_calibration
    enabled: true
    required: true
    config:
      file: data/calibration/current.avmcal
      key_provider: env

  - id: stitch
    library: avm_stitch_cpu
    provides: stitcher
    enabled: true
    required: true
    depends_on: [calibration]

  - id: renderer
    library: avm_render_gl
    provides: renderer
    enabled: true
    required: true
    depends_on: [calibration, state_machine]

  - id: ui
    library: avm_ui_overlay
    enabled: true
    required: true
    depends_on: [state_machine]

outputs:
  window:
    enabled: true
  image:
    enabled: false
    path: output/avm.png

logging:
  level: info
  queue_size: 8192
  console: true
  file: data/logs/avm.log
  module_levels:
    render_gl: info
```

实时视频版本仅切换输入选择及启用对应模块，其余配置保持一致。

新增扩展模块示例：

```yaml
  - id: recorder
    library: avm_recorder
    enabled: true
    required: false
    depends_on: [stitch]
    config:
      output_dir: record
```

---

## 11. 插件化与独立替换

### 11.1 SDK 边界

`avm_sdk` 只包含稳定的公共接口和基础数据类型，不依赖：

- OpenCV；
- FFmpeg；
- OpenGL/GLFW；
- 加密库具体类型；
- 主程序内部实现。

模块实现可以单独依赖这些第三方库。

### 11.2 ABI 规则

插件使用统一 C 入口完成版本查询、创建和销毁，概念流程为：

```text
查询插件描述与 API 版本
→ 校验兼容性
→ Create
→ Configure
→ Initialize
→ Start
→ Stop
→ Destroy
→ 确认无代码和资源引用后卸载动态库
```

约束：

- 导出入口使用 `extern "C"`；
- 不将异常抛过插件边界；
- 跨边界避免直接传递 STL、OpenCV 对象和其他强编译器相关类型；
- 创建与销毁保持同一模块内配对；
- 校验 CPU 架构、API 版本、角色和构建环境；
- Windows 注意 Debug/Release、C++ Runtime 和编译器一致性；
- 模块配置 Schema 需独立版本化。

若未来需要长期兼容不同供应商的预编译插件，应进一步收敛为纯 C ABI；首版至少遵守以上约束。

### 11.3 独立构建目标

```text
avm
avm_input_static
avm_input_ffmpeg
avm_state_machine
avm_calibration
avm_stitch_cpu
avm_render_gl
avm_ui_overlay
avm_output_window
avm_output_image
```

模块验证方式：

1. 只构建目标插件；
2. 替换发布目录中的 DLL/SO；
3. 保持主程序和其他插件不变；
4. 重启 AVM；
5. 执行固定静态图用例和模块契约测试；
6. 记录插件版本和测试结果。

动态插件和静态链接模块可以共存。无动态加载需求或高集成发布场景，可使用同一模块源码静态注册。

### 11.4 不采用运行中热卸载作为首版能力

热卸载必须先完成：

```text
停止输入
→ 停止产生新任务
→ 排空或取消流水线
→ 释放帧与回调
→ 停止插件线程
→ 销毁 GPU 资源
→ Destroy 全部对象
→ 卸载动态库
```

任一条件不满足均可能导致崩溃，因此首版只支持进程重启替换。

---

## 12. 生命周期与线程模型

### 12.1 统一生命周期

```text
Create
→ Configure       校验配置
→ Initialize      分配资源，不启动数据生产
→ Start           启动线程、输入和处理
→ Stop            停止新数据和新任务
→ Destroy         释放资源
```

启动按依赖顺序执行，停止按相反顺序执行。任一必需模块初始化失败时，已初始化模块必须完整回滚。

### 12.2 推荐线程模型

| 执行上下文 | 主要职责 |
|---|---|
| 输入/解码线程 | 视频获取、解码、输入格式转换 |
| 处理线程 | 组帧后的投影、拼接和算法处理 |
| 渲染线程 | OpenGL 上下文、场景和 UI 绘制 |
| 后台任务线程 | 标定加载、LUT 准备、非实时文件工作 |
| 日志线程 | 日志队列消费与文件输出 |
| 主控制线程 | 启动、事件控制、退出协调 |

线程数量可根据性能合并。模块不得假设自己必然独占线程。

静态图调试模式可以使用单线程顺序执行：

```cpp
while (running) {
    FrameSet frames = input.next();
    ViewState view = state_machine.update(events, health);
    auto result = stitcher.process(frames, calibration_snapshot);
    auto draw_list = ui.build(view, health);
    renderer.draw(result, calibration_snapshot, view, draw_list);
    output.present();
}
```

该模式仅用于验证逻辑等价性，不代表实时模式的完整线程实现。

---

## 13. 跨平台构建与发布

### 13.1 构建基线

- C++17；
- CMake + CMake Presets；
- Visual Studio 直接打开 CMake 工程或生成解决方案；
- Linux 使用 Ninja/Make；
- 使用 vcpkg、Conan 或统一预编译包锁定第三方依赖版本。

示例：

```bash
# Windows
cmake -S . -B build/vs -G "Visual Studio 17 2022" -A x64
cmake --build build/vs --config RelWithDebInfo

# Linux
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/linux
```

### 13.1.1 Visual Studio 直接打开（免命令行）

仓库根目录提供 `AVM.sln`，克隆后可直接双击在 Visual Studio 2026 中打开并构建（`msvc/` 下为手写工程，无第三方依赖）：

- 工程划分与 CMake 一致：`avm_pal` → `avm_services` → `avm_runtime` → `avm`（`sdk` 为纯头文件不设工程）；
- 输出统一在 `bin/Debug|Release\`（中间文件在 `obj/`，均已 gitignore）；
- `avm` 工程的调试工作目录已设为仓库根目录，F5 直接运行即可找到 `configs/`、`data/`；
- 新增源文件：在对应 `msvc/*.vcxproj` 的 `ClCompile`/`ClInclude` 列表中添加相对路径条目；新增模块：复制一个现有 `.vcxproj` 修改 GUID 与源文件列表，并在 `AVM.sln` 中登记。

### 13.2 平台抽象

PAL 集中处理：

- 动态库加载与名称映射；
- 单调时钟、系统时间；
- 文件路径和原子替换；
- 线程命名等必要平台能力；
- 动态库后缀和目录差异。

业务模块不得散布 `#ifdef _WIN32`、Linux 专有序列和平台 API 调用。

### 13.3 发布要求

发布包至少包括：

```text
可执行程序
必需插件
第三方运行库
配置文件
shader 和 UI 资源
示例输入
标定工具说明
日志和输出目录说明
版本信息
```

重点处理：

- Windows DLL 搜索路径；
- Linux `RPATH/RUNPATH`；
- 从不同工作目录启动时的资源定位；
- Linux 文件名大小写；
- UTF-8 路径；
- FFmpeg 等第三方库的许可证和分发要求；
- 可选的 Windows minidump、Linux core dump 采集说明。

---

## 14. 测试与验收

### 14.1 测试分层

#### 单元测试

- 状态机状态转移和非法事件；
- 配置 Schema 与依赖校验；
- 标定格式、坐标和参数校验；
- 加解密往返、错误密钥、文件篡改和版本兼容；
- 帧缓冲引用计数与释放；
- 日志等级和队列溢出策略。

#### 模块契约测试

使用轻量 `module_test_host` 验证：

- API 版本；
- 配置错误处理；
- 完整生命周期；
- 重复 Start/Stop 的约定行为；
- 初始化失败回滚；
- Stop 后不再产生回调；
- 插件对象全部销毁。

#### 集成与黄金用例

- 固定四张图片；
- 固定标定文件；
- 固定配置；
- 输出中间阶段和最终图片；
- CPU 结果按严格几何指标验证；
- GPU 结果按容差或区域指标验证。

#### 故障注入

- 标定缺失、损坏、错误密钥；
- 标定与输入分辨率不匹配；
- 单路断流、四路断流；
- 输入持续失步；
- 必需和可选插件初始化失败；
- 日志队列溢出；
- 输出目录不可写；
- 插件停止和退出顺序异常。

#### 持续运行与性能

关注：

- 启动到首帧时间；
- 单帧拼接、渲染耗时；
- 端到端延迟 P95/P99；
- 最大帧龄；
- 丢帧与同步超时；
- 断流恢复时间；
- 标定更新卡顿；
- 长时间运行内存、句柄和线程数量稳定性。

具体阈值由目标硬件、输入分辨率和帧率确定后写入验收标准。

### 14.2 CI 建议

```text
Windows + MSVC
  → 编译、单元测试、静态图集成测试

Linux + GCC/Clang
  → 编译、单元测试、静态图集成测试、无窗口输出

Linux + ASan/UBSan
  → 核心逻辑、帧生命周期、模块生命周期测试
```

### 14.3 架构最小验收闭环

必须完成以下五个用例：

1. 同一源码分别在 Visual Studio 和 Linux 构建成功；
2. 使用固定四张图片和固定标定，在两个平台输出拼接图和 UI，并保存结果；
3. 仅将输入配置改为实时视频，下游业务代码零修改；
4. 只重编并替换 Stitcher 或 Renderer 插件，主程序不动，静态用例仍可运行；
5. 人为制造标定损坏、单路断流和插件初始化失败，系统行为符合异常矩阵，日志和指标可定位问题。

新增录像或诊断模块时，只增加插件与配置，不修改主程序，作为扩展性验收。

---

## 15. 安全设计

### 15.1 标定安全

- 使用认证加密；
- 密钥通过 KeyProvider 管理；
- 禁止源码硬编码统一量产密钥；
- 不在日志输出密钥和敏感参数；
- 标定更新保持原子性和可回滚性；
- 解密结果仍需完整业务校验。

### 15.2 插件安全

插件与主程序处于同一地址空间，具备相同进程权限，因此：

- 只加载受信任目录中的插件；
- 发布环境可增加版本、哈希或签名检查；
- 插件不等同于安全沙箱；
- 插件崩溃会导致 AVM 进程退出；
- 不可信第三方代码不得直接作为普通插件加载。

### 15.3 敏感配置

- RTSP 密码、密钥和令牌不明文输出；
- 生效配置摘要必须脱敏；
- 调试图片和录像是否包含敏感信息由发布策略明确。

---

## 16. 实施计划

### M1：静态图垂直链路

目标：

- 建立 SDK、配置、日志和 PAL；
- 确定标定文件及加密格式，避免后续返工；
- 完成静态四图输入；
- 完成标定加载、CPU 拼接、基础渲染、UI 和图片输出；
- Windows/Linux 均可运行；
- 建立第一组黄金用例。

### M2：插件化与替换验证

目标：

- 核心角色模块插件化；
- 完成 API 版本、依赖和生命周期检查；
- 完成严格配置校验；
- 提供 `module_test_host`；
- 验证只替换一个插件、主程序不重编；
- 完成 Windows/Linux 基本打包。

### M3：实时视频与健康管理

目标：

- 接入实时视频；
- 完成四路同步、超时、有界队列和丢帧策略；
- 完成 Active/Degraded/Fault 行为；
- 建立运行指标；
- 完成断流恢复和故障注入测试。

### M4：性能与发布加固

目标：

- 根据目标硬件建立性能基线；
- 优化内存分配、帧拷贝、GPU 资源和流水并行；
- 完善 CI、ASan/UBSan、持续运行测试；
- 完善标定更新与回滚；
- 完成发布包、版本报告、转储与诊断文档；
- 使用新增扩展模块验证配置化扩展能力。

---

## 17. 主要风险与应对

| 风险 | 影响 | 应对 |
|---|---|---|
| 插件 ABI 不稳定 | 单独替换后崩溃或行为异常 | 稳定 SDK、C 入口、版本检查、限制跨边界类型 |
| 模块停止顺序不清 | 退出崩溃、资源泄漏 | 统一生命周期、停止数据流后再销毁和卸载 |
| RTSP 时间基准不一致 | 四路无法可靠同步 | 记录时间戳来源、组帧窗口、接收时间和健康指标 |
| 使用过期帧维持画面 | 延时增大且故障不可见 | 最大帧龄、超时降级、禁止长期正常展示旧帧 |
| 标定只加密不校验 | 可信文件仍可能产生错误几何 | 增加 Schema、范围、坐标和分辨率匹配校验 |
| GPU 跨平台像素差异 | 黄金测试误报 | CPU 严格基线，GPU 使用容差或区域比较 |
| 通用事件总线承载图像 | 数据所有权和性能失控 | 数据面固定流水线，事件仅用于低频控制 |
| 首版支持热卸载 | 复杂度和崩溃风险显著增加 | 首版仅支持重启替换 |
| 第三方依赖进入 SDK | 模块构建和二进制兼容性耦合 | 第三方依赖限制在具体插件内部 |
| 密钥管理不足 | 加密形同虚设 | KeyProvider 抽象，按环境替换安全实现 |

---

## 18. 交付物与文档基线

除源码外，至少交付：

1. 《AVM 数据协议》：`Frame`、`FrameSet`、输出元信息、缓冲生命周期和时间基准；
2. 《模块 ABI 与生命周期规范》：插件入口、ABI 约束、启停顺序和错误处理；
3. 《配置 Schema》：版本、角色、依赖、输入、标定、日志和输出配置；
4. 《异常降级与验收矩阵》：故障行为、日志、健康状态和恢复条件；
5. 《标定数据与坐标规范》：单位、坐标系、模型、版本和运行时资源生成；
6. 静态图与实时视频示例配置；
7. `calib_tool` 和 `module_test_host`；
8. Windows/Linux 构建、发布和测试说明。

其中前四项是模块并行开发前必须冻结的基础规范；标定坐标与格式规范应在 M1 阶段同步确定。

---

## 19. 总结

本方案将 AVM 定义为一个 Windows/Linux 用户态单进程应用，内部采用固定核心流水线和模块化设计：

```text
统一输入
→ 标准 FrameSet
→ 标定驱动的投影拼接
→ 状态机驱动的视图与 UI
→ 可替换渲染和输出
```

通过以下机制满足工程要求：

- **CMake、PAL 和依赖隔离**保证跨平台共用代码；
- **静态图与实时视频归一化**保证下游逻辑一致；
- **不可变标定和状态快照**保证跨线程访问安全；
- **有界队列、超时和健康状态**保证实时链路行为可预测；
- **稳定 SDK 与角色插件**支持模块独立编译、替换和配置扩展；
- **异步分级日志和运行指标**保证问题可诊断且不阻塞主链路；
- **独立加密标定存储和工具链**保证标定文件可管理、可校验、可回滚；
- **静态黄金用例、契约测试和故障注入**保证架构能力可以被持续验证。

