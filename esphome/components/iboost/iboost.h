// ESPHome component for the Marlec iBoost+ solar immersion controller.
// Based on the original work by JNSwanson, MIT License, Copyright (c) 2023 JNSwanson.

#pragma once

#include <cstdint>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/cc1101/cc1101.h"

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif

namespace esphome::iboost {

class IBoost : public Component, public cc1101::CC1101Listener {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  // After the radio, so the frequency correction lands on a configured chip
  float get_setup_priority() const override { return setup_priority::LATE; }

  void on_packet(const std::vector<uint8_t> &packet, float freq_offset, float rssi, uint8_t lqi) override;

  void set_radio(cc1101::CC1101Component *radio) { this->radio_ = radio; }
  void set_frequency(float frequency) { this->frequency_ = frequency; }
  void set_auto_tune(bool auto_tune) { this->auto_tune_ = auto_tune; }

  // Asks the iBoost for a manual boost of the given minutes. 0 cancels a running boost.
  void boost(uint8_t minutes);
  void set_inhibit(bool inhibit);
  void set_boost_minutes(uint8_t minutes) { this->boost_minutes_ = minutes; }
  uint8_t get_boost_minutes() const { return this->boost_minutes_; }

#ifdef USE_SENSOR
  SUB_SENSOR(heating_import)
  SUB_SENSOR(heating_power)
  SUB_SENSOR(heating_today)
  SUB_SENSOR(heating_yesterday)
  SUB_SENSOR(heating_last_7)
  SUB_SENSOR(heating_last_28)
  SUB_SENSOR(heating_last_gt)
  SUB_SENSOR(heating_boost_time)
  SUB_SENSOR(signal_lqi)
  SUB_SENSOR(signal_rssi)
  SUB_SENSOR(frequency_offset)
  SUB_SENSOR(frequency_correction)
#endif
#ifdef USE_TEXT_SENSOR
  SUB_TEXT_SENSOR(heating_mode)
  SUB_TEXT_SENSOR(heating_warn)
#endif

 protected:
  void handle_iboost_(const std::vector<uint8_t> &packet);
  void handle_sender_(const std::vector<uint8_t> &packet);
  void send_request_();
  void transmit_(const uint8_t *data, size_t len, const char *what);
  void add_tuning_sample_(float offset);
  void apply_frequency_();

  cc1101::CC1101Component *radio_{nullptr};
  float frequency_{868.3e6f};
  bool auto_tune_{true};

  // Address of the sender, learned from the strongest buddy or sender packet heard
  uint8_t address_[2]{};
  uint8_t address_lqi_{255};
  bool address_valid_{false};

  uint32_t rx_ms_{0};
  uint32_t ping_ms_{0};
  uint8_t request_{0};

  uint8_t boost_minutes_{15};
  uint8_t boost_request_minutes_{0};
  bool boost_pending_{false};

  bool inhibit_{false};
  bool inhibit_pending_{false};
  uint8_t inhibit_packet_[44]{};

  bool battery_low_{false};
  bool have_battery_state_{false};

  // Values from the last saved-energy reply of each kind, so a zero reply cannot wipe a known total
  int32_t today_{0};
  int32_t yesterday_{0};
  int32_t last_7_{0};
  int32_t last_28_{0};
  int32_t total_{0};

  // Automatic tuning: frequency offsets measured by the radio are averaged, then folded into a
  // correction that is saved so it survives a restart
  float offset_sum_{0};
  uint8_t offset_count_{0};
  float correction_{0};
  bool correction_pending_{false};
  ESPPreferenceObject pref_;
};

#ifdef USE_BUTTON
class BoostButton : public button::Button, public Parented<IBoost> {
 protected:
  void press_action() override { this->parent_->boost(this->parent_->get_boost_minutes()); }
};

class CancelBoostButton : public button::Button, public Parented<IBoost> {
 protected:
  void press_action() override { this->parent_->boost(0); }
};
#endif

#ifdef USE_NUMBER
class BoostTimeNumber : public number::Number, public Component, public Parented<IBoost> {
 public:
  void setup() override;
  void set_initial_value(float value) { this->initial_value_ = value; }

 protected:
  void control(float value) override;

  float initial_value_{15};
  ESPPreferenceObject pref_;
};
#endif

#ifdef USE_SWITCH
class InhibitSwitch : public switch_::Switch, public Component, public Parented<IBoost> {
 public:
  void setup() override { this->restore(false); }

 protected:
  void write_state(bool state) override {
    this->parent_->set_inhibit(state);
    this->publish_state(state);
  }
};
#endif

}  // namespace esphome::iboost
