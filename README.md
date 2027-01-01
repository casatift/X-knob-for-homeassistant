# X-Knob & 1.28" Round Touch Panel for Home Assistant

基于 **ESPHome + LVGL 9.6** 打造的极简工业风智能家居圆屏控制方案，一套通用 **Home Assistant 自定义集成（`ha_round_panel`）** 同时支持两款 1.28 寸 240×240 圆形硬件：

1. **[X-Knob / Super Dial（ESP32-S3 无刷电机力反馈旋钮）](firmware/)** —— 纯 ESP-IDF FOC 1000Hz 闭环力反馈 + 3,755 国标一级常用字库（`8MB` 分区）。
2. **[ESP32-2424S012C（ESP32-C3 1.28 寸圆形触摸屏）](firmware-touch/)** —— 原生触控手势（1:1 跟手列表拖动、全屏左右滑切子页、最底边上滑返回、平滑滑动动画）+ 2,000 常用字库（`4MB` 双 OTA 分区）。

**一套通用固件 + 向导式 HA 集成**：固件本身不写死任何房间或实体，刷入后通过手机热点或串口配网接入局域网，每台自动附带 MAC 后缀零冲突共存，在 Home Assistant UI 中按房间勾选设备并可自定义旋钮显示短名，保存后 1 秒热更新上屏，开箱即用。

---

## 目前支持的 Home Assistant 设备与实体类型

| 分类 | 支持的 HA 域 / 设备类型 | 支持的能力与交互特性 |
| --- | --- | --- |
| **场景** | `scene.*`、`script.*` | 滚轮列表选择，单击立即触发执行（带成功提示与触觉确认） |
| **场景（下拉选择器展开）** | `input_select.*`、`select.*` | 集成自动将其下拉选项展开为独立场景项，旋转选择、单击切换对应选项 |
| **照明 · 纯开关灯 / 开关** | `light.*`（仅 `onoff`）、`switch.*`、`input_boolean.*` | 60° 双稳态物理拨动开关手感，左右旋转或单击瞬间切换开/关，顶部 `-30°/+30°` 限位短线与吸附亮点 |
| **照明 · 单调光灯** | `light.*`（支持 `brightness`） | SmartKnob 黑底水平液面，`1%` 步进微刻度 + 硬限位，单击秒切开关（开灯自动恢复上次亮度） |
| **照明 · 双色温灯** | `light.*`（支持 `color_temp`） | 亮度液面 + **双击切换色温**；**自动跟随每盏灯在 HA 中的实际 `min/max_color_temp_kelvin`**（支持 `2000K ~ 9000K`），全屏真实黑体色温 + 自动黑白高对比数字 |
| **照明 · RGB / 全彩灯** | `light.*`（支持 `hs` / `rgb` / `rgbw` / `rgbww` / `xy`） | 亮度液面实时呈现当前 RGB 色；**双击进入 360° 无限循环彩虹色相环**（18 段无缝彩虹外环 + 中央发光色球 + 底座灯环同步）；若同时支持色温，双击按 **亮度 → 色温 → 色彩** 循环切换 |
| **窗帘 · 普通开合窗帘** | `cover.*`（支持 `current_position`） | 纯黑底 + 天蓝水平液面（零撕裂），`1%` 步进微刻度 + 硬限位，单击停止 |
| **窗帘 · 百叶帘（含倾角）** | `cover.*`（支持 `SET_TILT_POSITION` / `current_tilt_position`） | 默认上下拉位置（帘身实时呈现当前叶片角度），**双击切换叶片角度**（`0%` 与 `100%` 均全遮、`50%` 水平全开，上下沿高光线区分翻转方向，数值 `0~100%` 与 HA 一致） |
| **环境 · 空调** | `climate.*` | HomeKit 极细圆弧（`2px/3px`）+ 零汉字工业风；关机进入先选模式，开机默认 `1°C` 调温（`16~30°C`），室温旁显示模式小图标；单击切模式（制冷雪花 / 制热太阳 / 除湿水滴 / 送风风纹 / `AUTO` / 关机），双击切风速（顺时针 `AUTO → 低 → 中 → 高`）；**送风模式自动直达风速调节**，跨品牌自动匹配风速档位 |
| **环境 · 除湿机 / 加湿器** | `humidifier.*` | 独立 HomeKit 极细圆弧；**自动跟随实体 `min_humidity~max_humidity`**（如 `30~70%`）1% 步进调湿 + 硬限位，底部显示水滴图标与室内实时湿度；单击开/关，**双击切换运行模式**（如智能模式 / 睡眠 / 干衣模式，自动中文化常见英文模式名） |
| **环境 · 风扇 / 新风 / 净化器** | `fan.*` | 与空调统一的 HomeKit 极细圆弧；旋转按实体 `percentage_step` 自动适配无级 `1%` 或多档位步进（`0%` 关机、拧起开机），单击开/关；若设备支持 `preset_modes`（如自动/睡眠/最爱），**双击进入预设模式选择** |
| **待机时钟传感器** | `sensor.*`（最多 4 个） | 待机表盘居中时间正下方实时显示（每 2 个一页、**每 5 秒自动轮播**，完整支持 `°C`、`%`、`ppm`、`µg/m³`、`W`、`hPa`、`lx` 等常见单位），外圈 `1px` 极细暗环配每秒走动的冰蓝时间圆点 |
| **人在雷达自动切房** | `binary_sensor.*`、`input_boolean.*` | 每个房间可绑定人体/存在传感器，`off → on` 时自动将面板切到该房间；支持全局「手动操作防抢房冷却（默认 60s）」 |

