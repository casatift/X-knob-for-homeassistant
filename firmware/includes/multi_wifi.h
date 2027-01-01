#pragma once

#include <cstring>
#include <string>
#include <nvs.h>
#include "esphome/core/log.h"
#include "esphome/components/wifi/wifi_component.h"

namespace ha_multi_wifi {

static constexpr const char *TAG = "multi_wifi";
static constexpr const char *NVS_NS = "multi_wifi";
static constexpr const char *NVS_KEY = "profiles";
static constexpr uint32_t STORE_MAGIC = 0x4D574631UL;  // "MWF1"
static constexpr uint8_t STORE_VERSION = 1;
static constexpr size_t MAX_PROFILES = 5;

struct WifiProfile {
  char ssid[33];
  char password[65];
};

struct WifiProfileStore {
  uint32_t magic;
  uint8_t version;
  uint8_t count;
  uint8_t reserved[2];
  WifiProfile entries[MAX_PROFILES];
};

class MultiWifiManager {
 public:
  bool dirty_for_disconnect{false};

  bool load(WifiProfileStore &out) const {
    memset(&out, 0, sizeof(out));
    nvs_handle_t handle;
    if (nvs_open(NVS_NS, NVS_READONLY, &handle) != ESP_OK) {
      return false;
    }
    size_t len = sizeof(out);
    esp_err_t err = nvs_get_blob(handle, NVS_KEY, &out, &len);
    nvs_close(handle);
    if (err != ESP_OK || len != sizeof(out) ||
        out.magic != STORE_MAGIC || out.version != STORE_VERSION ||
        out.count > MAX_PROFILES) {
      memset(&out, 0, sizeof(out));
      return false;
    }
    // Ensure null-termination defensively
    for (uint8_t i = 0; i < out.count; i++) {
      out.entries[i].ssid[32] = '\0';
      out.entries[i].password[64] = '\0';
    }
    return true;
  }

