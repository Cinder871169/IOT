// NODE 2: MQTT + BLYNK + LED/QUẠT

#define BLYNK_TEMPLATE_ID   "TMPL608zwfGCe"
#define BLYNK_TEMPLATE_NAME "IOT"
#define BLYNK_AUTH_TOKEN    "RevNbgzfvSAF4KfW2xPyhsDETvRfd0OY"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <PubSubClient.h>

char ssid[] = "1cookie";
char pass[] = "16082004";

const char* mqtt_server = "test.mosquitto.org";

WiFiClient espClient;
PubSubClient mqtt(espClient);
BlynkTimer timer;

// Chân thiết bị
#define LED_PIN 16
#define FAN_PIN 17

// ===== AQI RANGE  =====
const int AQI_EXCELLENT_MAX      = 19;   // 0  - 19
const int AQI_MODERATE_MAX       = 49;   // 20 - 49
const int AQI_UNHEALTHY_S_MAX    = 99;   // 50 - 99
const int AQI_UNHEALTHY_MAX      = 149;  // 100 - 149
const int AQI_VERY_UNHEALTHY_MAX = 249;  // 150 - 249

// Ngưỡng quạt tự bật khi AQI kém
const float AQI_FAN_THRESHOLD  = 50.0;

// Ngưỡng tối để bật đèn (Light% <= 20% coi là tối)
const float LIGHT_ON_THRESHOLD = 20.0;

// Biến sensor
float g_temp  = 0;
float g_hum   = 0;
float g_light = 0;   // % độ sáng: 0 = tối, 100 = sáng
float g_aqi   = 0;

// Mode & override
bool autoMode   = true;  // V12: ON = tự động, OFF = hoàn toàn thủ công
bool ledForceOn = false; // V10: nút LED
bool fanForceOn = false; // V11: nút quạt

// Vpin hiển thị sensor
#define VP_TEMP      V0
#define VP_HUM       V1
#define VP_LIGHT     V2
#define VP_AQI       V3
#define VP_AQI_TEXT  V4

// ===== Hàm đổi AQI → mức=====
String getAqiLevelEN(float aqi) {
  if (aqi < 0) {
    return "Invalid";
  } else if (aqi <= AQI_EXCELLENT_MAX) {
    return "Excellent";                       // 0–19
  } else if (aqi <= AQI_MODERATE_MAX) {
    return "Moderate";                        // 20–49
  } else if (aqi <= AQI_UNHEALTHY_S_MAX) {
    return "Unhealthy for sensitive groups";  // 50–99
  } else if (aqi <= AQI_UNHEALTHY_MAX) {
    return "Unhealthy";                       // 100–149
  } else if (aqi <= AQI_VERY_UNHEALTHY_MAX) {
    return "Very unhealthy";                  // 150–249
  } else {
    return "Hazardous";                       // 250+
  }
}

// ===== Áp dụng điều khiển thiết bị =====
void applyControl() {
  // ========== MANUAL MODE: Auto OFF ==========
  if (!autoMode) {
    // Hệ thống hoàn toàn thủ công
    digitalWrite(LED_PIN, ledForceOn ? HIGH : LOW);
    digitalWrite(FAN_PIN, fanForceOn ? HIGH : LOW);
    return;
  }

  // ========== AUTO MODE: Auto ON ==========
  // ----- ĐÈN: ưu tiên nút, nếu OFF thì auto theo độ tối -----
  if (ledForceOn) {
    digitalWrite(LED_PIN, HIGH);   // cưỡng bức bật
  } else {
    if (g_light <= LIGHT_ON_THRESHOLD) {
      digitalWrite(LED_PIN, HIGH); // trời tối → bật đèn
    } else {
      digitalWrite(LED_PIN, LOW);  // đủ sáng → tắt đèn
    }
  }

  // ----- QUẠT: ưu tiên nút, nếu OFF thì auto theo AQI -----
  if (fanForceOn) {
    digitalWrite(FAN_PIN, HIGH);   // cưỡng bức bật
  } else {
    if (g_aqi >= AQI_FAN_THRESHOLD) {
      digitalWrite(FAN_PIN, HIGH); // AQI kém → bật quạt
    } else {
      digitalWrite(FAN_PIN, LOW);  // AQI tốt → tắt quạt
    }
  }
}

// MQTT callback
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  float value = msg.toFloat();
  String t = String(topic);

  if (t == "home/room1/temp") {
    g_temp = value;
    Blynk.virtualWrite(VP_TEMP, g_temp);

  } else if (t == "home/room1/hum") {
    g_hum = value;
    Blynk.virtualWrite(VP_HUM, g_hum);

  } else if (t == "home/room1/light") {
    g_light = value;                      // % độ sáng
    Blynk.virtualWrite(VP_LIGHT, g_light);

  } else if (t == "home/room1/aqi") {
    g_aqi = value;
    Blynk.virtualWrite(VP_AQI, g_aqi);
    String level = getAqiLevelEN(g_aqi);
    Blynk.virtualWrite(VP_AQI_TEXT, level);
  }

  Serial.print("MQTT ["); Serial.print(topic); Serial.print("] = ");
  Serial.println(value);

  applyControl();
}

void mqttReconnect() {
  while (!mqtt.connected()) {
    Serial.print("MQTT reconnect...");
    String clientId = "ESP32-NODE2-";
    clientId += String(random(0xffff), HEX);
    if (mqtt.connect(clientId.c_str())) {
      Serial.println("OK");
      mqtt.publish("home/room1/status", "node2 online");
      mqtt.subscribe("home/room1/temp");
      mqtt.subscribe("home/room1/hum");
      mqtt.subscribe("home/room1/light");
      mqtt.subscribe("home/room1/aqi");
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqtt.state());
      Serial.println(" -> retry 5s");
      delay(5000);
    }
  }
}

// ===== Blynk: nút điều khiển =====

// LED manual
BLYNK_WRITE(V10) {
  ledForceOn = (param.asInt() == 1);
  applyControl();
}

// Fan manual
BLYNK_WRITE(V11) {
  fanForceOn = (param.asInt() == 1);
  applyControl();
}

// Nút Auto (V12): ON = auto, OFF = hoàn toàn thủ công
BLYNK_WRITE(V12) {
  autoMode = (param.asInt() == 1);
  applyControl();
}

void setup() {
  Serial.begin(115200);

  pinMode(LED_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(FAN_PIN, LOW);

  WiFi.begin(ssid, pass);
  Serial.print("WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK");
  Serial.print("IP: "); Serial.println(WiFi.localIP());

  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect();

  mqtt.setServer(mqtt_server, 1883);
  mqtt.setCallback(mqttCallback);
}

void loop() {
  if (!mqtt.connected()) mqttReconnect();
  mqtt.loop();

  Blynk.run();
  timer.run();
}
