#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "xknob_motor.h"

namespace xknob_ui {

static constexpr int MAX_CATS = 4;            // 1=场景, 2=照明, 3=窗帘, 4=环境
static constexpr int MAX_ITEMS_PER_CAT = 12;

static constexpr int CT_MIN_K = 2000;
static constexpr int CT_MAX_K = 9000;
static constexpr int CT_STEP_K = 50;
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

static constexpr int kSettingsCount = 3;
static constexpr const char *kSettingsLabels[kSettingsCount] = {
    "重启", "同步", "关机"};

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
  int aux_value = 0;   // Color Temp Kelvin / Hue (RGB-only) / Cover Tilt 0..100 / Indoor Temp x10
  int ct_min_k = 2700;
  int ct_max_k = 6500;
  int hue = 30;        // RGB Hue 0..359
  int fan_step = 1;    // Fan percentage_step (1..50, e.g. 1% stepless or 33%/25% discrete)
  int hum_min = 30;    // Humidifier/Dehumidifier min target humidity %
  int hum_max = 80;    // Humidifier/Dehumidifier max target humidity %
  std::string fan_preset;
  std::vector<std::string> fan_presets;
  std::string mode_text;
};

struct KnobState {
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
  LightSubmode light_sub = LIGHT_SUB_BRI;
  bool cover_tilt_mode = false;
  bool fan_preset_mode = false;
  int fan_preset_cursor = 0;

  // AC submode state
  ClimateSubmode climate_sub = CLIMATE_SUB_TEMP;
  bool climate_entered_off = false;
  int climate_mode_cursor = 0;
  int climate_fan_cursor = 0;

  // Settings menu cursor
  int settings_cursor = 0;
  int last_room_motor_pos = 0;
  int last_dot_x = -999;
  int last_dot_y = -999;

  // Settle-then-send debouncing (only sends 1 final value after rotation stops)
  bool pending_send_value = false;
  bool pending_send_aux = false;
  bool pending_send_fan = false;
  bool pending_send_hue = false;
  bool pending_send_tilt = false;
  uint32_t pending_send_deadline_ms = 0;
  int pending_val = 0;

  void set_room_list(const std::string &csv) {
    room_names.clear();
    size_t start = 0;
    while (start <= csv.size()) {
      size_t bar = csv.find('|', start);
      if (bar == std::string::npos) {
        std::string part = csv.substr(start);
        if (!part.empty()) room_names.push_back(part);
        break;
      }
      std::string part = csv.substr(start, bar - start);
      if (!part.empty()) room_names.push_back(part);
      start = bar + 1;
    }
    if (!room_names.empty()) {
      room_count = (int)room_names.size();
      room_index = std::clamp(room_index, 0, room_count - 1);
      room_preview_idx = std::clamp(room_preview_idx, 0, room_count - 1);
    }
  }