---

## 核心特性

- **极简工业风 UI（240×240 LVGL 9.6 + `20MHz` 省电 SPI + Lucide 全套细线图标 + 3,755 国标一级常用字库）**
  - **第 1 页 · 待机时钟**：纯黑圆屏 + `1px` 极细暗环 + 冰蓝实时秒点 + `Bahnschrift` DIN 居中时间 + 紧贴下方传感器。
  - **第 2 页 · 一级分类 & 二级滚轮**：一级分类纯 `72px` Lucide 细线大图标（零文字）；二级列表（房间 / 场景 / 照明 / 窗帘 / 环境）采用**顶部小图标 + 微软雅黑 4 行有边界滚轮**（首项上方留空、末项下方留空 + 首尾机械硬限位），触发场景时顶部图标纯白高亮与外圈细环脉冲确认（无突兀弹窗）。
  - **第 3~6 页 · 设备控制**：亮度与普通窗帘采用 SmartKnob 零撕裂水平液面 + 12 点短线 + 60Hz 实时跟手外圈圆点；双色温采用全屏真实黑体色温；RGB 采用 360° 彩虹色相环；纯开关采用 60° 双稳态物理限位；空调与风扇/新风/净化器采用 HomeKit 极细圆弧。
  - **第 7 页 · 设备设置（待机长按进入）**：纯大图标三项 —— **重启**（橙色旋转箭头）/ **同步**（冰蓝双向同步）/ **关机**（红色电源图标）。关机后支持电池供电真断电与 USB 深度休眠，**按一下旋钮本体即可开机唤醒**。

- **纯 ESP-IDF FOC 无刷电机力反馈（Core 1 1000 Hz 独立闭环）**
  - 3-PWM SpaceVectorPWM + MT6701 SPI3 磁编码器闭环控制；开机自动等待按键松开及电源稳定后校准电角度，并校验实际转角防止误校准狂转。
  - 针对不同设备自动切换 8 种手感（`6°` 紧致机械棘轮菜单与列表刻度、`8°` 待机旋转唤醒咔哒反馈、`1%` 细密微刻度 + 电池安全 `2.8V` 硬限位墙、动态色温刻度、`6°` 空调刻度、60° 双稳态拨动开关、360° 丝滑色相环、零位移按压微震动确认）。
  - **防抖下发**：旋转停止 `450ms` 后才向 HA 发送最终值，详情页停留期间屏蔽 HA 中间态回弹，调节丝滑跟手。

- **Home Assistant 向导式集成（`ha_round_panel`）**
  - 支持 HACS 自定义仓库一键安装；**原生支持多台 X-Knob 共存**（固件自动附带 MAC 后 6 位后缀 `x-knob-xxxxxx`，集成配置页自动扫描在线旋钮并提供下拉选择）。
  - 图形化配置流（ConfigFlow & OptionsFlow）：按房间增删改排序、自动去房间前缀、**「自定义实体显示名」**（仅改旋钮端短名，不改动 HA 原始实体名）、**「默认直达实体」**（待机单击直达高频设备）、**「人在雷达自动切房」**、`input_select`/`select` 场景展开、热更新无需重编译固件。
  - **多家庭 NVS 多 Wi-Fi 自动切换（最多记忆 5 组）**：设备本地 NVS 自动记住连过的多个家庭 Wi-Fi，带到哪个家开机自动联网并接入当地 HA 拉取对应房间与设备；可在集成的 **「管理设备 Wi-Fi（多家庭切换）」** 中直接查看、提前添加备用 Wi-Fi、删除指定或清空全部（密码直发设备 NVS，不落盘 HA 配置）。

---

## 交互操作一览

