#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ha_round_panel {

static constexpr int MAX_CATS = 4;            // 1=场景, 2=照明, 3=窗帘, 4=环境
static constexpr int MAX_ITEMS_PER_CAT = 12;

static constexpr int CT_MIN_K = 2000;
static constexpr int CT_MAX_K = 9000;
static constexpr int CT_STEP_K = 50;
static constexpr int TEMP_MIN_X10 = 160; // 16 C
static constexpr int TEMP_MAX_X10 = 300; // 30 C

enum ScreenMode : int {
  SCR_CLOCK = 0,
  SCR_CAT = 1,
  SCR_LIST = 2,
  SCR_DETAIL = 3,
  SCR_SETTINGS = 4,
};

static constexpr int kSettingsCount = 3;  // 0=Restart, 1=Sync, 2=Sleep

enum CtrlType : int {
  CTRL_SCENE = 0,
  CTRL_TOGGLE = 1,
  CTRL_DIMMER = 2,
  CTRL_DIMMER_CT = 3,
  CTRL_COVER = 4,
  CTRL_CLIMATE = 5,
  CTRL_FAN = 6,
  CTRL_DIMMER_RGB = 7,
  CTRL_DIMMER_CT_RGB = 8,
  CTRL_COVER_TILT = 9,
  CTRL_HUMIDIFIER = 10,
};

enum LightSubmode : int {
  LIGHT_SUB_BRI = 0,
  LIGHT_SUB_CT = 1,
  LIGHT_SUB_HUE = 2,
};

enum ClimateSubmode : int {
  CLIMATE_SUB_TEMP = 0,
  CLIMATE_SUB_FAN = 1,
  CLIMATE_SUB_MODE = 2,
};

enum TouchAxis : int {
  AXIS_NONE = 0,
  AXIS_H = 1,
  AXIS_V = 2,
  AXIS_ARC = 3,
  AXIS_HUE = 4,
  AXIS_BACK = 5,
};

static constexpr int kClimateModeCount = 6;
static constexpr const char *kClimateModeIds[kClimateModeCount] = {
    "cool", "heat", "auto", "dry", "fan_only", "off"};
static constexpr const char *kClimateModeLabels[kClimateModeCount] = {
    "制冷", "制热", "自动", "除湿", "送风", "关闭"};

static constexpr int kClimateFanCount = 4;
static constexpr const char *kClimateFanIds[kClimateFanCount] = {
    "auto", "low", "medium", "high"};

struct PanelItem {
  bool valid = false;
  std::string item_id;
  std::string name;
  std::string icon;
  int ctrl_type = CTRL_TOGGLE;
  bool is_on = false;
  int value = 0;          // Brightness 0..100 / Cover 0..100 / Temp x10 / Fan 0..100 / Humidity
  int last_on_value = 80;
  int aux_value = 0;      // CT Kelvin / Hue / Cover Tilt / Indoor Temp x10 / Indoor Humidity / Fan step
  int ct_min_k = 2700;
  int ct_max_k = 6500;
  int hue = 30;
  int fan_step = 1;
  int hum_min = 30;
  int hum_max = 80;
  std::string fan_preset;
  std::vector<std::string> fan_presets;
  std::string mode_text;
};

struct RoundPanelState {
  ScreenMode screen = SCR_CLOCK;

  std::string room_id;
  std::string room_name = "未连接";
  int room_index = 0;
  int room_count = 1;
  int room_preview_idx = 0;
  std::vector<std::string> room_names;
  std::string clock_line1 = "等待HA同步...";
  std::string default_item_id;

  int idle_timeout_s = 25;
  int sleep_timeout_s = 60;
  int active_brightness_pct = 85;
  int dim_brightness_pct = 25;
  uint32_t last_activity_ms = 0;
  bool is_sleeping = false;

  PanelItem items[MAX_CATS][MAX_ITEMS_PER_CAT];
  int item_counts[MAX_CATS] = {0, 0, 0, 0};

  std::vector<int> active_rows;
  int cat_cursor = 0;
  int current_row = 1;
  int row_item_idx[5] = {0, 0, 0, 0, 0};

  // Detail state
  int detail_cat = 2;
  int detail_idx = 0;
  bool detail_came_from_cat = false;
  bool detail_dirty = false;
  LightSubmode light_sub = LIGHT_SUB_BRI;
  bool cover_tilt_mode = false;
  bool fan_preset_mode = false;
  int fan_preset_cursor = 0;
  ClimateSubmode climate_sub = CLIMATE_SUB_TEMP;
  int climate_mode_cursor = 0;
  int climate_fan_cursor = 0;
  int settings_cursor = 0;

