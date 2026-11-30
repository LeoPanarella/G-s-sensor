# Detector de gás com ESP32 e sensor MQ-2

**Por Leonardo Panarella Neto — Análise e Desenvolvimento de Sistemas (ADS)**

Este projeto começou com uma ideia simples: monitorar a qualidade do ar e
detectar vazamento de gás em um ambiente fechado, para dar um alerta antes que
a situação saia do controle. Por trás disso tem um propósito maior, ligado ao
**ODS 3 (Saúde e Bem-Estar)** — especificamente a meta de reduzir doenças e
mortes causadas por poluição do ar e exposição a substâncias perigosas. Um
sensor barato que avisa quando tem gás demais no ar já contribui com isso.

O hardware é o clássico: um **ESP32** (que já vem com Wi-Fi embutido), o
**sensor MQ-2** (gás/fumaça) e um **LED** como alerta visual. No caminho, o
projeto mudou bastante de forma, e este README é o relato dessa evolução —
incluindo o erro que quase matou a primeira versão.

## Versão 1 — a ideia inicial era usar um display

No começo, eu queria mostrar a leitura do sensor direto numa telinha, para a
pessoa olhar e já ver o valor. Montei o protótipo e testei a simulação no
**Wokwi** (aquela ferramenta de simular Arduino/ESP32 no navegador). Antes de
ligar o display, fiz um teste só do sensor, para entender como a leitura se
comportava e se o divisor de tensão estava montado certo.

O divisor importa porque o ADC do ESP32 só aceita até 3,3 V, e a saída do MQ-2
pode passar disso. Então eu coloquei dois resistores de 10k: um entre a saída
do sensor e o pino, outro do pino para o GND. Isso corta a tensão pela metade,
mantendo tudo dentro do limite seguro. O código de teste já media 16 leituras,
tirava a média e ainda avisava se o sinal estava ruim (fio solto, sem contato
ou saturado):

```cpp
// Teste só do sensor de gás (MQ com 5 V + divisor de tensão)
// Ligações: VCC -> VS (5V) | GND -> GND
//           AOUT -> R1 (10k) -> G34 -> R2 (10k) -> GND

const int PIN_GAS = 34;

void setup() {
  Serial.begin(115200);
  delay(1000);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_GAS, ADC_11db);
  Serial.println();
  Serial.println("=== Teste do sensor de gas (G34) ===");
  Serial.println("Espere 3 minutos para o sensor aquecer.");
}

void loop() {
  long soma = 0;
  int minimo = 4095;
  int maximo = 0;

  for (int i = 0; i < 16; i++) {
    int leitura = analogRead(PIN_GAS);
    soma += leitura;
    if (leitura < minimo) minimo = leitura;
    if (leitura > maximo) maximo = leitura;
    delay(2);
  }
  int valor = soma / 16;

  const char* diagnostico = "ok";
  if (maximo - minimo > 400) {
    diagnostico = "RUIDO: AOUT solto ou sem contato";
  } else if (valor < 20) {
    diagnostico = "SEM SINAL: confira GND, VCC e AOUT";
  } else if (valor > 4070) {
    diagnostico = "SATURADO: confira o divisor e o fio do G34";
  }

  // O divisor corta a tensão pela metade, então multiplicamos por 2
  Serial.printf("gas=%4d  (AOUT ~%.2f V)  min=%d  max=%d  %s\n",
                valor, valor * 3.3 / 4095.0 * 2, minimo, maximo, diagnostico);
  delay(500);
}
```

Com o sensor entendido, parti para o código com o display OLED. A ideia era:
conectar no Wi-Fi, abrir uma página web no próprio ESP32 e mostrar o valor na
telinha e no navegador. O código ficou assim (sem expor minha rede e senha
reais):

