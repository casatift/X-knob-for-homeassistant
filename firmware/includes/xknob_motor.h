#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rtc_io.h"
#include "driver/spi_master.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace xknob {

static constexpr float kPi = 3.14159265358979323846f;
static constexpr float k2Pi = 6.28318530717958647692f;
static constexpr float kSqrt3Over2 = 0.86602540378443864676f;

// X-Knob verified hardware pins (from SmallPond/X-Knob config.h)
static constexpr int PIN_MO1 = 17;
static constexpr int PIN_MO2 = 16;
static constexpr int PIN_MO3 = 15;
static constexpr int PIN_MT6701_MISO = 1;  // MT6701_SDA
static constexpr int PIN_MT6701_SCLK = 2;  // MT6701_SCL
static constexpr int PIN_MT6701_CS = 42;   // MT6701_SS
static constexpr int PIN_BATTERY_OFF = 7;
static constexpr int PIN_ON_OFF = 18;

static constexpr bool kInvertRotation = true;  // Matches -DXK_INVERT_ROTATION=1
static constexpr int kPolePairs = 7;
static constexpr float kVoltageSupply = 5.0f;
static constexpr float kVoltageLimit = 2.8f;  // Battery-safe stall limit (prevents LiPo/5V boost brownout)

struct HapticConfig {
  int32_t num_positions = 0;            // <=0 means unbounded
  int32_t position = 0;                 // Initial/current logical position
  float position_width_rad = 15.0f * kPi / 180.0f;
  float detent_strength = 2.0f;         // Normal detent stiffness
  float endstop_strength = 4.0f;        // Hard mechanical endstop stiffness
  float snap_point = 1.1f;              // >1 normal detent; ~0.55 for ON/OFF toggle snap
  float tick_strength = 0.0f;           // Haptic click pulse strength on each step crossing
  int tick_ms = 0;                      // Haptic click pulse duration (ms)
};

// Preset haptic profiles matching SmallPond/X-Knob motor.cpp
enum HapticPreset : int {
  HAPTIC_IDLE_FREE = 0,       // Standby: zero torque, wake on twist
  HAPTIC_MENU_DETENTS = 1,    // Bounded coarse detents for Room / Scene / Device lists
  HAPTIC_ON_OFF_SNAP = 2,     // Strong bistable 60-deg ON/OFF toggle switch feel
  HAPTIC_FINE_DIMMER = 3,     // 101-step (0..100% by 1%) ultra-smooth detents with endstops
  HAPTIC_COVER_STEPS = 4,     // 101-step (0..100% by 1%) smooth detents with endstops
  HAPTIC_CLIMATE_TEMP = 5,    // 15-step (16..30 C by 1 C) thermostat detents with endstops
  HAPTIC_COLOR_TEMP = 6,      // Dynamic entity Kelvin range (e.g. 2700..6500K or 2000..9000K) by 50K
  HAPTIC_RGB_HUE = 7,         // Infinite 360-deg circular hue wheel (5 deg/step)
  HAPTIC_LIST_BOUNDED = 8,    // Bounded coarse detents with hard endstops at first & last item
};

class XKnobMotor {
 public:
  void init() {
    if (initialized_) return;

    // 0. Release any deep-sleep GPIO hold from prior power_off() (do NOT reconfigure GPIO5, owned by ESPHome!)
    gpio_deep_sleep_hold_dis();

    // 1. Latch X-Knob power rails immediately (matches power.cpp)
    gpio_config_t pwr_cfg = {};
    pwr_cfg.pin_bit_mask = (1ULL << PIN_BATTERY_OFF) | (1ULL << PIN_ON_OFF);
    pwr_cfg.mode = GPIO_MODE_OUTPUT;
    gpio_config(&pwr_cfg);
    gpio_set_level((gpio_num_t)PIN_BATTERY_OFF, 0);
    gpio_set_level((gpio_num_t)PIN_ON_OFF, 1);

    // Wait for 5V motor boost rail + MT6701 to settle, and wait for user finger to release button (GPIO5 already configured by ESPHome)
    vTaskDelay(pdMS_TO_TICKS(150));
    for (int wait_ms = 0; wait_ms < 2500 && gpio_get_level(GPIO_NUM_5) == 0; wait_ms += 20) {
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(250));

    // 2. Init MT6701 on SPI3_HOST (SPI2_HOST is used by GC9A01 display)
    spi_bus_config_t buscfg = {};
    buscfg.mosi_io_num = -1;
    buscfg.miso_io_num = PIN_MT6701_MISO;
    buscfg.sclk_io_num = PIN_MT6701_SCLK;
    buscfg.quadwp_io_num = -1;
    buscfg.quadhd_io_num = -1;
    spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_DISABLED);