  // Slide animation triggers (+1 = from right/bottom, -1 = from left/top, 0 = none)
  int nav_slide_dir = 0;
  int list_slide_dir = 0;
  int detail_slide_dir = 0;
  int page_slide_dir = 0;
  int last_loaded_screen = -1;

  // Touch gesture tracking
  bool touch_down = false;
  int touch_start_x = 0;
  int touch_start_y = 0;
  int touch_last_x = 0;
  int touch_last_y = 0;
  uint32_t touch_down_ms = 0;
  TouchAxis touch_axis = AXIS_NONE;
  int drag_start_val = 0;
  bool long_press_fired = false;

  // Debounced send (after touch release or settle)
  bool pending_send_value = false;
  bool pending_send_aux = false;
  bool pending_send_fan = false;
  bool pending_send_hue = false;
  bool pending_send_tilt = false;
  uint32_t pending_send_deadline_ms = 0;
  int pending_val = 0;

  static int wrap_mod(int v, int n) {
    if (n <= 0) return 0;
    int r = v % n;
    return r < 0 ? r + n : r;
  }

  void set_room_list(const std::string &csv) {
    room_names.clear();
    size_t start = 0;
    while (start <= csv.size()) {
      size_t bar = csv.find('|', start);
      std::string part = (bar == std::string::npos) ? csv.substr(start) : csv.substr(start, bar - start);
      if (!part.empty()) room_names.push_back(part);
      if (bar == std::string::npos) break;
      start = bar + 1;
    }
    if (!room_names.empty()) {
      room_count = (int)room_names.size();
      room_index = std::clamp(room_index, 0, room_count - 1);
      room_preview_idx = std::clamp(room_preview_idx, 0, room_count - 1);
    }
  }

  static void parse_item_meta(PanelItem &it, const std::string &mode_text) {
    if (it.ctrl_type == CTRL_DIMMER_RGB) {
      it.hue = wrap_mod(it.aux_value, 360);
      return;
    }
    if (it.ctrl_type == CTRL_DIMMER_CT || it.ctrl_type == CTRL_DIMMER_CT_RGB) {
      int a = 0, b = 0, c = 0;
      int n = sscanf(mode_text.c_str(), "%d,%d,%d", &a, &b, &c);
      if (n >= 2 && a >= CT_MIN_K && b <= CT_MAX_K && b >= a) {
        it.ct_min_k = a;
        it.ct_max_k = b;
      }
      if (n >= 3) it.hue = wrap_mod(c, 360);
      return;
    }
    if (it.ctrl_type == CTRL_FAN) {
      it.fan_step = (it.aux_value >= 1 && it.aux_value <= 50) ? it.aux_value : 1;
      it.fan_presets.clear();
      it.fan_preset.clear();
      size_t bar = mode_text.find('|');
      if (bar != std::string::npos) {
        it.fan_preset = mode_text.substr(0, bar);
        std::string rest = mode_text.substr(bar + 1);
        size_t s = 0;
        while (s <= rest.size()) {
          size_t comma = rest.find(',', s);
          std::string p = (comma == std::string::npos) ? rest.substr(s) : rest.substr(s, comma - s);
          if (!p.empty()) it.fan_presets.push_back(p);
          if (comma == std::string::npos) break;
          s = comma + 1;
        }
      }
      return;
    }
    if (it.ctrl_type == CTRL_HUMIDIFIER) {
      it.fan_presets.clear();
      it.fan_preset.clear();
      size_t bar1 = mode_text.find('|');
      std::string rng = (bar1 == std::string::npos) ? mode_text : mode_text.substr(0, bar1);
      int a = 30, b = 80;
      if (sscanf(rng.c_str(), "%d,%d", &a, &b) == 2 && a >= 0 && b <= 100 && b > a) {
        it.hum_min = a;
        it.hum_max = b;
      }
      if (bar1 != std::string::npos) {
        size_t bar2 = mode_text.find('|', bar1 + 1);
        if (bar2 != std::string::npos) {
          it.fan_preset = mode_text.substr(bar1 + 1, bar2 - bar1 - 1);
          std::string rest = mode_text.substr(bar2 + 1);
          size_t s = 0;
          while (s <= rest.size()) {
            size_t comma = rest.find(',', s);
            std::string p = (comma == std::string::npos) ? rest.substr(s) : rest.substr(s, comma - s);
            if (!p.empty()) it.fan_presets.push_back(p);
            if (comma == std::string::npos) break;
            s = comma + 1;
          }
        }
      }
    }
  }