```cpp
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

const char* WIFI_SSID  = "SEU_SSID_AQUI";
const char* WIFI_SENHA = "SUA_SENHA_AQUI";

const int PIN_GAS = 34;
const int PIN_LED = 27;
const int LIMIAR  = 200;
const bool MODO_SIMULACAO = false;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
WebServer server(80);

int valorAtual = 0;
bool alerta = false;
unsigned long ultimaLeitura = 0;
unsigned long ultimaChecagemWifi = 0;

int lerGas() {
  long soma = 0;
  for (int i = 0; i < 16; i++) {
    soma += analogRead(PIN_GAS);
    delay(2);
  }
  return soma / 16;
}

int gasSimulado() {
  unsigned long t = millis() % 20000;
  if (t < 5000) return random(300, 501);
  return random(60, 100);
}

void mostrarTela(const char* l1, const char* l2) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print(l1);
  display.setCursor(0, 16);
  display.print(l2);
  display.display();
}

void conectarWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  mostrarTela("Conectando ao WiFi", WIFI_SSID);
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - inicio > 15000) break;
    delay(300);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    String ip = WiFi.localIP().toString();
    mostrarTela("WiFi conectado", ip.c_str());
    delay(2000);
  } else {
    Serial.println("Falha no WiFi");
    mostrarTela("Sem WiFi", "Verifique a senha");
    delay(2000);
  }
}

void paginaPrincipal() {
  String cor = alerta ? "#c0392b" : "#27ae60";
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='utf-8'>";
  html += "<meta name='viewport' ";
  html += "content='width=device-width,initial-scale=1'>";
  html += "<meta http-equiv='refresh' content='2'>";
  html += "<title>Sensor de gas</title></head>";
  html += "<body style='font-family:sans-serif;";
  html += "text-align:center;margin-top:40px'>";
  html += "<h2>Monitor de gas (MQ-2)</h2>";
  if (MODO_SIMULACAO) html += "<p><b>MODO SIMULACAO</b></p>";
  html += "<p style='font-size:56px;margin:10px'>";
  html += String(valorAtual);
  html += "</p><p style='font-size:28px;color:";
  html += cor;
  html += "'>";
  html += alerta ? "ALERTA: gas detectado" : "Normal";
  html += "</p><p>Limiar: ";
  html += String(LIMIAR);
  html += "</p></body></html>";
  server.send(200, "text/html", html);
}

void dadosJson() {
  String json = "{\"gas\":";
  json += String(valorAtual);
  json += ",\"alerta\":";
  json += alerta ? "true" : "false";
  json += ",\"simulacao\":";
  json += MODO_SIMULACAO ? "true" : "false";
  json += "}";
  server.send(200, "application/json", json);
}

void atualizarDisplay() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  if (MODO_SIMULACAO) display.print("SIMULACAO");
  else display.print("Sensor de gas");
  display.setCursor(0, 10);
  if (WiFi.status() == WL_CONNECTED) {
    display.print(WiFi.localIP());
  } else {
    display.print("Sem WiFi");
  }
  display.setTextSize(2);
  display.setCursor(0, 26);
  display.print(valorAtual);
  display.setCursor(0, 46);
  if (alerta) display.print("ALERTA!");
  else display.print("Normal");
  display.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_GAS, ADC_11db);

  Wire.begin(14, 13);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("Display nao encontrado");
  }
  display.setTextColor(SSD1306_WHITE);

  conectarWifi();

  server.on("/", paginaPrincipal);
  server.on("/dados", dadosJson);
  server.begin();
}

void loop() {
  server.handleClient();

  if (millis() - ultimaChecagemWifi > 10000) {
    ultimaChecagemWifi = millis();
    if (WiFi.status() != WL_CONNECTED) WiFi.reconnect();
  }

  if (millis() - ultimaLeitura > 300) {
    ultimaLeitura = millis();
    if (MODO_SIMULACAO) valorAtual = gasSimulado();
    else valorAtual = lerGas();
    alerta = valorAtual > LIMIAR;
    digitalWrite(PIN_LED, alerta ? HIGH : LOW);
    atualizarDisplay();
    Serial.print("gas=");
    Serial.println(valorAtual);
  }
}
```

<!-- Fotos da Versão 1: protótipo com display e teste do sensor -->
![Protoboard montada com o display OLED](imagens/protoboard_com_display.png)
![Protótipo com display (V1)](imagens/image-4.png)

Funcionou na simulação. O problema veio quando fui rodar de verdade, na
prática: o ESP32 conectava no Wi-Fi, mas a comunicação com a página/webserver
dava erro de conectividade e o display travava ou ficava sem dados. Eu gastava
mais tempo brigando com a rede do que resolvendo o problema do gás. Depois de
várias tentativas e desses erros de conexão, decidi que o display estava
atrapalhando mais do que ajudando e abandonei a ideia.

## Versão 2 — troquei o display por um LED e funcionou

Para resolver de vez, simplifiquei. Tirei o display e coloquei um **LED** no
lugar: quando o gás passa do limite, o LED acende e o sistema avisa. Sem
dependência de servidor web, sem tela para travar. Montei o circuito físico de
verdade, fiz os testes e essa versão foi a que rodou de ponta a ponta.

O código final conecta no Wi-Fi e **publica a leitura via MQTT** no broker
público `test.mosquitto.org:1883`, nos tópicos `seu_projeto_123/gas` (nível de
gás em %) e `seu_projeto_123/alerta` (0 = ok, 1 = alerta). O LED no pino
**G27** (com resistor de 330 Ω) é o alerta visual, e o sensor continua no
**G34** com o divisor 10k/10k. Segue o código que está rodando agora (rede e
senha escondidas):

> Observação sobre o pino: o enunciado da atividade cita o LED em **GPIO25**;
> eu montei o circuito físico em **GPIO27**, que é o pino usado no código
> abaixo. Se for seguir o enunciado à risca, basta religar o LED no GPIO25 e
> trocar `PIN_LED` de 27 para 25.