    spi_device_interface_config_t devcfg = {};
    devcfg.clock_speed_hz = 1000000;
    devcfg.mode = 0;
    devcfg.spics_io_num = PIN_MT6701_CS;
    devcfg.queue_size = 1;
    spi_bus_add_device(SPI3_HOST, &devcfg, &mt6701_spi_);

    // 3. Init 3-PWM LEDC on Timer 1, Channels 4/5/6 (avoiding ESPHome backlight channel 0)
    ledc_timer_config_t tcfg = {};
    tcfg.speed_mode = LEDC_LOW_SPEED_MODE;
    tcfg.duty_resolution = LEDC_TIMER_10_BIT;
    tcfg.timer_num = LEDC_TIMER_1;
    tcfg.freq_hz = 25000;
    tcfg.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&tcfg);

    const int pins[3] = {PIN_MO1, PIN_MO2, PIN_MO3};
    const ledc_channel_t chs[3] = {LEDC_CHANNEL_4, LEDC_CHANNEL_5, LEDC_CHANNEL_6};
    for (int i = 0; i < 3; i++) {
      ledc_channel_config_t ccfg = {};
      ccfg.gpio_num = pins[i];
      ccfg.speed_mode = LEDC_LOW_SPEED_MODE;
      ccfg.channel = chs[i];
      ccfg.timer_sel = LEDC_TIMER_1;
      ccfg.duty = 0;
      ccfg.hpoint = 0;
      ledc_channel_config(&ccfg);
    }

    // 4. Calibrate electric zero angle & sensor direction
    calibrate_foc();

    // 5. Start real-time FOC task pinned to Core 1
    initialized_ = true;
    xTaskCreatePinnedToCore(
        task_trampoline,
        "XKnobFOC",
        4096,
        this,
        configMAX_PRIORITIES - 2,
        &task_handle_,
        1);
  }

  void set_config(const HapticConfig &cfg) {
    portENTER_CRITICAL(&mux_);
    pending_cfg_ = cfg;
    has_pending_cfg_ = true;
    sleeping_ = false;
    portEXIT_CRITICAL(&mux_);
  }

  void set_preset(HapticPreset preset, int32_t num_positions, int32_t init_pos) {
    HapticConfig c;
    switch (preset) {
      case HAPTIC_IDLE_FREE:
        c.num_positions = 0;
        c.position = 0;
        c.position_width_rad = 10.0f * kPi / 180.0f;
        c.detent_strength = 0.0f;
        c.endstop_strength = 0.0f;
        c.snap_point = 1.1f;
        break;
      case HAPTIC_MENU_DETENTS:
        // Infinite circular selection with crisp, refined tactile clicks (no endstop wall!)
        c.num_positions = 0;
        c.position = init_pos;
        c.position_width_rad = 24.0f * kPi / 180.0f;
        c.detent_strength = 2.0f;
        c.endstop_strength = 0.0f;
        c.snap_point = 1.05f;
        c.tick_strength = 2.2f;
        c.tick_ms = 5;
        break;
      case HAPTIC_ON_OFF_SNAP:
        // Strong bistable 60-deg toggle switch feel
        c.num_positions = 2;
        c.position = std::clamp<int32_t>(init_pos, 0, 1);
        c.position_width_rad = 60.0f * kPi / 180.0f;
        c.detent_strength = 2.4f;
        c.endstop_strength = 4.5f;
        c.snap_point = 0.55f;
        c.tick_strength = 2.4f;
        c.tick_ms = 10;
        break;
      case HAPTIC_FINE_DIMMER:
        // 0..100% by 1%: light crisp camera-dial micro-ticks + battery-safe wall at 0% & 100%
        c.num_positions = 101;
        c.position = std::clamp<int32_t>(init_pos, 0, 100);
        c.position_width_rad = 3.0f * kPi / 180.0f;
        c.detent_strength = 1.6f;
        c.endstop_strength = 4.5f;
        c.snap_point = 1.05f;
        c.tick_strength = 1.8f;
        c.tick_ms = 4;
        break;
      case HAPTIC_COVER_STEPS:
        // 0..100% by 1%: light crisp micro-ticks + battery-safe wall at 0% & 100%
        c.num_positions = 101;
        c.position = std::clamp<int32_t>(init_pos, 0, 100);
        c.position_width_rad = 3.0f * kPi / 180.0f;
        c.detent_strength = 1.6f;
        c.endstop_strength = 4.5f;
        c.snap_point = 1.05f;
        c.tick_strength = 1.8f;
        c.tick_ms = 4;
        break;
      case HAPTIC_CLIMATE_TEMP: {
        // Discrete thermostat / multi-speed fan clicks + battery-safe endstops
        int32_t steps = std::clamp<int32_t>(num_positions > 0 ? num_positions : 15, 2, 40);
        c.num_positions = steps;
        c.position = std::clamp<int32_t>(init_pos, 0, steps - 1);
        c.position_width_rad = (steps <= 6 ? 24.0f : 12.0f) * kPi / 180.0f;
        c.detent_strength = 2.0f;
        c.endstop_strength = 4.5f;
        c.snap_point = 1.05f;
        c.tick_strength = 2.0f;
        c.tick_ms = 5;
        break;
      }
      case HAPTIC_COLOR_TEMP: {
        int32_t steps = std::clamp<int32_t>(num_positions, 2, 200);
        c.num_positions = steps;
        c.position = std::clamp<int32_t>(init_pos, 0, steps - 1);
        c.position_width_rad = (steps > 100 ? 2.5f : 3.5f) * kPi / 180.0f;
        c.detent_strength = 1.8f;
        c.endstop_strength = 4.5f;
        c.snap_point = 1.05f;
        c.tick_strength = 1.8f;
        c.tick_ms = 4;
        break;
      }
      case HAPTIC_RGB_HUE:
        c.num_positions = 0;
        c.position = init_pos;
        c.position_width_rad = 5.0f * kPi / 180.0f;
        c.detent_strength = 1.2f;
        c.endstop_strength = 0.0f;
        c.snap_point = 1.05f;
        c.tick_strength = 1.5f;
        c.tick_ms = 4;
        break;
      case HAPTIC_LIST_BOUNDED: {
        // Non-circular bounded list with crisp 24-deg detents and battery-safe endstops
        int32_t steps = std::max<int32_t>(1, num_positions);
        c.num_positions = steps;
        c.position = std::clamp<int32_t>(init_pos, 0, steps - 1);
        c.position_width_rad = 24.0f * kPi / 180.0f;
        c.detent_strength = 2.0f;
        c.endstop_strength = 4.5f;
        c.snap_point = 1.05f;
        c.tick_strength = 2.0f;
        c.tick_ms = 5;
        break;
      }
    }
    set_config(c);
  }

  void set_sleeping(bool sleep) {
    portENTER_CRITICAL(&mux_);
    sleeping_ = sleep;
    portEXIT_CRITICAL(&mux_);
  }

  // Trigger crisp high-frequency zero-displacement vibration pulse (never rotates the knob!)
  void shake(float strength = 2.4f, int half_period_ms = 3, int pulses = 1) {
    portENTER_CRITICAL(&mux_);
    shake_strength_ = std::clamp(strength, 0.8f, 3.6f);
    shake_half_ms_ = std::clamp(half_period_ms, 2, 5);
    shake_pulses_ = std::clamp(pulses, 1, 3);
    shake_req_ = true;
    portEXIT_CRITICAL(&mux_);
  }

  // Hardware power-off (matches SmallPond/X-Knob power.cpp: double-pulse GPIO7 + deep sleep on USB)
  void power_off() {
    set_sleeping(true);
    vTaskDelay(pdMS_TO_TICKS(20));
    disable_pwm();
    gpio_set_level((gpio_num_t)PIN_BATTERY_OFF, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level((gpio_num_t)PIN_BATTERY_OFF, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_set_level((gpio_num_t)PIN_BATTERY_OFF, 1);

    rtc_gpio_init(GPIO_NUM_5);
    rtc_gpio_pullup_en(GPIO_NUM_5);
    rtc_gpio_pulldown_dis(GPIO_NUM_5);
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_5, 0);
    esp_deep_sleep_start();
  }

  // Poll from Core 0 (LVGL/ESPHome loop). Returns true if logical detent position changed.
  bool consume_position(int32_t &out_pos, bool &out_endstop) {
    bool changed = pos_dirty_.exchange(false);
    out_pos = latest_pos_.load();
    out_endstop = latest_outbound_.load();
    return changed;
  }

  // Check if user rotated the knob significantly while sleeping (to wake up)
  bool consume_wake_motion() {
    return wake_motion_.exchange(false);
  }

  // Continuous visual angle in radians (0 = 12 o'clock, increases clockwise),
  // including SmartKnob-style logarithmic rubber-band overshoot at endstops.
  float get_visual_angle_rad() const {
    return latest_visual_rad_.load();
  }

 private:
  static float normalize_angle(float a) {
    float r = fmodf(a, k2Pi);
    return r >= 0.0f ? r : (r + k2Pi);
  }

  float read_raw_angle() {
    uint8_t rx[2] = {0, 0};
    spi_transaction_t t = {};
    t.length = 16;
    t.rxlength = 16;
    t.rx_buffer = rx;
    if (spi_device_polling_transmit(mt6701_spi_, &t) != ESP_OK) {
      return last_raw_angle_;
    }
    uint16_t raw = ((uint16_t)rx[0] << 8) | rx[1];
    raw >>= 2;  // 14-bit magnetic angle
    float rad = (float)raw * k2Pi / 16384.0f;
    last_raw_angle_ = rad;
    return rad;
  }

  void update_sensor() {
    int64_t now_us = esp_timer_get_time();
    float raw = read_raw_angle();
    float d_angle = raw - prev_raw_angle_;
    if (fabsf(d_angle) > 0.8f * k2Pi) {
      full_rotations_ += (d_angle > 0.0f) ? -1 : 1;
    }
    prev_raw_angle_ = raw;
    float new_angle = (float)full_rotations_ * k2Pi + raw;

    float dt = (float)(now_us - prev_sensor_us_) * 1e-6f;
    if (dt > 1e-4f && dt < 0.2f) {
      float inst_vel = (new_angle - shaft_angle_) / dt;
      // Low-pass filter (Tf = 0.01s)
      float alpha = 0.01f / (0.01f + dt);
      shaft_velocity_ = alpha * shaft_velocity_ + (1.0f - alpha) * inst_vel;
    }
    shaft_angle_ = new_angle;
    prev_sensor_us_ = now_us;
  }

  void set_phase_voltage(float uq, float ud, float angle_el) {
    uq = std::clamp(uq, -kVoltageLimit, kVoltageLimit);
    ud = std::clamp(ud, -kVoltageLimit, kVoltageLimit);

    float ca = cosf(angle_el);
    float sa = sinf(angle_el);
    float u_alpha = ud * ca - uq * sa;
    float u_beta = ud * sa + uq * ca;

    float ua = u_alpha;
    float ub = -0.5f * u_alpha + kSqrt3Over2 * u_beta;
    float uc = -0.5f * u_alpha - kSqrt3Over2 * u_beta;

    float umin = std::min(ua, std::min(ub, uc));
    float umax = std::max(ua, std::max(ub, uc));
    float center = 0.5f * kVoltageSupply - 0.5f * (umin + umax);

    const float vals[3] = {ua + center, ub + center, uc + center};
    const ledc_channel_t chs[3] = {LEDC_CHANNEL_4, LEDC_CHANNEL_5, LEDC_CHANNEL_6};
    for (int i = 0; i < 3; i++) {
      float dc = std::clamp(vals[i] / kVoltageSupply, 0.0f, 1.0f);
      uint32_t duty = (uint32_t)(dc * 1023.0f);
      ledc_set_duty(LEDC_LOW_SPEED_MODE, chs[i], duty);
      ledc_update_duty(LEDC_LOW_SPEED_MODE, chs[i]);
    }
  }

  void disable_pwm() {
    const ledc_channel_t chs[3] = {LEDC_CHANNEL_4, LEDC_CHANNEL_5, LEDC_CHANNEL_6};
    for (int i = 0; i < 3; i++) {
      ledc_set_duty(LEDC_LOW_SPEED_MODE, chs[i], 0);
      ledc_update_duty(LEDC_LOW_SPEED_MODE, chs[i]);
    }
  }

  void calibrate_foc() {
    calibrated_ = false;
    for (int attempt = 0; attempt < 3; attempt++) {
      prev_raw_angle_ = read_raw_angle();
      prev_sensor_us_ = esp_timer_get_time();
      full_rotations_ = 0;
      shaft_angle_ = prev_raw_angle_;

      // Move electrical angle forward using Uq (exact SimpleFOC alignment convention!)
      float mid_angle = shaft_angle_;
      for (int i = 0; i <= 100; i++) {
        float angle = 1.5f * kPi + (float)i * (k2Pi / 100.0f);
        set_phase_voltage(1.6f, 0.0f, angle);
        update_sensor();
        vTaskDelay(pdMS_TO_TICKS(3));
      }
      float end_angle = shaft_angle_;
      float delta = end_angle - mid_angle;

      // Expect ~51 deg (0.89 rad) mechanical travel for 1 electrical revolution of 7PP motor.
      // Reject if user finger held the knob still during wake-up!
      if (fabsf(delta) < 0.25f) {
        disable_pwm();
        vTaskDelay(pdMS_TO_TICKS(350));
        continue;
      }

      sensor_dir_ = (delta >= 0.0f) ? 1.0f : -1.0f;

      // Align rotor to Uq at 3*PI/2 to capture exact zero electrical offset
      set_phase_voltage(1.6f, 0.0f, 1.5f * kPi);
      vTaskDelay(pdMS_TO_TICKS(450));
      update_sensor();
      zero_electric_angle_ = normalize_angle(sensor_dir_ * (float)kPolePairs * read_raw_angle());
      disable_pwm();
      calibrated_ = true;
      return;
    }
    disable_pwm();
  }

  float electrical_angle() const {
    return normalize_angle(sensor_dir_ * (float)kPolePairs * last_raw_angle_ - zero_electric_angle_);
  }

  static void task_trampoline(void *arg) {
    static_cast<XKnobMotor *>(arg)->foc_loop();
  }

  void foc_loop() {
    static constexpr float kDeadZonePct = 0.2f;
    static constexpr float kDeadZoneRad = 1.0f * kPi / 180.0f;
    static constexpr float kIdleVelAlpha = 0.001f;
    static constexpr float kIdleVelTh = 0.05f;
    static constexpr uint32_t kIdleDelayMs = 500;
    static constexpr float kIdleMaxAngle = 5.0f * kPi / 180.0f;
    static constexpr float kIdleCorrAlpha = 0.0005f;

    update_sensor();
    float mech_angle = sensor_dir_ * shaft_angle_;
    float signed_angle = kInvertRotation ? -mech_angle : mech_angle;
    float current_detent_center = signed_angle;
    float sleep_ref_angle = signed_angle;
    float idle_vel_ewma = 0.0f;
    int64_t last_idle_start_ms = 0;

    while (true) {
      // Check pending haptic profile update
      bool is_sleep = false;
      bool do_shake = false;
      float shake_str = 0.0f;
      int shake_ms = 12;
      int shake_cnt = 1;

      portENTER_CRITICAL(&mux_);
      if (has_pending_cfg_) {
        cfg_ = pending_cfg_;
        has_pending_cfg_ = false;
        float ma = sensor_dir_ * shaft_angle_;
        current_detent_center = kInvertRotation ? -ma : ma;
        latest_pos_.store(cfg_.position);
        pos_dirty_.store(false);
      }
      is_sleep = sleeping_;
      if (shake_req_) {
        do_shake = true;
        shake_str = shake_strength_;
        shake_ms = shake_half_ms_;
        shake_cnt = shake_pulses_;
        shake_req_ = false;
      }
      portEXIT_CRITICAL(&mux_);

      update_sensor();
      mech_angle = sensor_dir_ * shaft_angle_;
      signed_angle = kInvertRotation ? -mech_angle : mech_angle;

      if (do_shake && !is_sleep) {
        // Ultra-short balanced +/- micro-bursts: crisp tactile "tick" with zero net rotation
        for (int p = 0; p < shake_cnt; p++) {
          for (int i = 0; i < shake_ms; i++) {
            update_sensor();
            set_phase_voltage(shake_str, 0.0f, electrical_angle());
            vTaskDelay(1);
          }
          for (int i = 0; i < shake_ms; i++) {
            update_sensor();
            set_phase_voltage(-shake_str, 0.0f, electrical_angle());
            vTaskDelay(1);
          }
          disable_pwm();
          if (p + 1 < shake_cnt) {
            vTaskDelay(pdMS_TO_TICKS(28));
          }
        }
        // Re-anchor detent center to current angle so click never causes a false step
        update_sensor();
        float ma_post = sensor_dir_ * shaft_angle_;
        current_detent_center = kInvertRotation ? -ma_post : ma_post;
        continue;
      }

      if (is_sleep) {
        disable_pwm();
        if (fabsf(signed_angle - sleep_ref_angle) > 15.0f * kPi / 180.0f) {
          sleep_ref_angle = signed_angle;
          wake_motion_.store(true);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      } else {
        sleep_ref_angle = signed_angle;
      }

      // Idle center drift correction (eliminates hum/heat when at rest)
      idle_vel_ewma = shaft_velocity_ * kIdleVelAlpha + idle_vel_ewma * (1.0f - kIdleVelAlpha);
      int64_t now_ms = esp_timer_get_time() / 1000;
      if (fabsf(idle_vel_ewma) > kIdleVelTh) {
        last_idle_start_ms = 0;
      } else if (last_idle_start_ms == 0) {
        last_idle_start_ms = now_ms;
      }

      if (last_idle_start_ms > 0 && (now_ms - last_idle_start_ms) > kIdleDelayMs &&
          fabsf(signed_angle - current_detent_center) < kIdleMaxAngle) {
        current_detent_center =
            signed_angle * kIdleCorrAlpha + current_detent_center * (1.0f - kIdleCorrAlpha);
      }

      float angle_to_center = signed_angle - current_detent_center;

      // Detent snapping logic + crisp haptic tick pulse on every step crossing!
      int stepped_dir = 0;
      if (angle_to_center > cfg_.position_width_rad * cfg_.snap_point &&
          (cfg_.num_positions <= 0 || cfg_.position > 0)) {
        current_detent_center += cfg_.position_width_rad;
        angle_to_center -= cfg_.position_width_rad;
        cfg_.position--;
        latest_pos_.store(cfg_.position);
        pos_dirty_.store(true);
        stepped_dir = -1;
      } else if (angle_to_center < -cfg_.position_width_rad * cfg_.snap_point &&
                 (cfg_.num_positions <= 0 || cfg_.position < cfg_.num_positions - 1)) {
        current_detent_center -= cfg_.position_width_rad;
        angle_to_center += cfg_.position_width_rad;
        cfg_.position++;
        latest_pos_.store(cfg_.position);
        pos_dirty_.store(true);
        stepped_dir = 1;
      }

      if (stepped_dir != 0 && cfg_.tick_strength > 0.1f && cfg_.tick_ms > 0) {
        float pulse = (kInvertRotation ? -1.0f : 1.0f) * (float)stepped_dir * cfg_.tick_strength;
        for (int i = 0; i < cfg_.tick_ms; i++) {
          update_sensor();
          set_phase_voltage(pulse, 0.0f, electrical_angle());
          vTaskDelay(1);
        }
        continue;
      }

      // Dead-zone clamp (small, disabled completely at mechanical endstops!)
      float dz = std::clamp(
          angle_to_center,
          fmaxf(-cfg_.position_width_rad * 0.12f, -0.5f * kPi / 180.0f),
          fminf(cfg_.position_width_rad * 0.12f, 0.5f * kPi / 180.0f));

      // Mechanical endstop check (hard physical wall at 0 and num_positions-1)
      bool out_of_bounds =
          cfg_.num_positions > 0 &&
          ((angle_to_center > 0.0f && cfg_.position == 0) ||
           (angle_to_center < 0.0f && cfg_.position == cfg_.num_positions - 1));
      latest_outbound_.store(out_of_bounds);

      // Export continuous physical angle with SmartKnob-style logarithmic endstop rubber-banding
      if (cfg_.position_width_rad > 1e-4f) {
        float sub_unit = -angle_to_center / cfg_.position_width_rad;
        float sub_rad = sub_unit * cfg_.position_width_rad;
        const float kOverScale = 5.0f * kPi / 180.0f;
        if (cfg_.num_positions > 0) {
          if (cfg_.position == 0 && sub_unit < 0.0f) {
            sub_rad = -logf(1.0f + (-sub_rad) / kOverScale) * kOverScale;
          } else if (cfg_.position == cfg_.num_positions - 1 && sub_unit > 0.0f) {
            sub_rad = logf(1.0f + sub_rad / kOverScale) * kOverScale;
          }
        }
        latest_visual_rad_.store((float)cfg_.position * cfg_.position_width_rad + sub_rad);
      }

      if (!calibrated_ || fabsf(shaft_velocity_) > 60.0f ||
          (!out_of_bounds && cfg_.detent_strength <= 0.001f)) {
        disable_pwm();
      } else {
        float kp = out_of_bounds ? (cfg_.endstop_strength * 3.8f) : (cfg_.detent_strength * 3.8f);
        float kd = out_of_bounds ? 0.05f : 0.015f;
        float limit = out_of_bounds ? kVoltageLimit : 2.2f;
        float err = out_of_bounds ? (-angle_to_center) : (-angle_to_center + dz);
        float mech_vel = sensor_dir_ * shaft_velocity_;
        float signed_vel = kInvertRotation ? -mech_vel : mech_vel;
        float torque = std::clamp(kp * err - kd * signed_vel, -limit, limit);
        if (kInvertRotation) {
          torque = -torque;
        }
        // Only apply rest deadband when inside bounds (never soften the endstop wall!)
        if (!out_of_bounds && fabsf(err) < 0.006f && fabsf(signed_vel) < 0.12f) {
          torque = 0.0f;
        }
        set_phase_voltage(torque, 0.0f, electrical_angle());
      }

      vTaskDelay(1);
    }
  }

  bool initialized_ = false;
  bool calibrated_ = false;
  spi_device_handle_t mt6701_spi_ = nullptr;
  TaskHandle_t task_handle_ = nullptr;
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;

  float last_raw_angle_ = 0.0f;
  float prev_raw_angle_ = 0.0f;
  int32_t full_rotations_ = 0;
  float shaft_angle_ = 0.0f;
  float shaft_velocity_ = 0.0f;
  int64_t prev_sensor_us_ = 0;
  float sensor_dir_ = 1.0f;
  float zero_electric_angle_ = 0.0f;

  HapticConfig cfg_{};
  HapticConfig pending_cfg_{};
  bool has_pending_cfg_ = false;
  bool sleeping_ = false;
  bool shake_req_ = false;
  float shake_strength_ = 3.0f;
  int shake_half_ms_ = 12;
  int shake_pulses_ = 1;

  std::atomic<int32_t> latest_pos_{0};
  std::atomic<bool> latest_outbound_{false};
  std::atomic<bool> pos_dirty_{false};
  std::atomic<bool> wake_motion_{false};
  std::atomic<float> latest_visual_rad_{0.0f};
};

inline XKnobMotor g_motor;

}  // namespace xknob
