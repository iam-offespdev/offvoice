/*
 * OffVoice Multi-Node ESP-NOW Receiver Sketch
 * -------------------------------------------------------------------------
 * Works on: ESP32, ESP32-C3, ESP32-S3, ESP32-S2 (Arduino-ESP32 v2.x & v3.x)
 *
 * Receives compact JSON packets from OffVoice voice commands:
 *   {"v":1,"op":"on|off|toggle|pulse|pwm|servo","pin":2,"val":100,"dur":300}
 *
 * Setup:
 *  1) Flash this sketch to ANY number of remote ESP32 boards (multi-node!).
 *  2) Open Serial Monitor @ 115200 — it prints this node's MAC Address.
 *  3) In OffVoice Web Studio / Android App:
 *       - Add command -> Action: ESP-NOW Remote
 *       - Leave MAC blank to Broadcast to ALL nodes, OR paste this node's MAC
 *         (e.g. AA:BB:CC:DD:EE:FF) to control only this specific room/node!
 *       - Pick remote GPIO pin & operation (ON / OFF / TOGGLE / PULSE / PWM / SERVO).
 *  4) Channel matching:
 *       - OffVoice offline SoftAP uses Channel 1 (DEFAULT_CHANNEL = 1).
 *       - If OffVoice is connected to a home router (STA mode), set DEFAULT_CHANNEL
 *         to match your router's 2.4GHz Wi-Fi channel (shown in OffVoice status).
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>

// ===== USER CONFIG =====
#define DEFAULT_CHANNEL   1     // Match OffVoice Wi-Fi channel (1 when offline SoftAP)
#define RELAY_ACTIVE_LOW  0     // Set 1 for active-LOW relay modules (LOW = ON)
#define MAX_PIN_SLOTS     16

struct PinSlot {
  int pin;
  bool used;
  bool state;
  unsigned long pulseOffAtMs;
};

static PinSlot g_pins[MAX_PIN_SLOTS];

static PinSlot* getPinSlot(int pin) {
  for (int i = 0; i < MAX_PIN_SLOTS; i++) {
    if (g_pins[i].used && g_pins[i].pin == pin) return &g_pins[i];
  }
  for (int i = 0; i < MAX_PIN_SLOTS; i++) {
    if (!g_pins[i].used) {
      g_pins[i].used = true;
      g_pins[i].pin = pin;
      g_pins[i].state = false;
      g_pins[i].pulseOffAtMs = 0;
      pinMode(pin, OUTPUT);
      digitalWrite(pin, RELAY_ACTIVE_LOW ? HIGH : LOW);
      return &g_pins[i];
    }
  }
  return nullptr;
}

static void writeDigitalPin(PinSlot* slot, bool on) {
  slot->state = on;
  int level = on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW);
  digitalWrite(slot->pin, level);
}

static void handleCommandJson(const char* jsonStr, const uint8_t* senderMac) {
  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, jsonStr);
  if (err) {
    Serial.printf("[ESPNOW] Bad JSON: %s\n", err.c_str());
    return;
  }

  const char* op = doc["op"] | "on";
  int pin = doc["pin"] | -1;
  int val = doc["val"] | 0;
  int dur = doc["dur"] | 300;
  if (pin < 0 || pin > 48) return;

  Serial.printf("[ESPNOW] From %02X:%02X:%02X:%02X:%02X:%02X -> op=%s pin=%d val=%d dur=%d\n",
                senderMac[0], senderMac[1], senderMac[2], senderMac[3], senderMac[4], senderMac[5],
                op, pin, val, dur);

  PinSlot* slot = getPinSlot(pin);
  if (!slot) return;

  if (strcmp(op, "on") == 0) {
    slot->pulseOffAtMs = 0;
    writeDigitalPin(slot, true);
  } else if (strcmp(op, "off") == 0) {
    slot->pulseOffAtMs = 0;
    writeDigitalPin(slot, false);
  } else if (strcmp(op, "toggle") == 0) {
    slot->pulseOffAtMs = 0;
    writeDigitalPin(slot, !slot->state);
  } else if (strcmp(op, "pulse") == 0) {
    writeDigitalPin(slot, true);
    slot->pulseOffAtMs = millis() + (unsigned long)constrain(dur, 20, 10000);
  } else if (strcmp(op, "pwm") == 0) {
    slot->pulseOffAtMs = 0;
    int duty = map(constrain(val, 0, 100), 0, 100, 0, 255);
    analogWrite(pin, duty);
  } else if (strcmp(op, "servo") == 0) {
    // Lightweight software PWM pulse for basic servo control (or swap in ESP32Servo lib)
    int angle = constrain(val, 0, 180);
    int pulseUs = map(angle, 0, 180, 500, 2400);
    for (int i = 0; i < 15; i++) {
      digitalWrite(pin, HIGH);
      delayMicroseconds(pulseUs);
      digitalWrite(pin, LOW);
      delayMicroseconds(20000 - pulseUs);
    }
  }
}

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
static void onDataRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  const uint8_t* mac = info->src_addr;
#else
static void onDataRecv(const uint8_t* mac, const uint8_t* data, int len) {
#endif
  if (!data || len <= 0 || len >= 240) return;
  char buf[241];
  memcpy(buf, data, len);
  buf[len] = '\0';
  handleCommandJson(buf, mac);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);

  Serial.println();
  Serial.println("=== OffVoice Multi-Node ESP-NOW Receiver ===");
  Serial.print("Node MAC Address : ");
  Serial.println(WiFi.macAddress());
  Serial.printf("Wi-Fi Channel    : %d\n", DEFAULT_CHANNEL);
  Serial.println("Ready! Paste MAC above into OffVoice for unicast, or leave blank for Broadcast.");

  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] esp_now_init failed!");
    return;
  }
  esp_now_register_recv_cb(onDataRecv);
}

void loop() {
  unsigned long now = millis();
  for (int i = 0; i < MAX_PIN_SLOTS; i++) {
    if (g_pins[i].used && g_pins[i].pulseOffAtMs > 0 && (long)(now - g_pins[i].pulseOffAtMs) >= 0) {
      g_pins[i].pulseOffAtMs = 0;
      writeDigitalPin(&g_pins[i], false);
      Serial.printf("[ESPNOW] Pulse ended on GPIO %d -> OFF\n", g_pins[i].pin);
    }
  }
  delay(10);
}
