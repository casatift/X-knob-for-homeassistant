#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "xknob_motor.h"

namespace xknob_ui {

static constexpr int MAX_CATS = 4;            // 1=场景, 2=照明, 3=窗帘, 4=空气
static constexpr int MAX_ITEMS_PER_CAT = 12;

static constexpr int CT_MIN_K = 2700;
static constexpr int CT_MAX_K = 6500;
static constexpr int CT_STEP_K = 50;    // 77 steps: 2700..6500K
static constexpr int TEMP_MIN_X10 = 160; // 16 C
static constexpr int TEMP_MAX_X10 = 300; // 30 C
static constexpr int TEMP_STEP_X10 = 10; // 1 C (15 steps)

enum ScreenMode : int {
  SCR_CLOCK = 0,
  SCR_CAT = 1,
  SCR_LIST = 2,
  SCR_DETAIL = 3,
  SCR_SETTINGS = 4,
};

static constexpr int kSettingsCount = 2;
static constexpr const char *kSettingsLabels[kSettingsCount] = {
    "重启", "同步"};

enum CtrlType : int {
  CTRL_SCENE = 0,
  CTRL_TOGGLE = 1,
  CTRL_DIMMER = 2,
  CTRL_DIMMER_CT = 3,
  CTRL_COVER = 4,
  CTRL_CLIMATE = 5,
  CTRL_FAN = 6,
};

enum ClimateSubmode : int {
  CLIMATE_SUB_TEMP = 0,
  CLIMATE_SUB_MODE = 1,
  CLIMATE_SUB_FAN = 2,
};

static constexpr int kClimateModeCount = 6;
static constexpr const char *kClimateModeIds[kClimateModeCount] = {
    "cool", "heat", "auto", "fan_only", "dry", "off"};
static constexpr const char *kClimateModeLabels[kClimateModeCount] = {
    "制冷", "制热", "自动", "送风", "除湿", "关闭"};

static constexpr int kClimateFanCount = 4;
static constexpr const char *kClimateFanIds[kClimateFanCount] = {
    "auto", "low", "medium", "high"};
static constexpr const char *kClimateFanLabels[kClimateFanCount] = {
    "自动风", "低风", "中风", "高风"};

struct PanelItem {
  bool valid = false;
  std::string item_id;
  std::string name;
  std::string icon;
  int ctrl_type = CTRL_TOGGLE;
  bool is_on = false;
  int value = 0;       // Brightness 0..100 / Cover 0..100 / Target Temp x10 (160..300) / Fan 0..100
  int last_on_value = 80;  // Remember last non-zero brightness/fan% for instant toggle-ON feedback
  int aux_value = 0;   // Color Temp Kelvin (2700..6500) / Indoor Temp x10
  std::string mode_text;
};

struct KnobState {
  ScreenMode screen = SCR_CLOCK;

  std::string room_id;
  std::string room_name = "未连接";
  int room_index = 0;
  int room_count = 1;
  std::string clock_line1 = "等待HA同步...";

  int idle_timeout_s = 25;
  int sleep_timeout_s = 60;
  int active_brightness_pct = 85;
  int dim_brightness_pct = 35;
  uint32_t last_activity_ms = 0;
  bool is_sleeping = false;

  PanelItem items[MAX_CATS][MAX_ITEMS_PER_CAT];
  int item_counts[MAX_CATS] = {0, 0, 0, 0};

  std::vector<int> active_rows;
  int cat_cursor = 0;
  int current_row = 1;
  int row_item_idx[5] = {0, 0, 0, 0, 0};

  // Detail screen state
  int detail_cat = 2;
  int detail_idx = 0;
  bool detail_came_from_cat = false;
  bool detail_dirty = false;  // Once user adjusts in detail, ignore HA state overwrites until exit!
  bool light_ct_mode = false;

  // AC submode state
  ClimateSubmode climate_sub = CLIMATE_SUB_TEMP;
  bool climate_entered_off = false;
  int climate_mode_cursor = 0;
  int climate_fan_cursor = 0;

  // Settings menu cursor
  int settings_cursor = 0;
  int last_room_motor_pos = 0;

  // Settle-then-send debouncing (only sends 1 final value after rotation stops)
  bool pending_send_value = false;
  bool pending_send_aux = false;
  bool pending_send_fan = false;
  uint32_t pending_send_deadline_ms = 0;
  int pending_val = 0;

  void clear_room_items() {
    for (int c = 0; c < MAX_CATS; c++) {
      item_counts[c] = 0;
      for (int i = 0; i < MAX_ITEMS_PER_CAT; i++) {
        items[c][i] = PanelItem{};
      }
    }
  }

