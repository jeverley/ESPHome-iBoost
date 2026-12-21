// ESPHome component for the Marlec iBoost+ solar immersion controller.
// Based on the original work by JNSwanson, MIT License, Copyright (c) 2023 JNSwanson.

#include "iboost.h"

#include <cmath>
#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::iboost {

static const char *const TAG = "iboost";

// Packet types, the third byte of every packet
static const uint8_t PACKET_SENDER = 0x01;
static const uint8_t PACKET_BUDDY = 0x21;
static const uint8_t PACKET_IBOOST = 0x22;

static const uint8_t SENDER_PACKET_LENGTH = 44;
static const uint8_t BUDDY_PACKET_LENGTH = 29;
static const uint8_t IBOOST_MIN_LENGTH = 29;
static const uint8_t SENDER_FLAG_BATTERY_LOW = 0x02;

// Each request asks for one saved-energy figure; the iBoost answers with the same code
static const uint8_t SAVED_TODAY = 0xCA;
static const uint8_t SAVED_YESTERDAY = 0xCB;
static const uint8_t SAVED_LAST_7 = 0xCC;
static const uint8_t SAVED_LAST_28 = 0xCD;
static const uint8_t SAVED_TOTAL = 0xCE;

static const uint32_t PING_INTERVAL_MS = 10000;
// Requests go out in the quiet gap one to two seconds after the last packet heard, as the
// original firmware does, so they do not talk over the sender or the iBoost
static const uint32_t REQUEST_GAP_MIN_MS = 1000;
static const uint32_t REQUEST_GAP_MAX_MS = 2000;

static const uint8_t TUNE_SAMPLES = 16;
// One step of the radio's frequency estimate is about 1.6 kHz, so smaller means are noise
static const float TUNE_DEADBAND_HZ = 2000.0f;
// Beyond this the module is faulty or tuned to the wrong band, and chasing it would make things worse
static const float TUNE_MAX_CORRECTION_HZ = 100000.0f;

static int16_t read_le16(const uint8_t *data) { return static_cast<int16_t>(data[0] | (data[1] << 8)); }

static int32_t read_le32(const uint8_t *data) {
  return static_cast<int32_t>(static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
                              (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24));
}

static const char *packet_type_name(uint8_t type) {
  switch (type) {
    case PACKET_SENDER:
      return "sender";
    case PACKET_BUDDY:
      return "buddy";
    case PACKET_IBOOST:
      return "iBoost";
    default:
      return "unknown";
  }
}

void IBoost::setup() {
  this->pref_ = global_preferences->make_preference<float>(fnv1_hash("iboost_frequency_correction"));
  float saved;
  if (this->auto_tune_ && this->pref_.load(&saved) && std::isfinite(saved) &&
      std::fabs(saved) <= TUNE_MAX_CORRECTION_HZ) {
    this->correction_ = saved;
  }
  this->apply_frequency_();
}

void IBoost::dump_config() {
  ESP_LOGCONFIG(TAG,
                "iBoost:\n"
                "  Frequency: %.3f MHz\n"
                "  Automatic tuning: %s\n"
                "  Frequency correction: %.0f Hz",
                this->frequency_ / 1e6f, YESNO(this->auto_tune_), this->correction_);
}

void IBoost::loop() {
  if (this->correction_pending_) {
    this->correction_pending_ = false;
    this->apply_frequency_();
  }

  if (this->inhibit_pending_) {
    this->inhibit_pending_ = false;
    this->transmit_(this->inhibit_packet_, sizeof(this->inhibit_packet_), "inhibit");
  }

  if (!this->address_valid_)
    return;
  const uint32_t now = millis();
  if (now - this->ping_ms_ <= PING_INTERVAL_MS && !this->boost_pending_)
    return;
  const uint32_t since_rx = now - this->rx_ms_;
  if (since_rx <= REQUEST_GAP_MIN_MS || since_rx >= REQUEST_GAP_MAX_MS)
    return;
  this->send_request_();
  this->ping_ms_ = now;
}

void IBoost::send_request_() {
  if (this->request_ < SAVED_TODAY || this->request_ > SAVED_TOTAL)
    this->request_ = SAVED_TODAY;

  uint8_t packet[BUDDY_PACKET_LENGTH]{};
  packet[0] = this->address_[0];
  packet[1] = this->address_[1];
  packet[2] = PACKET_BUDDY;
  packet[3] = 0x08;
  packet[4] = 0x92;
  packet[5] = 0x07;
  packet[8] = 0x24;
  packet[10] = 0xA0;
  packet[11] = 0xA0;
  packet[12] = this->request_;
  packet[14] = 0xA0;
  packet[15] = 0xA0;
  packet[16] = 0xC8;
  if (this->boost_pending_) {
    packet[3] = 0x18;
    packet[17] = this->boost_request_minutes_;
    this->boost_pending_ = false;
    ESP_LOGI(TAG, "Requesting a boost of %u minutes", this->boost_request_minutes_);
  }
  this->transmit_(packet, sizeof(packet), "request");
  this->request_++;
}

