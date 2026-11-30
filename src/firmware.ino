#include <WiFi.h>
#include <HTTPClient.h>

// 1. Configurações de Wi-Fi e Servidor (preencha com os seus dados)
const char* ssid       = "SEU_SSID_AQUI";
const char* password   = "SUA_SENHA_AQUI";
const char* serverUrl  = "http://SEU_IP_OU_SERVIDOR/endpoint"; // Ex: http://192.168.1.100:5000/dados

// 2. Pinos conforme o diagrama (circuito_sensor_5v_divisor_led_g27.png)
const int PIN_SENSOR   = 34; // AOUT do sensor MQ (após o divisor R1/R2)
const int PIN_LED      = 27; // LED ligado no G27 com resistor de 330 ohms

// 3. Limite de disparo do LED (ajuste conforme o Serial Monitor em ar limpo)
const int LIMITE_GAS   = 1500;

// Intervalo de envio para o servidor (em milissegundos)
unsigned long ultimoEnvio = 0;
const unsigned long INTERVALO_ENVIO = 5000; // Envia a cada 5 segundos

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  // Conecta ao Wi-Fi
  Serial.print("Conectando ao Wi-Fi");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
}

void loop() {
  // Lê o valor analógico do sensor MQ (0 a 4095)
  int leituraGas = analogRead(PIN_SENSOR);
  bool alertaGas = (leituraGas > LIMITE_GAS);

  // Controle imediato do LED no pino G27
  if (alertaGas) {
    digitalWrite(PIN_LED, HIGH); // Acende o LED se passar do limite
  } else {
    digitalWrite(PIN_LED, LOW);  // Apaga o LED em ar limpo
  }

  // Envia os dados para o servidor no intervalo definido
  if (millis() - ultimoEnvio >= INTERVALO_ENVIO) {
    ultimoEnvio = millis();

    Serial.printf("Leitura MQ (G34): %d | Alerta LED (G27): %s\n",
                  leituraGas, alertaGas ? "ACESO" : "APAGADO");

    if (WiFi.status() == WL_CONNECTED) {
      HTTPClient http;
      http.begin(serverUrl);
      http.addHeader("Content-Type", "application/json");

      // Monta o JSON com a leitura e o estado do alerta
      String payload = "{\"sensor\":" + String(leituraGas) +
                       ",\"alerta\":" + String(alertaGas ? "true" : "false") + "}";

      int httpCode = http.POST(payload);
      if (httpCode > 0) {
        Serial.printf("Servidor respondeu: %d\n", httpCode);
      } else {
        Serial.printf("Erro no envio HTTP: %s\n", http.errorToString(httpCode).c_str());
      }
      http.end();
    } else {
      Serial.println("Wi-Fi desconectado. Tentando reconectar...");
      WiFi.reconnect();
    }
  }

  delay(200);
}