  void clear_room_items() {
    for (int c = 0; c < MAX_CATS; c++) {
      item_counts[c] = 0;
      for (int i = 0; i < MAX_ITEMS_PER_CAT; i++) items[c][i] = PanelItem{};
    }
  }

  void rebuild_active_rows() {
    active_rows.clear();
    for (int r = 1; r <= MAX_CATS; r++) {
      if (item_counts[r - 1] > 0) active_rows.push_back(r);
    }
    if (room_count > 1 || active_rows.empty()) active_rows.push_back(0);
    int found = -1;
    for (int i = 0; i < (int)active_rows.size(); i++) {
      if (active_rows[i] == current_row) { found = i; break; }
    }
    if (found >= 0) {
      cat_cursor = found;
    } else {
      cat_cursor = 0;
      current_row = active_rows[0];
    }
  }

  void begin_room(const std::string &rid, const std::string &rname, int ridx, int rcnt) {
    room_id = rid;
    room_name = rname.empty() ? "房间" : rname;
    room_index = std::max<int>(0, ridx);
    room_count = std::max<int>(1, rcnt);
    clear_room_items();
  }

  void set_item(int cat, int idx, const std::string &id, const std::string &name,
                const std::string &icon, int ctrl_type, bool is_on, int value,
                int aux_value, const std::string &mode_text) {
    if (cat < 1 || cat > MAX_CATS || idx < 0 || idx >= MAX_ITEMS_PER_CAT) return;
    int c = cat - 1;
    PanelItem &it = items[c][idx];
    it.valid = true;
    it.item_id = id;
    it.name = name;
    it.icon = icon;
    it.ctrl_type = ctrl_type;
    it.is_on = is_on;
    it.value = value;
    if (value > 0) it.last_on_value = value;
    it.aux_value = aux_value;
    it.mode_text = mode_text;
    parse_item_meta(it, mode_text);
    if (idx + 1 > item_counts[c]) item_counts[c] = idx + 1;
  }

  void commit_room(bool keep_position) {
    for (int r = 1; r <= MAX_CATS; r++) {
      int cnt = item_counts[r - 1];
      if (cnt <= 0 || !keep_position || row_item_idx[r] >= cnt) row_item_idx[r] = 0;
    }
    rebuild_active_rows();
  }

  bool update_item_state(const std::string &id, bool is_on, int value, int aux_value,
                         const std::string &mode_text) {
    if (screen == SCR_DETAIL && detail_dirty) {
      auto *cur = current_detail_item();
      if (cur && cur->item_id == id) return false;
    }
    for (int c = 0; c < MAX_CATS; c++) {
      for (int i = 0; i < item_counts[c]; i++) {
        if (items[c][i].valid && items[c][i].item_id == id) {
          items[c][i].is_on = is_on;
          items[c][i].value = value;
          if (value > 0) items[c][i].last_on_value = value;
          items[c][i].aux_value = aux_value;
          items[c][i].mode_text = mode_text;
          parse_item_meta(items[c][i], mode_text);
          return true;
        }
      }
    }
    return false;
  }

  std::string current_clock_line(uint32_t now_ms) const {
    size_t bar = clock_line1.find('|');
    if (bar == std::string::npos) return clock_line1;
    std::string p0 = clock_line1.substr(0, bar);
    std::string p1 = clock_line1.substr(bar + 1);
    if (p1.empty()) return p0;
    return ((now_ms / 5000U) % 2U == 0U) ? p0 : p1;
  }

  bool enter_default_detail() {
    if (default_item_id.empty()) return false;
    for (int cat = 2; cat <= MAX_CATS; cat++) {
      int cnt = item_counts[cat - 1];
      for (int i = 0; i < cnt; i++) {
        if (items[cat - 1][i].item_id == default_item_id) {
          current_row = cat;
          enter_detail(cat, i, true);
          return true;
        }
      }
    }
    return false;
  }