| 当前界面 | 旋转 | 单击 | 双击 | 长按（`≥ 500ms`） |
| --- | --- | --- | --- | --- |
| **待机时钟** | 唤醒（`8°` + 咔哒反馈）进入一级菜单 | 直达当前房间**默认高频实体**（未设则进一级菜单） | 唤醒进入一级菜单 | 进入设备设置（重启 / 同步 / 关机） |
| **一级分类（纯图标）** | 循环切换：房间 / 场景 / 照明 / 窗帘 / 环境 | 进入所选分类（仅 1 个设备直达控制页） | — | 返回待机时钟 |
| **二级滚轮列表** | 有边界滚动预览（首尾硬限位不循环） | 确认切换房间 / 执行场景 / 进入控制页 | — | 返回一级菜单 |
| **照明（亮度 / 色温 / RGB）** | `1%` 亮度 / `50K` 色温 / `5°` 无限色相 | 开关灯（立即响应） | 亮度 ↔ 色温 ↔ 色彩循环切换 | 返回上级列表 |
| **纯开关（ON / OFF）** | 60° 双稳态左右拨动切换 | 切换开 / 关 | — | 返回上级列表 |
| **普通窗帘** | `1%` 开合位置调节 | 停止窗帘 | — | 返回上级列表 |
| **百叶帘** | `1%` 上下拉 / `1%` 叶片角度调节 | 停止窗帘 | 上下拉 ↔ 叶片角度切换 | 返回上级列表 |
| **空调（关机）** | 循环选择模式 | 执行模式并进入调温（送风直达风速） | — | 返回上级列表 |
| **空调（开机调温）** | `1°C` 调温（`16~30°C`） | 切换运行模式（含关机） | 温度 ↔ 风速切换 | 返回上级列表 |
| **空调（风速 / 送风）** | 顺时针切换风速（AUTO → 低 → 中 → 高） | 送风模式下切回模式选择 | 非送风模式切回温度 | 返回上级列表 |
| **除湿机 / 加湿器** | 按实体范围 `1%` 调目标湿度（自动开机） | 开 / 关切换（模式页确认模式） | 切换运行模式（智能 / 睡眠 / 干衣等） | 返回上级列表 |
| **风扇 / 新风 / 净化器** | 按实体步进调速（`0%` 关机） | 开 / 关切换（预设页确认预设） | 若支持 `preset_modes` 则切换预设页 | 返回上级列表 |
| **设备设置（纯图标）** | 循环切换：重启 / 同步 / 关机 | 执行对应操作（关机后按压旋钮开机） | — | 返回待机时钟 |

### 触摸屏版（`ESP32-2424S012C`）手势一览
- **待机时钟**：轻点直达当前房间**默认高频实体**（未设则进一级分类）；滑动进入一级分类；长按 `0.75s` 进入设置（重启 / 同步 / 息屏休眠）。
- **一级分类 & 设置**：左右滑切大图标（带左右滑动动画），轻点进入/执行。
- **二级列表**：1:1 实时跟手上下拖动（有边界不循环 + 首尾橡皮筋回弹），轻点正中项确认/触发，轻点上下项步进。
- **控制页**：全屏上下拖动调节亮度 / 色温 / 窗帘 / 百叶帘 / 空调温度 / 湿度 / 风速（松手等 `200ms` 精准下发）；全屏任意位置**左右滑**切换子模式（亮度 ↔ 色温 ↔ RGB、百叶帘升降 ↔ 倾角、空调**左滑调模式/开关、右滑调风速**、除湿机/风扇左滑选预设）；RGB 页轻点或沿外圈彩虹环滑动选色；单击中心开关灯/停窗帘。
- **全局返回**：所有非时钟页**从最底边（`y >= 205`）向上滑**返回上一级。

---

## 硬件规格与引脚映射

目标硬件为开源 **Super Dial / X-Knob**（ESP32-S3，16MB Flash，8MB PSRAM，GC9A01A 1.28 寸 240×240 圆形 LCD，MT6701 磁编码器，3205/2804 无刷电机，8 颗 WS2812B 环形灯）：

| 模块 | 信号 | GPIO | 说明 |
| --- | --- | --- | --- |
| **电源自锁 / 关机** | `BATTERY_OFF` / `ON_OFF` | `GPIO7` / `GPIO18` | 上电锁存，关机双脉冲断电 + `GPIO5` 唤醒 |
| **GC9A01A 屏幕** | `MOSI` / `CLK` / `CS` / `DC` / `RST` / `BL` | `GPIO11` / `12` / `10` / `14` / `9` / `13` | SPI2 `20 MHz`（省电无撕裂），LEDC PWM 背光 |
| **FOC 无刷电机** | `U` / `V` / `W` (`3-PWM`) | `GPIO17` / `16` / `15` | LEDC Timer1 Ch4/5/6，7 对极 |
| **MT6701 编码器** | `MISO` / `SCLK` / `CS` | `GPIO1` / `2` / `42` | SPI3 14-bit 磁角度采样 |
| **按压按键** | `PUSH_BTN` | `GPIO5` | 低电平有效，支持单击/双击/长按及关机唤醒 |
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