void IBoost::transmit_(const uint8_t *data, size_t len, const char *what) {
  cc1101::CC1101Error error = this->radio_->transmit_packet(data, len);
  if (error != cc1101::CC1101Error::NONE) {
    ESP_LOGW(TAG, "Failed to send %s packet (error %d)", what, static_cast<int>(error));
  } else {
    ESP_LOGV(TAG, "Sent %s packet", what);
  }
}

void IBoost::boost(uint8_t minutes) {
  this->boost_request_minutes_ = minutes;
  this->boost_pending_ = true;
  if (!this->address_valid_)
    ESP_LOGW(TAG, "Boost queued, but no sender heard yet to address it with");
}

void IBoost::set_inhibit(bool inhibit) {
  this->inhibit_ = inhibit;
  ESP_LOGI(TAG, "Inhibit %s", inhibit ? "on, sender readings will be answered with zero current" : "off");
}

void IBoost::on_packet(const std::vector<uint8_t> &packet, float freq_offset, float rssi, uint8_t lqi) {
  if (packet.size() < 4)
    return;
  const uint8_t type = packet[2];
  const size_t size = packet.size();
  this->rx_ms_ = millis();
  ESP_LOGD(TAG, "Packet from %s, address %02X%02X, length %u, RSSI %.0f dBm, LQI %u, offset %.0f Hz",
           packet_type_name(type), packet[0], packet[1], static_cast<unsigned>(size), rssi, lqi, freq_offset);

#ifdef USE_SENSOR
  if (this->signal_lqi_sensor_ != nullptr)
    this->signal_lqi_sensor_->publish_state(lqi);
  if (this->signal_rssi_sensor_ != nullptr)
    this->signal_rssi_sensor_->publish_state(rssi);
  if (this->frequency_offset_sensor_ != nullptr)
    this->frequency_offset_sensor_->publish_state(freq_offset);
#endif

  const bool sender_or_buddy =
      (type == PACKET_BUDDY && size == BUDDY_PACKET_LENGTH) || (type == PACKET_SENDER && size == SENDER_PACKET_LENGTH);
  // A lower LQI is a cleaner signal, so the closest installation wins when a neighbour's is in range
  if (sender_or_buddy && lqi < this->address_lqi_) {
    this->address_lqi_ = lqi;
    this->address_[0] = packet[0];
    this->address_[1] = packet[1];
    this->address_valid_ = true;
    ESP_LOGI(TAG, "Using address %02X%02X", packet[0], packet[1]);
  }

  if (type == PACKET_IBOOST || sender_or_buddy)
    this->add_tuning_sample_(freq_offset);

  if (type == PACKET_IBOOST) {
    this->handle_iboost_(packet);
  } else if (type == PACKET_SENDER && size == SENDER_PACKET_LENGTH) {
    this->handle_sender_(packet);
  }
}

void IBoost::handle_iboost_(const std::vector<uint8_t> &packet) {
  if (packet.size() < IBOOST_MIN_LENGTH) {
    ESP_LOGW(TAG, "iBoost packet too short: %u bytes", static_cast<unsigned>(packet.size()));
    return;
  }
  const uint8_t *p = packet.data();
  const int16_t heating = read_le16(&p[16]);
  const int32_t import = read_le32(&p[18]);
  const int32_t saved = read_le32(&p[25]);
  const bool water_heating = p[6] == 0;
  const bool cylinder_hot = p[7] != 0;
  const bool overheat = p[13] != 0;
  const uint8_t boost_remaining = p[5];
  const uint8_t saved_kind = p[24];

  ESP_LOGD(TAG, "Heating %d W, import %ld, saved 0x%02X = %ld, boost %u min", heating, static_cast<long>(import),
           saved_kind, static_cast<long>(saved), boost_remaining);

#ifdef USE_TEXT_SENSOR
  if (this->heating_mode_text_sensor_ != nullptr) {
    const char *mode;
    if (overheat) {
      mode = "Overheat. Check Vents";
    } else if (cylinder_hot) {
      mode = "Water Tank HOT";
    } else if (boost_remaining > 0) {
      mode = "Manual Boost ON";
    } else if (water_heating) {
      mode = "Heating by Solar";
    } else {
      mode = "Water Heating OFF";
    }
    this->heating_mode_text_sensor_->publish_state(mode);
  }
#endif

#ifdef USE_SENSOR
  if (this->heating_import_sensor_ != nullptr)
    this->heating_import_sensor_->publish_state(import / 360);
  if (this->heating_power_sensor_ != nullptr)
    this->heating_power_sensor_->publish_state(heating);
  if (this->heating_boost_time_sensor_ != nullptr)
    this->heating_boost_time_sensor_->publish_state(boost_remaining);

  // Today and yesterday can genuinely be zero; the longer totals only go to zero on a bad reply
  switch (saved_kind) {
    case SAVED_TODAY:
      this->today_ = saved;
      if (this->heating_today_sensor_ != nullptr)
        this->heating_today_sensor_->publish_state(saved);
      break;
    case SAVED_YESTERDAY:
      this->yesterday_ = saved;
      if (this->heating_yesterday_sensor_ != nullptr)
        this->heating_yesterday_sensor_->publish_state(saved);
      break;
    case SAVED_LAST_7:
      if (saved > 0) {
        this->last_7_ = saved;
        if (this->heating_last_7_sensor_ != nullptr)
          this->heating_last_7_sensor_->publish_state(saved);
      }
      break;
    case SAVED_LAST_28:
      if (saved > 0) {
        this->last_28_ = saved;
        if (this->heating_last_28_sensor_ != nullptr)
          this->heating_last_28_sensor_->publish_state(saved);
      }
      break;
    case SAVED_TOTAL:
      if (saved > 0) {
        this->total_ = saved;
        if (this->heating_last_gt_sensor_ != nullptr)
          this->heating_last_gt_sensor_->publish_state(saved);
      }
      break;
    default:
      break;
  }
#endif
}