  void enter_detail(int cat, int idx, bool from_cat) {
    detail_cat = cat;
    detail_idx = idx;
    detail_came_from_cat = from_cat;
    detail_dirty = false;
    light_sub = LIGHT_SUB_BRI;
    cover_tilt_mode = false;
    fan_preset_mode = false;
    fan_preset_cursor = 0;
    climate_sub = CLIMATE_SUB_TEMP;
    pending_send_value = pending_send_aux = pending_send_fan = pending_send_hue = pending_send_tilt = false;
    page_slide_dir = 1;
    screen = SCR_DETAIL;
    auto *it = current_detail_item();
    if (it && it->ctrl_type == CTRL_CLIMATE) {
      climate_mode_cursor = find_climate_mode_idx(it->mode_text);
      if (!it->is_on) {
        climate_sub = CLIMATE_SUB_MODE;
        climate_mode_cursor = 0;
      } else if (it->mode_text == "送风" || it->mode_text == "fan_only") {
        climate_sub = CLIMATE_SUB_FAN;
      }
    }
  }

  void exit_detail() {
    detail_dirty = false;
    page_slide_dir = -1;
    screen = detail_came_from_cat ? SCR_CAT : SCR_LIST;
  }

  PanelItem *current_list_item() {
    if (current_row < 1 || current_row > MAX_CATS) return nullptr;
    int cnt = item_counts[current_row - 1];
    if (cnt <= 0) return nullptr;
    return &items[current_row - 1][std::clamp(row_item_idx[current_row], 0, cnt - 1)];
  }

  PanelItem *current_detail_item() {
    if (detail_cat < 1 || detail_cat > MAX_CATS) return nullptr;
    int cnt = item_counts[detail_cat - 1];
    if (cnt <= 0) return nullptr;
    return &items[detail_cat - 1][std::clamp(detail_idx, 0, cnt - 1)];
  }

  static const char *cat_icon_key(int row) {
    switch (row) {
      case 0: return "room";
      case 1: return "scene";
      case 2: return "light";
      case 3: return "curtain";
      case 4: return "ac";
      default: return "scene";
    }
  }

  static uint32_t cat_color(int row) {
    switch (row) {
      case 0: return 0x94A3B8;
      case 1: return 0xA78BFA;
      case 2: return 0xF59E0B;
      case 3: return 0x38BDF8;
      case 4: return 0x34D399;
      default: return 0xFFFFFF;
    }
  }

  static const char *icon_glyph(const std::string &key, bool) {
    if (key == "room" || key == "home") return "\uE0F5";
    if (key == "scene" || key == "sleep" || key == "movie" || key == "away") return "\uE47E";
    if (key == "light") return "\uE1C2";
    if (key == "curtain") return "\uE3C0";
    if (key == "ac" || key == "fan" || key == "fresh_air") return "\uE1B0";
    if (key == "dehumidifier" || key == "humidifier") return "\uE0B4";
    if (key == "switch") return "\uE140";
    return "\uE140";
  }

  static const char *climate_mode_icon(const std::string &m) {
    if (m == "cool" || m == "制冷") return "\uE165";
    if (m == "heat" || m == "制热") return "\uE178";
    if (m == "dry" || m == "除湿") return "\uE0B4";
    if (m == "fan_only" || m == "送风") return "\uE1B0";
    if (m == "off" || m == "关闭") return "\uE140";
    return "";  // AUTO
  }

  static uint32_t climate_mode_accent(const std::string &m) {
    if (m == "cool" || m == "制冷") return 0x38BDF8;
    if (m == "heat" || m == "制热") return 0xFB923C;
    if (m == "dry" || m == "除湿") return 0xA78BFA;
    if (m == "fan_only" || m == "送风") return 0x67E8F9;
    if (m == "off" || m == "关闭") return 0x475569;
    return 0x34D399;
  }

  static int find_climate_mode_idx(const std::string &m) {
    for (int i = 0; i < kClimateModeCount; i++) {
      if (m == kClimateModeIds[i] || m == kClimateModeLabels[i]) return i;
    }
    return 0;
  }

  static const char *format_preset_label(const std::string &raw) {
    if (raw == "sleep" || raw == "Sleep") return "睡眠";
    if (raw == "auto" || raw == "Auto") return "自动";
    if (raw == "normal" || raw == "Normal") return "标准";
    if (raw == "favorite" || raw == "Favorite") return "最爱";
    if (raw == "silent" || raw == "Silent" || raw == "quiet") return "静音";
    if (raw == "dry" || raw == "clothes" || raw == "drying") return "干衣";
    if (raw == "boost" || raw == "turbo" || raw == "strong") return "强力";
    if (raw == "high" || raw == "High") return "高档";
    if (raw == "medium" || raw == "Medium") return "中档";
    if (raw == "low" || raw == "Low") return "低档";
    return raw.c_str();
  }