### 2. 刷入 X-Knob 固件

#### 方式 A：下载预编译固件直刷（免环境、最简单，推荐）
直接前往本仓库 [**Releases 页面**](https://github.com/casatift/X-knob-for-homeassistant/releases/latest) 按你的硬件下载对应预编译通用固件（不含任何个人 Wi-Fi 信息，支持多台零冲突，刷完自动配网）：

| 硬件型号 | USB 首次直刷完整镜像（地址 `0x0`） | Web / OTA 升级包 |
| --- | --- | --- |
| **X-Knob（ESP32-S3 旋钮）** | `x-knob-v1.4.0-factory.bin`（`8MB` 分区 + 3,755 字） | `x-knob-v1.4.0-ota.bin` |
| **ESP32-2424S012C（ESP32-C3 触摸圆屏）** | `round-panel-touch-v1.4.0-factory.bin`（`4MB` 双 OTA + 2,000 字） | `round-panel-touch-v1.4.0-ota.bin` |

**USB 首次刷入方法（任选其一）：**
1. **浏览器一键刷机（推荐）**：用 Chrome / Edge 打开 [ESPHome Web](https://web.esphome.io/) 或 [Espressif ESP Launchpad](https://espressif.github.io/esptool-js/)，USB-C 连接设备 → 选择对应 COM 口 → 偏移地址填 `0x0` → 选择对应的 `*-factory.bin` 刷入即可。
2. **命令行 `esptool` 刷入**：
   ```bash
   # X-Knob (ESP32-S3)
   esptool --chip esp32s3 --port COM4 --baud 460800 write_flash 0x0 x-knob-v1.4.0-factory.bin

   # ESP32-2424S012C 圆形触摸屏 (ESP32-C3)
   esptool --chip esp32c3 --port COM5 --baud 460800 write_flash 0x0 round-panel-touch-v1.4.0-factory.bin
   ```

---

#### 方式 B：自行从源码编译刷入

##### 环境要求
- Python 3.11+ 与 **ESPHome**（推荐 `2026.x` 及以上，内置 LVGL 9.6 支持与 ESP-IDF 5.5）

##### 第一步：准备字体资源
由于 Windows 系统字体受版权保护，本仓库不直接包含 `.ttf` 文件。在 Windows 上运行一键准备脚本即可自动提取微软雅黑 `msyh.ttf`、复制 `bahnschrift.ttf` 并下载开源细线图标 `lucide.ttf`：

```powershell
powershell -ExecutionPolicy Bypass -File .\firmware\prepare_fonts.ps1
```

Linux / macOS 用户请参阅 [`firmware/assets/README.md`](firmware/assets/README.md)。

##### 第二步：编译并刷入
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

1. **首次配网**：刷机后若无已保存 Wi-Fi，15 秒后自动开启热点 **`X-Knob 旋钮-Setup`**，手机连入完成配网（也支持 Improv Serial 串口配网）。
2. **添加 ESPHome 设备并开启控制权限（重要！）**：Home Assistant 自动发现 `x-knob-xxxxxx` / `round-panel-xxxxxx` 后点击添加；随后进入该 ESPHome 设备的 **「配置（Configure）」**，**务必勾选「允许设备执行 Home Assistant 操作（Allow the device to perform Home Assistant actions）」**，否则只能显示状态、无法反控设备！
3. **向导式配置房间与设备**：在「设置 → 设备与服务 → 添加集成」中搜索 **`HA Round Panel`**，在下拉框直接选中在线设备，进入「配置」按房间勾选场景、照明、窗帘与环境设备，并可在 **「自定义实体显示名」** 中随时修改屏幕上显示的短名。
4. **多家庭切换 / 更换 Wi-Fi**：支持在集成的 **「管理设备 Wi-Fi（多家庭切换）」** 中直接添加、删除或清空最多 5 组 Wi-Fi；也可带到新环境通电等待 15 秒弹出热点配网（新 Wi-Fi 自动追加记忆，不会覆盖原有家庭 Wi-Fi）。连网后可访问 **`http://<旋钮IP>/`** 打开离线 Web 控制台。

---

## 本地运行单元测试

```bash
python -m unittest discover -s tests -v
```

---

## 致谢

- 开源概念与交互灵感源自 [scottbez1/smartknob](https://github.com/scottbez1/smartknob)。
- 开源直筒硬件底版源自 [Super Dial 电机旋钮屏](https://oshwhub.com/45coll/a2fff3c71f5d4de2b899c64b152d3da5) 及 [SmallPond/X-Knob](https://github.com/SmallPond/X-Knob)。
- 极简细线矢量图标源自 [Lucide Icons](https://lucide.dev/)。
- 基于 [ESPHome](https://esphome.io/)、[LVGL](https://lvgl.io/) 与 [Home Assistant](https://www.home-assistant.io/) 构建。
