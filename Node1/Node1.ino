// NODE 1: SENSOR → MQTT ONLY

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// WiFi
const char* ssid     = "1cookie";
const char* password = "16082004";

// MQTT broker
const char* mqtt_server = "test.mosquitto.org";

WiFiClient espClient;
PubSubClient mqtt(espClient);

#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define MQ135_PIN 34
#define LDR_PIN   35

// ===== Hiệu chỉnh MQ135 theo 2 điểm đo thực tế =====
// Bình thường: mqRaw ≈ 850  → AQI ≈ 38
// Khi toàn khí ga: mqRaw ≈ 1100 → AQI ≈ 120
const float MQ_RAW1 = 850.0f;
const float MQ_AQI1 = 38.0f;
const float MQ_RAW2 = 1100.0f;
const float MQ_AQI2 = 120.0f;

// Hệ số tuyến tính AQI = m * mqRaw + b
const float MQ_AQI_M = (MQ_AQI2 - MQ_AQI1) / (MQ_RAW2 - MQ_RAW1);
const float MQ_AQI_B = MQ_AQI1 - MQ_AQI_M * MQ_RAW1;

unsigned long lastSend = 0;

void mqttReconnect() {
  while (!mqtt.connected()) {
    Serial.print("MQTT reconnect...");
    String clientId = "ESP32-NODE1-";
    clientId += String(random(0xffff), HEX);
    if (mqtt.connect(clientId.c_str())) {
      Serial.println("OK");
      mqtt.publish("home/room1/status", "node1 online");
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqtt.state());
      Serial.println(" -> retry in 5s");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  WiFi.begin(ssid, password);
  Serial.print("WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK");
  Serial.print("IP: "); Serial.println(WiFi.localIP());

  mqtt.setServer(mqtt_server, 1883);

  dht.begin();
  analogReadResolution(12);
}

void loop() {
  if (!mqtt.connected()) mqttReconnect();
  mqtt.loop();

  unsigned long now = millis();
  if (now - lastSend > 2000) {
    lastSend = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (isnan(h) || isnan(t)) {
      Serial.println("DHT error");
      return;
    }

    // ==== LDR: giá trị ADC cao = tối → đảo lại thành % độ sáng ====
    int ldrRaw = analogRead(LDR_PIN);                      // 0–4095, cao = tối
    float darkness     = (ldrRaw / 4095.0f) * 100.0f;      // % độ tối
    float lightPercent = 100.0f - darkness;                // % độ sáng (0% = tối, 100% = sáng)

    // ==== MQ135 → AQI xấp xỉ (tuyến tính 2 điểm) ====
    int mqRaw = analogRead(MQ135_PIN);

    float aqi = MQ_AQI_M * mqRaw + MQ_AQI_B;
    if (aqi < 0)   aqi = 0;
    if (aqi > 500) aqi = 500;   // giới hạn về thang 0–500

    char buf[32];

    dtostrf(t, 4, 2, buf);
    mqtt.publish("home/room1/temp", buf);

    dtostrf(h, 4, 2, buf);
    mqtt.publish("home/room1/hum", buf);

    dtostrf(lightPercent, 4, 1, buf);
    mqtt.publish("home/room1/light", buf);

    dtostrf(aqi, 4, 1, buf);
    mqtt.publish("home/room1/aqi", buf);

    Serial.println("NODE1 → MQTT:");
    Serial.printf("T=%.2f H=%.2f Lraw=%d Light=%.1f%% mqRaw=%d AQI=%.1f\n",
                  t, h, ldrRaw, lightPercent, mqRaw, aqi);
  }
}
