#include <WiFi.h>
#include <PubSubClient.h>

// 1. Configurações de Wi-Fi (preencha com os seus dados)
const char* ssid       = "SEU_SSID_AQUI";
const char* password   = "SUA_SENHA_AQUI";

// 2. Broker MQTT (público de teste) e tópicos
const char* MQTT_BROKER    = "test.mosquitto.org";
const int   MQTT_PORT      = 1883;
const char* MQTT_CLIENT_ID = "esp32_mq2_leonardo";
const char* TOPICO_GAS     = "seu_projeto_123/gas";     // nível de gás (%)
const char* TOPICO_ALERTA  = "seu_projeto_123/alerta";  // 0 = ok, 1 = alerta

// 3. Pinos (circuito físico montado em GPIO27)
const int PIN_SENSOR = 34; // AOUT do MQ-2 após o divisor 10k/10k
const int PIN_LED    = 27; // LED com resistor de 330 ohms

// 4. Histerese 60/50 (%) e calibração do ADC
const int LIMITE_LIGA = 60; // acende o LED / alerta = 1
const int LIMITE_DESL = 50; // apaga o LED / alerta = 0
// Valor de ADC (0..4095) considerado 100% de gás nesta montagem.
// Com o divisor 10k/10k, ~3000 cobre a faixa útil do sensor.
// Ajuste após o burn-in do MQ-2. (60% = raw 1800, 50% = raw 1500.)
const int GAS_MAX_RAW = 3000;

// Intervalo de publicação (ms)
unsigned long ultimoEnvio = 0;
const unsigned long INTERVALO_ENVIO = 1000;

WiFiClient espClient;
PubSubClient client(espClient);

bool estadoAlerta = false;

void conectaWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Conectando ao Wi-Fi ");
  Serial.print(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" OK");
  Serial.println(WiFi.localIP());
}

void conectaMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando ao MQTT...");
    if (client.connect(MQTT_CLIENT_ID)) {
      Serial.println(" OK");
    } else {
      Serial.print(" falhou, rc=");
      Serial.print(client.state());
      Serial.println(" (nova tentativa em 5 s)");
      delay(5000);
    }
  }
}

int lerGasPercent() {
  int raw = analogRead(PIN_SENSOR);                 // 0..4095
  int pct = map(raw, 0, GAS_MAX_RAW, 0, 100);      // normaliza 0..100 %
  return constrain(pct, 0, 100);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SENSOR, ADC_11db);
  conectaWiFi();
  client.setServer(MQTT_BROKER, MQTT_PORT);
}

void loop() {
  conectaWiFi();
  if (!client.connected()) conectaMQTT();
  client.loop();

  int gas = lerGasPercent();

  // Histerese 60/50
  if (gas >= LIMITE_LIGA)      estadoAlerta = true;
  else if (gas <= LIMITE_DESL) estadoAlerta = false;

  digitalWrite(PIN_LED, estadoAlerta ? HIGH : LOW);

  if (millis() - ultimoEnvio >= INTERVALO_ENVIO) {
    ultimoEnvio = millis();

    char bufGas[8];
    itoa(gas, bufGas, 10);
    client.publish(TOPICO_GAS, bufGas, true);                  // retain
    client.publish(TOPICO_ALERTA, estadoAlerta ? "1" : "0", true); // retain

    Serial.printf("Gás: %d%% | Alerta LED (G27): %s\n",
                  gas, estadoAlerta ? "ACESO" : "APAGADO");
  }

  delay(200);
}
