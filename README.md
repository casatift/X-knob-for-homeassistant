# X-Knob for Home Assistant

基于 **ESPHome + LVGL 9.6 + 纯 ESP-IDF FOC 无刷电机力反馈** 打造的通用 [X-Knob](https://github.com/SmallPond/X-Knob) 智能家居旋钮固件与配套 **Home Assistant 自定义集成（`ha_round_panel`）**。

**一套通用固件 + 向导式 HA 集成**：固件本身不写死任何房间或实体，刷入后通过手机配网或串口配网接入局域网，在 Home Assistant UI 中按房间勾选场景、照明、窗帘和空气设备即可动态下发到旋钮，实现开箱即用。

---

## 核心特性

- **通用化架构（固件与业务解耦）**
  - 旋钮端仅实现通用状态机、LVGL 极简工业风 UI 与 FOC 电机手感，所有房间与设备清单由 HA 集成通过 ESPHome 原生 API 实时同步。
  - 支持 **Captive Portal 热点配网**、**Improv Serial 串口配网**、**本地离线 Web 配置界面**（`http://<设备IP>/`）以及 **OTA 无线升级**。
  - 更换 Wi-Fi 或迁移到另一台 HA 实例无需重新编译固件。

- **纯 ESP-IDF FOC 无刷电机力反馈（Core 1 1000 Hz 独立闭环）**
  - 内置 3-PWM SpaceVectorPWM 驱动 + MT6701 SPI3 磁编码器闭环控制，自动校准零偏与相序方向，静止死区 + 速度阻尼抑制自激抖动。
  - 不同控制页面自动切换物理手感：
    - **菜单 / 房间 / 设备列表**：无限循环刻度（`24°/格`，轻脆棘轮感，无终点限位）
    - **亮度 / 窗帘**：`1%` 步进（`101` 格，细密微刻度 + 两端 `4.8V` 硬限位墙）
    - **色温**：`50K` 步进（`2700K ~ 6500K`，`77` 格 + 硬限位）
    - **空调温度**：`1°C` 步进（`16°C ~ 30°C`，`15` 格，清脆刻度 + 硬限位）
    - **纯开关设备**：双稳态 `60°` 拨动开关感（过中点自动吸附翻转）
    - **按键震动确认**：零位移高频微脉冲（`3~4ms`），按下/返回确认不带动旋钮偏转。

- **极简工业风圆形 UI（240×240 LVGL 9.6 + 8 颗 WS2812B 环形氛围灯）**
  - **待机时钟**：`Bahnschrift` DIN 工业字体 + 60 刻度极简表盘 + 底部房间与环境传感器信息；息屏保持 `35%` 可读背光。
  - **导航页面**：柔和同心光晕 + 56px MDI 图标 + 圆点指示器，单设备分类可直达控制页，支持循环滚动。
  - **照明控制**：
    - 亮度页：全屏铺满当前色温光晕并随亮度实时明暗变化，极简大号数字 + `%`；单击秒切开关（开灯自动恢复上次亮度）。
    - 色温页（双击切换）：全屏实时呈现 `2700K ~ 6500K` 开尔文光谱。
  - **窗帘控制**：双开模拟布帘动画（每侧 4 道立体褶皱，`0%` 完全无缝闭合 → `100%` 敞开），窗外根据昼夜（`06:00–18:00` / `18:00–06:00`）呈现渐变晴空太阳或星空弯月。
  - **空调控制**：
    - 关机进入：直接旋转选择模式（制冷 / 制热 / 除湿 / 送风 / 自动），单击执行并自动进入调温。
    - 开机进入：旋转直接 `1°C` 步进调温；单击切回模式选择；双击进入风速调节（4 档风速柱状指示），再双击回到温度。
  - **防抖下发与顺滑调节**：旋转停止 `450ms` 后才向 HA 发送最终目标值；详情页停留期间屏蔽 HA 中间态回弹，退出详情页后自动恢复同步。
  - **设备设置菜单**：待机时钟界面长按进入，内置 **重启** 与 **同步** 功能。

- **Home Assistant 向导式集成（`ha_round_panel`）**
  - 支持 HACS 自定义仓库一键安装。
  - 图形化配置流（ConfigFlow & OptionsFlow）：按房间增删改排序，自动去除实体名称中的房间前缀。
  - **场景自动展开**：除 `scene.*` / `script.*` 外，支持勾选 `input_select.*` / `select.*`，自动将其下拉选项展开为可旋钮选择的场景项。
  - 跨品牌空调风速映射、原生开尔文色温（`color_temp_kelvin`）支持、严格顺序房间同步。

---

## 交互操作一览

| 当前界面 | 旋转 | 单击 | 双击 | 长按（`≥ 650ms`） |
| --- | --- | --- | --- | --- |
| **待机时钟** | 唤醒进入当前房间一级菜单 | 唤醒进入一级菜单 | — | 进入设备设置（重启 / 同步） |
| **一级分类菜单** | 循环切换：房间 / 场景 / 照明 / 窗帘 / 空气 | 进入所选分类（若仅 1 个设备则直达控制页） | — | 返回待机时钟 |
| **房间选择列表** | 循环预览房间（自动停留在选择界面） | 确认切换至该房间 | — | 返回一级菜单 |
| **设备 / 场景列表** | 循环切换设备或场景 | 执行场景 / 进入设备控制页 | — | 返回一级菜单 |
| **照明（亮度 / 色温）** | `1%` 亮度 / `50K` 色温调节 | 开关灯（立即响应） | 亮度 ↔ 色温切换 | 返回上级列表 |
| **窗帘** | `1%` 开合位置调节 | 打开 / 关闭切换 | — | 返回上级列表 |
| **空调（关机）** | 循环选择运行模式 | 执行所选模式并进入调温 | — | 返回上级列表 |
| **空调（开机调温）** | `1°C` 温度调节（`16~30°C`） | 切换运行模式（含关机） | 温度 ↔ 风速切换 | 返回上级列表 |
| **空调（风速）** | 切换风速档位 | — | 返回温度调节 | 返回上级列表 |
| **设备设置** | 切换「重启 / 同步」 | 执行对应操作 | — | 返回待机时钟 |

---

## 硬件规格与引脚映射

目标硬件为开源 **X-Knob**（ESP32-S3，16MB Flash，8MB PSRAM，GC9A01 1.28 寸 240×240 圆形 LCD，MT6701 磁编码器，2804 无刷电机，8 颗 WS2812B 环形灯）：

| 模块 | 信号 | GPIO | 说明 |
| --- | --- | --- | --- |
| **电源自锁** | `POWER_LATCH` / `PWR_EN` | `GPIO7` (LOW) / `GPIO18` (HIGH) | 上电即刻锁存供电 |
| **GC9A01 屏幕** | `MOSI` / `CLK` / `CS` / `DC` / `RST` / `BL` | `GPIO12` / `13` / `14` / `11` / `10` / `21` | SPI2 `80 MHz`，LEDC PWM 背光 |
| **FOC 无刷电机** | `U` / `V` / `W` (`3-PWM`) | `GPIO17` / `16` / `15` | LEDC Timer1 Ch4/5/6，7 对极 |
| **MT6701 编码器** | `MISO` / `SCLK` / `CS` | `GPIO1` / `2` / `42` | SPI3 14-bit 磁角度采样 |
| **按压按键** | `PUSH_BTN` | `GPIO5` | 低电平有效，支持单击/双击/长按 |
| **WS2812B 灯环** | `DATA` | `GPIO38` | 8 颗灯珠，`GRB` 顺序 |

---

## 快速开始

### 1. 安装 Home Assistant 集成

#### 方式 A：通过 HACS 安装（推荐）
1. 打开 Home Assistant → **HACS** → 右上角菜单 → **自定义存储库（Custom repositories）**。
2. 仓库地址填入：`https://github.com/casatift/X-knob-for-homeassistant`，类别选择 **Integration（集成）**。
3. 下载 **X-Knob / HA Round Panel** 后重启 Home Assistant。

#### 方式 B：手动安装
将本仓库的 `custom_components/ha_round_panel/` 整个文件夹复制到 Home Assistant 配置目录的 `/config/custom_components/ha_round_panel/`，然后重启 Home Assistant。

---

### 2. 编译并刷入 X-Knob 固件

#### 环境要求
- Python 3.11+ 与 **ESPHome**（推荐 `2026.x` 及以上，内置 LVGL 9.6 支持与 ESP-IDF 5.5）

#### 第一步：准备字体资源
由于 Windows 系统字体受版权保护，本仓库不直接包含 `.ttf` 文件。在 Windows 上运行一键准备脚本即可：

```powershell
powershell -ExecutionPolicy Bypass -File .\firmware\prepare_fonts.ps1
```

Linux / macOS 用户请参阅 [`firmware/assets/README.md`](firmware/assets/README.md)。

#### 第二步：编译并刷入
通过 USB-C 连接 X-Knob 到电脑，运行：

```powershell
# 自动识别 COM 口编译并刷入
powershell -ExecutionPolicy Bypass -File .\firmware\flash.ps1

# 或指定串口
powershell -ExecutionPolicy Bypass -File .\firmware\flash.ps1 -Port COM4

# 仅编译不刷机
powershell -ExecutionPolicy Bypass -File .\firmware\flash.ps1 -CompileOnly
```

或直接使用 ESPHome CLI：

```bash
esphome run firmware/x-knob.yaml
```

---

### 3. 配网与接入 Home Assistant

1. **首次配网**：
   - 刷机完成后，若当前无已保存的 Wi-Fi，设备会在 15 秒后自动开启热点 **`X-Knob 旋钮-Setup`**。
   - 手机连接该热点，在弹出的配网页面选择家庭 Wi-Fi 并输入密码（也可通过浏览器访问 ESPHome Web Tools 使用 Improv Serial 串口配网）。
2. **添加 ESPHome 设备**：
   - 连网后，Home Assistant 会自动发现 `X-Knob 旋钮`（或手动在「设置 → 设备与服务 → 添加集成 → ESPHome」中输入旋钮 IP 添加）。
3. **配置房间与设备（向导式）**：
   - 在「设置 → 设备与服务 → 添加集成」中搜索 **`X-Knob / HA Round Panel`**。
   - 填写设备名（默认 `x-knob`），随后按向导依次添加房间并勾选该房间的 **场景（含 `input_select`/`select`）**、**照明**、**窗帘**、**空气（空调/风扇）** 以及待机时钟展示的传感器。
   - 提交后旋钮立即同步并可使用；随时可点击集成的 **配置（Configure）** 按钮调整房间顺序、增删设备。

---

### 4. 更换 Wi-Fi / 迁移到另一台 HA（无需重刷固件）

1. 带到新环境通电后，因原 Wi-Fi 不存在，等待 15 秒自动弹出热点 `X-Knob 旋钮-Setup`，手机连入配置新 Wi-Fi。
2. 连入新网络后，可在浏览器访问 **`http://<旋钮新IP>/`** 打开内置离线 Web 控制台查看状态或执行远程重启。
3. 在目标 Home Assistant 中添加该 ESPHome 设备并配置 `X-Knob / HA Round Panel` 集成即可。

---

## 仓库目录结构

```text
X-knob-for-homeassistant/
├── README.md                              # 项目说明文档
├── LICENSE                                # MIT 开源协议
├── hacs.json                              # HACS 自定义仓库清单
├── custom_components/
│   └── ha_round_panel/                    # Home Assistant 自定义集成
│       ├── __init__.py
│       ├── bridge.py                      # 协议桥接、状态同步、场景展开、跨品牌空调映射
│       ├── config_flow.py                 # 向导式房间/实体配置流与选项流
│       ├── const.py
│       ├── manifest.json
│       ├── strings.json
│       └── translations/
│           ├── en.json
│           └── zh-Hans.json
├── firmware/
│   ├── x-knob.yaml                        # ESPHome + LVGL 9.6 主固件配置
│   ├── includes/
│   │   ├── xknob_motor.h                  # 纯 ESP-IDF FOC 3-PWM + MT6701 电机力反馈引擎
│   │   └── xknob_state.h                  # 旋钮 UI 状态机、色温光谱与空调子模式逻辑
│   ├── assets/
│   │   └── README.md                      # 字体准备说明
│   ├── prepare_fonts.ps1                  # Windows 字体一键准备脚本
│   └── flash.ps1                          # 通用编译与刷机脚本
└── tests/
    └── test_bridge_and_flow.py            # 集成桥接与状态分类单元测试
```

---

## 本地运行单元测试

无需真实 Home Assistant 或硬件，可直接验证集成桥接逻辑：

```bash
python -m unittest discover -s tests -v
```

---

## 致谢

- 硬件设计与无刷旋钮交互灵感源自开源项目 [SmallPond/X-Knob](https://github.com/SmallPond/X-Knob)。
- 基于 [ESPHome](https://esphome.io/)、[LVGL](https://lvgl.io/) 与 [Home Assistant](https://www.home-assistant.io/) 构建。
