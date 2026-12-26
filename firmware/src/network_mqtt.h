#pragma once

#include <PubSubClient.h>
#include <WiFiClientSecure.h>
#include <cstdint>

namespace airami {

using CommandCallback = void (*)(const char* command);
using WifiTickCallback = void (*)(uint32_t now_ms);

class NetworkMqtt {
 public:
  void begin(CommandCallback on_command);
  bool connect_wifi_blocking(uint32_t timeout_ms, WifiTickCallback on_tick = nullptr);
  bool try_connect_mqtt();
  void tick(uint32_t now_ms);
  bool publish_telemetry(const char* json_payload);

  bool mqtt_connected() const { return mqtt_ok_; }
  bool wifi_connected() const;

 private:
  void sync_time_if_needed();
  static void mqtt_trampoline(char* topic, uint8_t* payload, unsigned int length);
  void handle_message(const char* topic, const uint8_t* payload, unsigned int length);

  WiFiClientSecure tls_;
  PubSubClient mqtt_{tls_};
  CommandCallback on_command_ = nullptr;

  char client_id_[32]{};
  char topic_data_[64]{};
  char topic_control_[64]{};

  bool mqtt_ok_ = false;
  uint32_t last_retry_ms_ = 0;

  static NetworkMqtt* instance_;
};

}  // namespace airami