  void rebuild_active_rows() {
    active_rows.clear();
    for (int r = 1; r <= MAX_CATS; r++) {
      if (item_counts[r - 1] > 0) {
        active_rows.push_back(r);
      }
    }
    if (room_count > 1 || active_rows.empty()) {
      active_rows.push_back(0);
    }
    int found = -1;
    for (int i = 0; i < (int)active_rows.size(); i++) {
      if (active_rows[i] == current_row) {
        found = i;
        break;
      }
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
    if (cat < 1 || cat > MAX_CATS) return;
    if (idx < 0 || idx >= MAX_ITEMS_PER_CAT) return;
    int c = cat - 1;
    PanelItem &it = items[c][idx];
    it.valid = true;
    it.item_id = id;
    it.name = name;
    it.icon = icon;
    it.ctrl_type = ctrl_type;
    it.is_on = is_on;
    it.value = value;
    it.aux_value = aux_value;
    it.mode_text = mode_text;
    if (idx + 1 > item_counts[c]) {
      item_counts[c] = idx + 1;
    }
  }

  static int find_climate_mode_index(const std::string &mode_text) {
    for (int i = 0; i < kClimateModeCount; i++) {
      if (mode_text == kClimateModeLabels[i] || mode_text == kClimateModeIds[i]) {
        return i;
      }
    }
    return 0;  // default cool
  }

  void enter_detail(int cat, int idx, bool from_cat) {
    detail_cat = cat;
    detail_idx = idx;
    detail_came_from_cat = from_cat;
    detail_dirty = false;
    light_ct_mode = false;
    pending_send_value = false;
    pending_send_aux = false;
    pending_send_fan = false;
    screen = SCR_DETAIL;

    auto *it = current_detail_item();
    if (it && it->ctrl_type == CTRL_CLIMATE) {
      if (!it->is_on) {
        climate_sub = CLIMATE_SUB_MODE;
        climate_entered_off = true;
        climate_mode_cursor = 0;  // Default highlight "制冷" for 1-click turn on
      } else {
        climate_sub = CLIMATE_SUB_TEMP;
        climate_entered_off = false;
        climate_mode_cursor = find_climate_mode_index(it->mode_text);
      }
    }
  }

  void exit_detail() {
    detail_dirty = false;
    screen = detail_came_from_cat ? SCR_CAT : SCR_LIST;
  }

  bool update_item_state(const std::string &id, bool is_on, int value, int aux_value,
                         const std::string &mode_text) {
    // While inside detail screen after user adjustment, NEVER overwrite display/motor with HA echoes!
    if (screen == SCR_DETAIL && detail_dirty) {
      auto *cur = current_detail_item();
      if (cur && cur->item_id == id) {
        return false;
      }
    }
    for (int c = 0; c < MAX_CATS; c++) {
      for (int i = 0; i < item_counts[c]; i++) {
        if (items[c][i].valid && items[c][i].item_id == id) {
          items[c][i].is_on = is_on;
          items[c][i].value = value;
          items[c][i].aux_value = aux_value;
          items[c][i].mode_text = mode_text;
          return true;
        }
      }
    }
    return false;
  }

  void commit_room(bool keep_position) {
    bool browsing_rooms = (screen == SCR_LIST && current_row == 0);
    for (int r = 1; r <= MAX_CATS; r++) {
      int cnt = item_counts[r - 1];
      if (cnt <= 0) {
        row_item_idx[r] = 0;
      } else if (!keep_position || row_item_idx[r] >= cnt) {
        row_item_idx[r] = 0;
      }
    }
    rebuild_active_rows();
    if (browsing_rooms) {
      // Stay on Room Selector so user can keep rotating rooms and click to confirm!
      current_row = 0;
      for (int i = 0; i < (int)active_rows.size(); i++) {
        if (active_rows[i] == 0) {
          cat_cursor = i;
          break;
        }
      }
    } else if (!keep_position) {
      cat_cursor = 0;
      current_row = active_rows.empty() ? 0 : active_rows[0];
    }
    if (screen == SCR_DETAIL) {
      if (detail_cat < 1 || detail_cat > MAX_CATS || detail_idx >= item_counts[detail_cat - 1]) {
        screen = SCR_CAT;
        detail_dirty = false;
      }
    }
  }

  static int wrap_mod(int v, int n) {
    if (n <= 0) return 0;
    int r = v % n;
    return r < 0 ? (r + n) : r;
  }

  void select_cat_index(int idx) {
    if (active_rows.empty()) {
      cat_cursor = 0;
      current_row = 0;
      return;
    }
    cat_cursor = wrap_mod(idx, (int)active_rows.size());
    current_row = active_rows[cat_cursor];
  }

  PanelItem *current_list_item() {
    if (current_row < 1 || current_row > MAX_CATS) return nullptr;
    int cnt = item_counts[current_row - 1];
    if (cnt <= 0) return nullptr;
    int idx = std::clamp(row_item_idx[current_row], 0, cnt - 1);
    return &items[current_row - 1][idx];
  }

  PanelItem *current_detail_item() {
    if (detail_cat < 1 || detail_cat > MAX_CATS) return nullptr;
    int cnt = item_counts[detail_cat - 1];
    if (cnt <= 0) return nullptr;
    int idx = std::clamp(detail_idx, 0, cnt - 1);
    return &items[detail_cat - 1][idx];
  }

  void apply_motor_haptics() {
    if (screen == SCR_CLOCK) {
      xknob::g_motor.set_preset(xknob::HAPTIC_IDLE_FREE, 0, 0);
      xknob::g_motor.set_sleeping(is_sleeping);
      return;
    }
    if (screen == SCR_SETTINGS) {
      xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, kSettingsCount, settings_cursor);
      return;
    }
    if (screen == SCR_CAT) {
      int n = std::max<int>(1, (int)active_rows.size());
      xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, n, std::clamp(cat_cursor, 0, n - 1));
      return;
    }
    if (screen == SCR_LIST) {
      if (current_row == 0) {
        last_room_motor_pos = room_index;
        xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, std::max(1, room_count), room_index);
      } else {
        int cnt = std::max(1, item_counts[current_row - 1]);
        int idx = std::clamp(row_item_idx[current_row], 0, cnt - 1);
        xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, cnt, idx);
      }
      return;
    }
    auto *it = current_detail_item();
    if (it == nullptr) {
      xknob::g_motor.set_preset(xknob::HAPTIC_IDLE_FREE, 0, 0);
      return;
    }
    switch (it->ctrl_type) {
      case CTRL_TOGGLE:
        xknob::g_motor.set_preset(xknob::HAPTIC_ON_OFF_SNAP, 2, it->is_on ? 1 : 0);
        break;
      case CTRL_DIMMER_CT:
        if (light_ct_mode) {
          int k = (it->aux_value >= CT_MIN_K && it->aux_value <= CT_MAX_K) ? it->aux_value : 4000;
          int step = std::clamp((k - CT_MIN_K + CT_STEP_K / 2) / CT_STEP_K, 0, 76);
          xknob::g_motor.set_preset(xknob::HAPTIC_COLOR_TEMP, 77, step);
          break;
        }
        [[fallthrough]];
      case CTRL_DIMMER:
      case CTRL_FAN: {
        int step = std::clamp(it->value, 0, 100);
        xknob::g_motor.set_preset(xknob::HAPTIC_FINE_DIMMER, 101, step);
        break;
      }
      case CTRL_COVER: {
        int step = std::clamp(it->value, 0, 100);
        xknob::g_motor.set_preset(xknob::HAPTIC_COVER_STEPS, 101, step);
        break;
      }
      case CTRL_CLIMATE: {
        if (climate_sub == CLIMATE_SUB_MODE) {
          xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, kClimateModeCount,
                                    std::clamp(climate_mode_cursor, 0, kClimateModeCount - 1));
        } else if (climate_sub == CLIMATE_SUB_FAN) {
          xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, kClimateFanCount,
                                    std::clamp(climate_fan_cursor, 0, kClimateFanCount - 1));
        } else {
          int t10 = (it->value >= 100) ? it->value : (it->value * 10);
          t10 = std::clamp(t10, TEMP_MIN_X10, TEMP_MAX_X10);
          int step = std::clamp((t10 - TEMP_MIN_X10 + TEMP_STEP_X10 / 2) / TEMP_STEP_X10, 0, 14);
          xknob::g_motor.set_preset(xknob::HAPTIC_CLIMATE_TEMP, 15, step);
        }
        break;
      }
      default:
        xknob::g_motor.set_preset(xknob::HAPTIC_IDLE_FREE, 0, 0);
        break;
    }
  }

  static const char *cat_name(int row) {
    switch (row) {
      case 0: return "房间";
      case 1: return "场景";
      case 2: return "照明";
      case 3: return "窗帘";
      case 4: return "空气";
      default: return "";
    }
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
      case 1: return 0xF59E0B;
      case 2: return 0xFACC15;
      case 3: return 0x2DD4BF;
      case 4: return 0x38BDF8;
      default: return 0xFFFFFF;
    }
  }

  // Kelvin (2700K..6500K) to rich authentic light RGB hex
  static uint32_t kelvin_to_hex(int kelvin) {
    float t = std::clamp((float)(kelvin - CT_MIN_K) / (float)(CT_MAX_K - CT_MIN_K), 0.0f, 1.0f);
    int r, g, b;
    if (t < 0.5f) {
      float u = t * 2.0f;
      r = 255;
      g = (int)(168 + u * 72);   // 168 -> 240
      b = (int)(68 + u * 147);   // 68 -> 215
    } else {
      float u = (t - 0.5f) * 2.0f;
      r = (int)(255 - u * 47);   // 255 -> 208
      g = (int)(240 - u * 6);    // 240 -> 234
      b = (int)(215 + u * 40);   // 215 -> 255
    }
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  }

  // Scale RGB color by brightness percentage (0% = pitch black, 100% = full glow)
  static uint32_t scale_hex(uint32_t hex, int pct) {
    float f = std::clamp(pct / 100.0f, 0.0f, 1.0f);
    // Slight gamma curve so low brightness (5-30%) is visibly rich
    float g = (f <= 0.0f) ? 0.0f : (0.08f + 0.92f * f);
    int r = (int)(((hex >> 16) & 0xFF) * g);
    int gr = (int)(((hex >> 8) & 0xFF) * g);
    int b = (int)((hex & 0xFF) * g);
    return ((uint32_t)r << 16) | ((uint32_t)gr << 8) | (uint32_t)b;
  }

  static bool is_bright_bg(uint32_t hex) {
    int r = (hex >> 16) & 0xFF;
    int g = (hex >> 8) & 0xFF;
    int b = hex & 0xFF;
    return (r * 299 + g * 587 + b * 114) > 145000;
  }

  static uint32_t climate_mode_bg(const std::string &mode_id_or_zh) {
    if (mode_id_or_zh == "cool" || mode_id_or_zh == "制冷") return 0x0C4A6E;      // Deep icy blue
    if (mode_id_or_zh == "heat" || mode_id_or_zh == "制热") return 0x9A3412;      // Warm ember orange
    if (mode_id_or_zh == "auto" || mode_id_or_zh == "自动") return 0x065F46;      // Emerald teal
    if (mode_id_or_zh == "fan_only" || mode_id_or_zh == "送风") return 0x155E75;  // Soft cyan
    if (mode_id_or_zh == "dry" || mode_id_or_zh == "除湿") return 0x312E81;       // Deep indigo
    return 0x090D16;                                                               // Off / dark
  }

  static uint32_t climate_mode_accent(const std::string &mode_id_or_zh) {
    if (mode_id_or_zh == "cool" || mode_id_or_zh == "制冷") return 0x38BDF8;
    if (mode_id_or_zh == "heat" || mode_id_or_zh == "制热") return 0xFB923C;
    if (mode_id_or_zh == "auto" || mode_id_or_zh == "自动") return 0x34D399;
    if (mode_id_or_zh == "fan_only" || mode_id_or_zh == "送风") return 0x67E8F9;
    if (mode_id_or_zh == "dry" || mode_id_or_zh == "除湿") return 0x818CF8;
    return 0x64748B;
  }

  static const char *icon_glyph(const std::string &key, bool is_on) {
    if (key == "room" || key == "home") return "\U000F02DC";
    if (key == "scene") return "\U000F04CE";
    if (key == "sleep" || key == "moon") return "\U000F0594";
    if (key == "sun") return "\U000F0599";
    if (key == "movie") return "\U000F0381";
    if (key == "away") return "\U000F0341";
    if (key == "light") return is_on ? "\U000F06E8" : "\U000F0335";
    if (key == "switch") return "\U000F0425";
    if (key == "curtain") return "\U000F00AC";
    if (key == "ac") return "\U000F001B";
    if (key == "fan") return "\U000F0210";
    if (key == "fresh_air") return "\U000F0D43";
    if (key == "check") return "\U000F012C";
    return "\U000F0425";
  }

  std::string format_item_status(const PanelItem &it) const {
    if (it.ctrl_type == CTRL_SCENE) return it.is_on ? "当前场景" : "";
    if (it.ctrl_type == CTRL_CLIMATE) {
      if (!it.is_on) return "已关闭";
      int t10 = (it.value >= 100) ? it.value : (it.value * 10);
      char buf[48];
      snprintf(buf, sizeof(buf), "%s %d°",
               it.mode_text.empty() ? "运行" : it.mode_text.c_str(), (t10 + 5) / 10);
      return std::string(buf);
    }
    if (it.ctrl_type == CTRL_COVER) {
      char buf[32];
      snprintf(buf, sizeof(buf), "%d%%", it.value);
      return std::string(buf);
    }
    if (!it.is_on) return "已关闭";
    if (it.ctrl_type == CTRL_DIMMER || it.ctrl_type == CTRL_DIMMER_CT || it.ctrl_type == CTRL_FAN) {
      char buf[32];
      snprintf(buf, sizeof(buf), "%d%%", it.value);
      return std::string(buf);
    }
    return "已开启";
  }
};

inline KnobState g_knob;

}  // namespace xknob_ui