```cpp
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
```

<!-- Fotos da Versão 2: circuito físico com o LED e o divisor, e testes -->
![Circuito físico com LED (divisor 10k/10k, G27)](imagens/circuito_sensor_5v_divisor_led_g27.png)
![Testes da Versão 2 com o LED](imagens/image-5.png)

### Como a função funciona

A lógica é simples e direta:

- No `setup()`, configuro o pino do LED como saída, conecto no Wi-Fi e aponto o
  cliente MQTT para o broker `test.mosquitto.org:1883`.
- No `loop()`, leio o sensor com `analogRead(PIN_SENSOR)` (valor de 0 a 4095) e
  converto para uma porcentagem de gás (0 a 100 %) com `map(raw, 0, GAS_MAX_RAW, 0, 100)`.
- Aplico a **histerese 60/50**: se a leitura passa de 60 % o alerta liga
  (`estadoAlerta = true`); se cai abaixo de 50 % o alerta desliga. Entre 50 % e
  60 % o estado anterior é mantido, evitando que o LED fique piscando na borda.
- O LED acende na hora (`digitalWrite(PIN_LED, HIGH)`) se o alerta for
  verdadeiro, e apaga em ar limpo.
- A cada 1 segundo, publico `seu_projeto_123/gas` (a %) e `seu_projeto_123/alerta`
  (0 ou 1) via MQTT, com `retain` ligado para novos assinantes já receberem o
  último valor. Se o Wi-Fi cair, o código tenta reconectar.

O detalhe do divisor: como ele corta a tensão pela metade, a leitura "crua" que
chega no ESP32 já está escalada. Por isso o `GAS_MAX_RAW` foi calibrado
observando o Serial Monitor em ar limpo e com o gás simulado (isqueiro sem
chama, por perto), e não um valor tirado do papel.

## Como rodar

1. Abra o `src/firmware.ino` (ou o arquivo do Wokwi) na Arduino IDE ou PlatformIO.
2. Preencha `ssid` e `password` com a sua rede Wi-Fi.
3. Se necessário, ajuste `GAS_MAX_RAW` conforme a calibração do seu sensor
   (veja o Serial Monitor com ar limpo e com o gás simulado).
4. Faça o upload para o ESP32 e abra o Serial Monitor (115200 baud) para
   acompanhar as leituras.
5. Para ver as publicações, conecte um cliente MQTT (ex.: MQTT Explorer ou
   `test.mosquitto.org`) e assine `seu_projeto_123/#`.

## Estrutura do projeto

```
G-s-sensor/
├── README.md
├── src/
│   └── firmware.ino        # código final (Versão 2, LED + MQTT)
├── wokwi/
│   ├── diagram.json        # circuito simulado
│   └── firmware.ino        # cópia usada no simulador
└── imagens/                # fotos do protótipo e dos testes
```

## Requisitos do enunciado atendidos

| Requisito                          | Status | Onde |
|------------------------------------|--------|------|
| ≥ 1 sensor + ≥ 1 atuador           | OK     | MQ-2 (sensor) + LED (atuador) |
| Comunicação **MQTT** obrigatória   | OK     | `PubSubClient` → `test.mosquitto.org:1883` |
| Módulo de comunicação (Wi-Fi)      | OK     | descrito acima + `diagram.json` |
| Tópicos `seu_projeto_123/gas` e `/alerta` | OK | publicados no `loop()` |
| Histerese 60/50                    | OK     | `LIMITE_LIGA`/`LIMITE_DESL` |
| Fluxograma + pseudocódigo          | ver Fig. 3 do relatório | — |

Observação: o enunciado cita o LED em GPIO25; o protótipo físico deste projeto
usa GPIO27 (conforme indicado no código e no diagrama).

## Próximos passos

Com MQTT e histerese já implementados, um próximo passo natural seria montar um
painel (ex.: MQTT Explorer ou Node-RED) para visualizar o histórico das
publicações em `seu_projeto_123/gas`, ou usar o *Last Will* (LWT) do MQTT para
detectar se o ESP32 caiu. Também daria para adicionar um segundo sensor ou um
buzzer como segundo atuador de alarme.

## Sobre as imagens

As fotos enviadas durante o desenvolvimento devem ser colocadas na pasta
`imagens/` com os nomes usados acima. Mapeamento rápido:

| Arquivo recebido                  | Uso no README                        |
|-----------------------------------|--------------------------------------|
| `protoboard_com_display.png`, `image-4.png` | Protótipo V1 com display         |
| `image-1.png`, `image-2.png`      | Testes iniciais do sensor (V1)       |
| `image-3.png`                     | Teste do MQ-2 completo (V1)          |
| `circuito_sensor_5v_divisor_led_g27.png` | Circuito V2 com LED (G27)    |
| `image-5.png`, `image-6.png`      | Testes da Versão 2 com o LED         |