  static uint32_t lerp_rgb(const int c0[3], const int c1[3], float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    int r = (int)(c0[0] + u * (c1[0] - c0[0]));
    int g = (int)(c0[1] + u * (c1[1] - c0[1]));
    int b = (int)(c0[2] + u * (c1[2] - c0[2]));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  }

  static uint32_t kelvin_to_hex(int kelvin) {
    static constexpr float T[5] = {2000.0f, 3400.0f, 4800.0f, 6500.0f, 9000.0f};
    static constexpr int C[5][3] = {
        {255, 118, 24}, {255, 190, 96}, {255, 245, 232}, {204, 234, 255}, {125, 188, 255},
    };
    float k = std::clamp((float)kelvin, T[0], T[4]);
    for (int i = 0; i < 4; i++) {
      if (k <= T[i + 1]) return lerp_rgb(C[i], C[i + 1], (k - T[i]) / (T[i + 1] - T[i]));
    }
    return lerp_rgb(C[3], C[4], 1.0f);
  }

  static uint32_t kelvin_to_liquid_hex(int kelvin) {
    static constexpr float T[5] = {2000.0f, 3600.0f, 4800.0f, 6500.0f, 9000.0f};
    static constexpr int C[5][3] = {
        {217, 91, 14}, {224, 138, 24}, {148, 116, 152}, {59, 130, 214}, {37, 99, 235},
    };
    float k = std::clamp((float)kelvin, T[0], T[4]);
    for (int i = 0; i < 4; i++) {
      if (k <= T[i + 1]) return lerp_rgb(C[i], C[i + 1], (k - T[i]) / (T[i + 1] - T[i]));
    }
    return lerp_rgb(C[3], C[4], 1.0f);
  }

  static bool is_bright_bg(uint32_t hex) {
    int r = (hex >> 16) & 0xFF, g = (hex >> 8) & 0xFF, b = hex & 0xFF;
    return (r * 299 + g * 587 + b * 114) / 1000 > 155;
  }

  static uint32_t hsv_to_hex(int hue_deg, float s, float v) {
    float h = (float)wrap_mod(hue_deg, 360) / 60.0f;
    int hi = (int)h % 6;
    float f = h - (int)h;
    float p = v * (1.0f - s), q = v * (1.0f - f * s), t = v * (1.0f - (1.0f - f) * s);
    float r = 0, g = 0, b = 0;
    switch (hi) {
      case 0: r = v; g = t; b = p; break;
      case 1: r = q; g = v; b = p; break;
      case 2: r = p; g = v; b = t; break;
      case 3: r = p; g = q; b = v; break;
      case 4: r = t; g = p; b = v; break;
      default: r = v; g = p; b = q; break;
    }
    return ((uint32_t)(r * 255.0f) << 16) | ((uint32_t)(g * 255.0f) << 8) | (uint32_t)(b * 255.0f);
  }

  // Map touch (x, y) on 270-deg HomeKit arc (135 deg bottom-left -> 405 deg bottom-right) to [0.0, 1.0]
  static float touch_to_arc_frac(int x, int y) {
    float deg = atan2f((float)(y - 120), (float)(x - 120)) * 57.2957795f;
    if (deg < 0.0f) deg += 360.0f;
    // Dead gap at bottom: 45..135 deg -> clamp to nearest end
    if (deg >= 45.0f && deg < 90.0f) return 1.0f;
    if (deg >= 90.0f && deg <= 135.0f) return 0.0f;
    float rel = (deg >= 135.0f) ? (deg - 135.0f) : (deg + 225.0f);
    return std::clamp(rel / 270.0f, 0.0f, 1.0f);
  }

  // Map touch (x, y) to 0..359 deg (0 = 12 o'clock, clockwise)
  static int touch_to_hue_deg(int x, int y) {
    float deg = atan2f((float)(x - 120), (float)(120 - y)) * 57.2957795f;
    if (deg < 0.0f) deg += 360.0f;
    return wrap_mod((int)lroundf(deg), 360);
  }
};

inline RoundPanelState g_panel;

}  // namespace ha_round_panel