  bool save(const WifiProfileStore &store) const {
    nvs_handle_t handle;
    if (nvs_open(NVS_NS, NVS_READWRITE, &handle) != ESP_OK) {
      ESP_LOGW(TAG, "Failed to open NVS namespace '%s'", NVS_NS);
      return false;
    }
    esp_err_t err = nvs_set_blob(handle, NVS_KEY, &store, sizeof(store));
    if (err == ESP_OK) {
      err = nvs_commit(handle);
    }
    nvs_close(handle);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "Failed to save Wi-Fi profiles (err=%d)", (int) err);
      return false;
    }
    return true;
  }

  // Returns true if NVS was modified
  bool upsert(const char *ssid, const char *password) {
    if (ssid == nullptr || ssid[0] == '\0') return false;
    if (password == nullptr) password = "";

    WifiProfileStore store{};
    load(store);
    store.magic = STORE_MAGIC;
    store.version = STORE_VERSION;

    int existing = -1;
    for (uint8_t i = 0; i < store.count; i++) {
      if (strncmp(store.entries[i].ssid, ssid, 32) == 0) {
        existing = (int) i;
        break;
      }
    }

    if (existing == 0 && strncmp(store.entries[0].password, password, 64) == 0) {
      return false;  // Already most-recent with identical password
    }

    WifiProfile entry{};
    strncpy(entry.ssid, ssid, sizeof(entry.ssid) - 1);
    strncpy(entry.password, password, sizeof(entry.password) - 1);

    if (existing >= 0) {
      for (int i = existing; i > 0; i--) {
        store.entries[i] = store.entries[i - 1];
      }
      store.entries[0] = entry;
    } else {
      uint8_t new_count = (store.count < MAX_PROFILES) ? (store.count + 1) : MAX_PROFILES;
      for (int i = (int) new_count - 1; i > 0; i--) {
        store.entries[i] = store.entries[i - 1];
      }
      store.entries[0] = entry;
      store.count = new_count;
    }

    if (save(store)) {
      ESP_LOGI(TAG, "Saved Wi-Fi profile '%s' (total=%u)", entry.ssid, (unsigned) store.count);
      return true;
    }
    return false;
  }

  bool remove(const char *ssid) {
    if (ssid == nullptr || ssid[0] == '\0') return false;
    WifiProfileStore store{};
    if (!load(store) || store.count == 0) return false;

    int found = -1;
    for (uint8_t i = 0; i < store.count; i++) {
      if (strncmp(store.entries[i].ssid, ssid, 32) == 0) {
        found = (int) i;
        break;
      }
    }
    if (found < 0) return false;

    for (uint8_t i = (uint8_t) found; i + 1 < store.count; i++) {
      store.entries[i] = store.entries[i + 1];
    }
    store.count--;
    memset(&store.entries[store.count], 0, sizeof(WifiProfile));
    if (save(store)) {
      ESP_LOGI(TAG, "Removed Wi-Fi profile '%s' (total=%u)", ssid, (unsigned) store.count);
      return true;
    }
    return false;
  }

  void clear() {
    WifiProfileStore store{};
    store.magic = STORE_MAGIC;
    store.version = STORE_VERSION;
    store.count = 0;
    if (save(store)) {
      ESP_LOGI(TAG, "Cleared all saved Wi-Fi profiles");
    }
  }

  std::string list_csv() const {
    WifiProfileStore store{};
    if (!load(store) || store.count == 0) return "";
    std::string out;
    for (uint8_t i = 0; i < store.count; i++) {
      if (i > 0) out += ", ";
      out += store.entries[i].ssid;
    }
    return out;
  }

  void apply_to_wifi(esphome::wifi::WiFiComponent *wifi, bool force_scan = false) {
    if (wifi == nullptr) return;
    WifiProfileStore store{};
    if (!load(store) || store.count == 0) return;

    const bool had_sta = wifi->has_sta();
    if (store.count > 1 || !had_sta) {
      wifi->clear_sta();
      wifi->init_sta(store.count);
      for (uint8_t i = 0; i < store.count; i++) {
        esphome::wifi::WiFiAP ap{};
        ap.set_ssid(store.entries[i].ssid);
        ap.set_password(store.entries[i].password);
        wifi->add_sta(ap);
      }
      ESP_LOGI(TAG, "Loaded %u Wi-Fi profile(s) into ESPHome STA list", (unsigned) store.count);
      for (uint8_t i = 0; i < store.count; i++) {
        ESP_LOGI(TAG, "  [%u] %s", (unsigned) i, store.entries[i].ssid);
      }
      if (force_scan || !had_sta) {
        wifi->start_scanning();
      }
    }
  }

  void on_boot() {
    auto *wifi = esphome::wifi::global_wifi_component;
    if (wifi == nullptr) return;

    // Import current ESPHome single-STA credential into multi-profile store if present
    if (wifi->has_sta()) {
      auto cur = wifi->get_sta();
      auto ssid_ref = cur.get_ssid();
      auto pass_ref = cur.get_password();
      if (!ssid_ref.empty()) {
        upsert(ssid_ref.c_str(), pass_ref.c_str());
      }
    }

    apply_to_wifi(wifi, false);
  }

  void on_connected() {
    auto *wifi = esphome::wifi::global_wifi_component;
    if (wifi == nullptr || !wifi->has_sta()) return;
    auto cur = wifi->get_sta();
    auto ssid_ref = cur.get_ssid();
    auto pass_ref = cur.get_password();
    if (!ssid_ref.empty()) {
      if (upsert(ssid_ref.c_str(), pass_ref.c_str())) {
        dirty_for_disconnect = true;
      }
    }
  }

  void on_disconnected() {
    auto *wifi = esphome::wifi::global_wifi_component;
    if (wifi == nullptr || !dirty_for_disconnect) return;
    dirty_for_disconnect = false;
    apply_to_wifi(wifi, true);
  }
};

inline MultiWifiManager g_multi_wifi;

}  // namespace ha_multi_wifi
