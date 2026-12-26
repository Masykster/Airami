#include "network_mqtt.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "load_config.h"
#include "params.h"

extern const uint8_t x509_crt_bundle_start[] asm("_binary__pio_x509_crt_bundle_start");

namespace airami {

NetworkMqtt* NetworkMqtt::instance_ = nullptr;

void NetworkMqtt::begin(CommandCallback on_command) {
  on_command_ = on_command;
  instance_ = this;

  const uint64_t mac = ESP.getEfuseMac();
  std::snprintf(client_id_, sizeof(client_id_), "ESP32-%04X%08X",
                static_cast<uint16_t>(mac >> 32), static_cast<uint32_t>(mac));
  std::snprintf(topic_data_, sizeof(topic_data_), "iot/%s/telemetry", DEVICE_NAME);
  std::snprintf(topic_control_, sizeof(topic_control_), "iot/%s/cmd/led", DEVICE_NAME);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

#if MQTT_USE_CA_CERT
  tls_.setCACertBundle(x509_crt_bundle_start);
#else
  tls_.setInsecure();
  Serial.println("[TLS] PERINGATAN: sertifikat broker tidak diverifikasi (MQTT_USE_CA_CERT = false)");
#endif
  tls_.setTimeout(10);
  tls_.setHandshakeTimeout(10);

  mqtt_.setServer(BROKER_HOST, BROKER_PORT);
  mqtt_.setBufferSize(1024);
  mqtt_.setKeepAlive(60);
  mqtt_.setSocketTimeout(10);
  mqtt_.setCallback(mqtt_trampoline);
}

bool NetworkMqtt::wifi_connected() const {
  return WiFi.status() == WL_CONNECTED;
}

bool NetworkMqtt::connect_wifi_blocking(uint32_t timeout_ms, WifiTickCallback on_tick) {
  Serial.printf("[WiFi] Menghubungkan ke %s", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  const uint32_t t0 = millis();
  uint32_t last_dot_ms = t0;
  uint32_t last_tick_ms = 0;
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < timeout_ms) {
    const uint32_t now = millis();
    if (on_tick != nullptr && (now - last_tick_ms) >= 120U) {
      last_tick_ms = now;
      on_tick(now);
    }
    if ((now - last_dot_ms) >= 500U) {
      last_dot_ms = now;
      Serial.print('.');
    }
    delay(25);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf(" OK (%s)\n", WiFi.localIP().toString().c_str());
    return true;
  }
  Serial.println(" timeout (lanjut offline, coba lagi di loop)");
  return false;
}

void NetworkMqtt::sync_time_if_needed() {
  // TLS certificate expiry verification requires valid RTC UTC time.
  constexpr time_t kMinValidEpoch = 1704067200;  // 2024-01-01T00:00:00Z
  if (std::time(nullptr) >= kMinValidEpoch) {
    return;
  }
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  const uint32_t t0 = millis();
  while (std::time(nullptr) < kMinValidEpoch && (millis() - t0) < 8000) {
    delay(200);
  }
  if (std::time(nullptr) >= kMinValidEpoch) {
    Serial.println("[NTP] Waktu tersinkron (UTC)");
  } else {
    Serial.println("[NTP] gagal sinkron dalam 8 s");
  }
}

bool NetworkMqtt::try_connect_mqtt() {
  last_retry_ms_ = millis();
  if (!wifi_connected()) {
    mqtt_ok_ = false;
    return false;
  }
#if MQTT_USE_CA_CERT
  sync_time_if_needed();
#endif
  Serial.printf("[MQTT] Menghubungkan (%s:%d, free heap %u B)...",
                BROKER_HOST, BROKER_PORT, ESP.getFreeHeap());
  const bool ok = mqtt_.connect(client_id_, BROKER_USER, BROKER_PASS);
  if (ok) {
    mqtt_.subscribe(topic_control_);
    mqtt_ok_ = true;
    Serial.printf(" terhubung! (free heap %u B, min %u B)\n",
                  ESP.getFreeHeap(), ESP.getMinFreeHeap());
  } else {
    mqtt_ok_ = false;
    Serial.printf(" gagal (rc=%d)\n", mqtt_.state());
  }
  return ok;
}

void NetworkMqtt::tick(uint32_t now_ms) {
  if (mqtt_.connected()) {
    mqtt_ok_ = true;
    mqtt_.loop();
    return;
  }

  if (mqtt_ok_) {
    Serial.printf("[MQTT] putus (rc=%d)\n", mqtt_.state());
    mqtt_ok_ = false;
  }

  if ((now_ms - last_retry_ms_) >= RETRY_MS) {
    last_retry_ms_ = now_ms;
    if (!wifi_connected()) {
      WiFi.reconnect();
    } else {
      try_connect_mqtt();
    }
  }
}

bool NetworkMqtt::publish_telemetry(const char* json_payload) {
  if (!mqtt_.connected() || json_payload == nullptr) {
    mqtt_ok_ = false;
    return false;
  }
  const bool ok = mqtt_.publish(topic_data_, json_payload);
  if (ok) {
    Serial.printf("[PUB] %s\n", json_payload);
  } else {
    Serial.printf("[PUB] gagal (rc=%d)\n", mqtt_.state());
    mqtt_.disconnect();
    mqtt_ok_ = false;
  }
  return ok;
}

void NetworkMqtt::mqtt_trampoline(char* topic, uint8_t* payload, unsigned int length) {
  if (instance_ != nullptr) {
    instance_->handle_message(topic, payload, length);
  }
}

void NetworkMqtt::handle_message(const char* topic, const uint8_t* payload, unsigned int length) {
  if (topic == nullptr || std::strcmp(topic, topic_control_) != 0 || on_command_ == nullptr) {
    return;
  }
  // Trim whitespace and uppercase into a small stack buffer.
  unsigned int start = 0;
  while (start < length && std::isspace(static_cast<unsigned char>(payload[start]))) {
    ++start;
  }
  unsigned int end = length;
  while (end > start && std::isspace(static_cast<unsigned char>(payload[end - 1]))) {
    --end;
  }
  const unsigned int trimmed_len = end - start;
  if (trimmed_len == 0 || trimmed_len >= 32) {
    return;
  }
  char cmd[32];
  for (unsigned int i = 0; i < trimmed_len; ++i) {
    cmd[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(payload[start + i])));
  }
  cmd[trimmed_len] = '\0';
  Serial.printf("[CMD MASUK] %s\n", cmd);
  on_command_(cmd);
}

}  // namespace airami