void IBoost::handle_sender_(const std::vector<uint8_t> &packet) {
  const bool battery_low = (packet[3] & SENDER_FLAG_BATTERY_LOW) != 0;
  if (!this->have_battery_state_ || battery_low != this->battery_low_) {
    this->battery_low_ = battery_low;
    this->have_battery_state_ = true;
#ifdef USE_TEXT_SENSOR
    if (this->heating_warn_text_sensor_ != nullptr)
      this->heating_warn_text_sensor_->publish_state(battery_low ? "Sender Battery LOW" : "");
#endif
  }

  if (!this->inhibit_)
    return;
  // The iBoost acts on the most recent sender reading, so an echo with the same address and no
  // current samples makes it see zero export and stop diverting. The battery flag is kept so the
  // iBoost still knows the sender's health.
  memset(this->inhibit_packet_, 0, sizeof(this->inhibit_packet_));
  this->inhibit_packet_[0] = packet[0];
  this->inhibit_packet_[1] = packet[1];
  this->inhibit_packet_[2] = PACKET_SENDER;
  this->inhibit_packet_[3] = packet[3] & SENDER_FLAG_BATTERY_LOW;
  // Sent from loop() rather than here, because this runs inside the radio's own receive handling
  this->inhibit_pending_ = true;
}

void IBoost::add_tuning_sample_(float offset) {
  if (!this->auto_tune_ || !std::isfinite(offset))
    return;
  this->offset_sum_ += offset;
  if (++this->offset_count_ < TUNE_SAMPLES)
    return;
  const float mean = this->offset_sum_ / this->offset_count_;
  this->offset_sum_ = 0;
  this->offset_count_ = 0;
  if (std::fabs(mean) < TUNE_DEADBAND_HZ)
    return;

  const float correction =
      clamp(this->correction_ + mean, -TUNE_MAX_CORRECTION_HZ, TUNE_MAX_CORRECTION_HZ);
  if (correction == this->correction_) {
    ESP_LOGW(TAG, "Frequency offset of %.0f Hz is beyond the tuning limit of %.0f Hz", mean,
             TUNE_MAX_CORRECTION_HZ);
    return;
  }
  ESP_LOGI(TAG, "Average offset %.0f Hz, correction now %.0f Hz", mean, correction);
  this->correction_ = correction;
  this->pref_.save(&this->correction_);
  // Retuning goes through idle, which must not happen inside the radio's receive handling
  this->correction_pending_ = true;
}

void IBoost::apply_frequency_() {
  this->radio_->set_frequency(this->frequency_ + this->correction_);
#ifdef USE_SENSOR
  if (this->frequency_correction_sensor_ != nullptr)
    this->frequency_correction_sensor_->publish_state(this->correction_);
#endif
}

#ifdef USE_NUMBER
void BoostTimeNumber::setup() {
  float value;
  this->pref_ = this->make_entity_preference<float>();
  if (!this->pref_.load(&value) || !std::isfinite(value))
    value = this->initial_value_;
  this->parent_->set_boost_minutes(static_cast<uint8_t>(value));
  this->publish_state(value);
}

void BoostTimeNumber::control(float value) {
  this->parent_->set_boost_minutes(static_cast<uint8_t>(value));
  this->publish_state(value);
  this->pref_.save(&value);
}
#endif

}  // namespace esphome::iboost