  static void parse_light_meta(PanelItem &it, const std::string &mode_text) {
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
      if (n >= 3) {
        it.hue = wrap_mod(c, 360);
      }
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
      // Format: "min_h,max_h|cur_mode|mode1,mode2,..."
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
    if (value > 0) it.last_on_value = value;
    it.aux_value = aux_value;
    it.mode_text = mode_text;
    parse_light_meta(it, mode_text);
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
    pending_send_value = false;
    pending_send_aux = false;
    pending_send_fan = false;
    pending_send_hue = false;
    pending_send_tilt = false;
    screen = SCR_DETAIL;

    auto *it = current_detail_item();
    if (it && it->ctrl_type == CTRL_CLIMATE) {
      if (!it->is_on) {
        climate_sub = CLIMATE_SUB_MODE;
        climate_entered_off = true;
        climate_mode_cursor = 0;  // Default highlight cool
      } else if (it->mode_text == "送风" || it->mode_text == "fan_only") {
        // Fan-only has no target temp -> jump straight to fan speed control!
        climate_sub = CLIMATE_SUB_FAN;
        climate_entered_off = false;
        climate_mode_cursor = 3;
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
          if (value > 0) items[c][i].last_on_value = value;
          items[c][i].aux_value = aux_value;
          items[c][i].mode_text = mode_text;
          parse_light_meta(items[c][i], mode_text);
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
        room_preview_idx = std::clamp(room_index, 0, std::max(0, room_count - 1));
        last_room_motor_pos = room_preview_idx;
        xknob::g_motor.set_preset(xknob::HAPTIC_LIST_BOUNDED, std::max(1, room_count), room_preview_idx);
      } else {
        int cnt = std::max(1, item_counts[current_row - 1]);
        int idx = std::clamp(row_item_idx[current_row], 0, cnt - 1);
        xknob::g_motor.set_preset(xknob::HAPTIC_LIST_BOUNDED, cnt, idx);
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
      case CTRL_DIMMER_CT_RGB:
      case CTRL_DIMMER_RGB:
        if (light_sub == LIGHT_SUB_CT && (it->ctrl_type == CTRL_DIMMER_CT || it->ctrl_type == CTRL_DIMMER_CT_RGB)) {
          int min_k = std::clamp(it->ct_min_k, CT_MIN_K, CT_MAX_K);
          int max_k = std::clamp(it->ct_max_k, min_k + CT_STEP_K, CT_MAX_K);
          int steps = std::max(2, (max_k - min_k) / CT_STEP_K + 1);
          int k = std::clamp(it->aux_value, min_k, max_k);
          int pos = std::clamp((k - min_k + CT_STEP_K / 2) / CT_STEP_K, 0, steps - 1);
          xknob::g_motor.set_preset(xknob::HAPTIC_COLOR_TEMP, steps, pos);
          break;
        }
        if (light_sub == LIGHT_SUB_HUE && (it->ctrl_type == CTRL_DIMMER_RGB || it->ctrl_type == CTRL_DIMMER_CT_RGB)) {
          xknob::g_motor.set_preset(xknob::HAPTIC_RGB_HUE, 0, wrap_mod(it->hue, 360) / 5);
          break;
        }
        [[fallthrough]];
      case CTRL_DIMMER: {
        int step = std::clamp(it->value, 0, 100);
        xknob::g_motor.set_preset(xknob::HAPTIC_FINE_DIMMER, 101, step);
        break;
      }
      case CTRL_FAN: {
        if (fan_preset_mode && !it->fan_presets.empty()) {
          int n = (int)it->fan_presets.size();
          xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, n, std::clamp(fan_preset_cursor, 0, n - 1));
        } else {
          int st = std::clamp(it->fan_step, 1, 50);
          if (st >= 10) {
            // Discrete speeds (e.g. 3-speed 33% or 4-speed 25%) -> crisp coarse thermostat detents!
            int max_idx = std::max(1, (100 + st / 2) / st);
            int cur_idx = it->is_on ? std::clamp((it->value + st / 2) / st, 0, max_idx) : 0;
            xknob::g_motor.set_preset(xknob::HAPTIC_CLIMATE_TEMP, max_idx + 1, cur_idx);
          } else {
            int step = it->is_on ? std::clamp(it->value, 0, 100) : 0;
            xknob::g_motor.set_preset(xknob::HAPTIC_FINE_DIMMER, 101, step);
          }
        }
        break;
      }
      case CTRL_HUMIDIFIER: {
        if (fan_preset_mode && !it->fan_presets.empty()) {
          int n = (int)it->fan_presets.size();
          xknob::g_motor.set_preset(xknob::HAPTIC_MENU_DETENTS, n, std::clamp(fan_preset_cursor, 0, n - 1));
        } else {
          int mn = std::clamp(it->hum_min, 0, 95);
          int mx = std::clamp(it->hum_max, mn + 1, 100);
          int steps = mx - mn + 1;
          int pos = std::clamp(it->value - mn, 0, steps - 1);
          xknob::g_motor.set_preset(xknob::HAPTIC_COLOR_TEMP, steps, pos);
        }
        break;
      }
      case CTRL_COVER:
      case CTRL_COVER_TILT: {
        int step = std::clamp((it->ctrl_type == CTRL_COVER_TILT && cover_tilt_mode) ? it->aux_value : it->value, 0, 100);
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

  static const char *cat_name(int row) {
    switch (row) {
      case 0: return "房间";
      case 1: return "场景";
      case 2: return "照明";
      case 3: return "窗帘";
      case 4: return "环境";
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
      case 1: return 0xA78BFA;
      case 2: return 0xF59E0B;
      case 3: return 0x38BDF8;
      case 4: return 0x34D399;
      default: return 0xFFFFFF;
    }
  }

  static uint32_t lerp_rgb(const int c0[3], const int c1[3], float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    int r = (int)(c0[0] + u * (c1[0] - c0[0]));
    int g = (int)(c0[1] + u * (c1[1] - c0[1]));
    int b = (int)(c0[2] + u * (c1[2] - c0[2]));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  }

  // True physical blackbody Kelvin (2000K..9000K, zero green/mud in mid-range!)
  static uint32_t kelvin_to_hex(int kelvin) {
    static constexpr float T[5] = {2000.0f, 3400.0f, 4800.0f, 6500.0f, 9000.0f};
    static constexpr int C[5][3] = {
        {255, 118, 24},   // 2000K deep candle amber
        {255, 190, 96},   // 3400K warm golden light
        {255, 245, 232},  // 4800K pure daylight white
        {204, 234, 255},  // 6500K crisp ice daylight
        {125, 188, 255},  // 9000K clear cool sky blue
    };
    float k = std::clamp((float)kelvin, T[0], T[4]);
    for (int i = 0; i < 4; i++) {
      if (k <= T[i + 1]) {
        return lerp_rgb(C[i], C[i + 1], (k - T[i]) / (T[i + 1] - T[i]));
      }
    }
    return lerp_rgb(C[3], C[4], 1.0f);
  }

  // Zero-green high-contrast liquid fill color for brightness page (pure white text always crisp)
  static uint32_t kelvin_to_liquid_hex(int kelvin) {
    static constexpr float T[5] = {2000.0f, 3600.0f, 4800.0f, 6500.0f, 9000.0f};
    static constexpr int C[5][3] = {
        {217, 91, 14},    // 2000K rich sunset amber
        {224, 138, 24},   // 3600K saturated warm gold
        {148, 116, 152},  // 4800K neutral dusk (zero green!)
        {59, 130, 214},   // 6500K clear cool blue
        {37, 99, 235},    // 9000K deep sapphire blue
    };
    float k = std::clamp((float)kelvin, T[0], T[4]);
    for (int i = 0; i < 4; i++) {
      if (k <= T[i + 1]) {
        return lerp_rgb(C[i], C[i + 1], (k - T[i]) / (T[i + 1] - T[i]));
      }
    }
    return lerp_rgb(C[3], C[4], 1.0f);
  }

  // HSV (hue 0..359, sat 0..1, val 0..1) -> RGB hex for RGB lights
  static uint32_t hsv_to_hex(int hue_deg, float s, float v) {
    float h = (float)wrap_mod(hue_deg, 360) / 60.0f;
    int hi = (int)h % 6;
    float f = h - (int)h;
    float p = v * (1.0f - s);
    float q = v * (1.0f - f * s);
    float t = v * (1.0f - (1.0f - f) * s);
    float r = 0, g = 0, b = 0;
    switch (hi) {
      case 0: r = v; g = t; b = p; break;
      case 1: r = q; g = v; b = p; break;
      case 2: r = p; g = v; b = t; break;
      case 3: r = p; g = q; b = v; break;
      case 4: r = t; g = p; b = v; break;
      default: r = v; g = p; b = q; break;
    }
    return ((uint32_t)(r * 255) << 16) | ((uint32_t)(g * 255) << 8) | (uint32_t)(b * 255);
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

  static const char *climate_mode_icon(const std::string &mode_id_or_zh) {
    if (mode_id_or_zh == "cool" || mode_id_or_zh == "制冷") return "\uE165";      // lucide snowflake
    if (mode_id_or_zh == "heat" || mode_id_or_zh == "制热") return "\uE178";      // lucide hollow sun
    if (mode_id_or_zh == "dry" || mode_id_or_zh == "除湿") return "\uE0B4";       // lucide droplet
    if (mode_id_or_zh == "fan_only" || mode_id_or_zh == "送风") return "\uE1B0";  // lucide wind
    if (mode_id_or_zh == "auto" || mode_id_or_zh == "自动") return "";            // "AUTO" typography
    return "\uE140";                                                              // lucide power
  }

  static uint32_t climate_mode_liquid(const std::string &mode_id_or_zh) {
    if (mode_id_or_zh == "cool" || mode_id_or_zh == "制冷") return 0x2563EB;      // SmartKnob royal blue
    if (mode_id_or_zh == "heat" || mode_id_or_zh == "制热") return 0xC2410C;      // Warm ember orange
    if (mode_id_or_zh == "auto" || mode_id_or_zh == "自动") return 0x059669;      // Crisp emerald
    if (mode_id_or_zh == "fan_only" || mode_id_or_zh == "送风") return 0x0284C7;  // Ocean cyan
    if (mode_id_or_zh == "dry" || mode_id_or_zh == "除湿") return 0x5B21B6;       // SmartKnob deep violet
    return 0x1E293B;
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
    (void)is_on;
    if (key == "room" || key == "home") return "\uE0F5";         // lucide house
    if (key == "scene" || key == "sleep" || key == "moon" ||
        key == "movie" || key == "away") return "\uE47E";        // lucide sparkle
    if (key == "sun") return "\uE178";                           // lucide sun
    if (key == "light") return "\uE1C2";                         // lucide lightbulb
    if (key == "switch") return "\uE140";                        // lucide power
    if (key == "curtain") return "\uE3C0";                       // lucide blinds/curtain
    if (key == "ac" || key == "env" || key == "fan" ||
        key == "fresh_air") return "\uE1B0";                     // lucide wind
    if (key == "check") return "\uE06C";                         // lucide check
    return "\uE140";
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
