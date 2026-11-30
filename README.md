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

<!-- COLOQUE AQUI: foto do protótipo no Wokwi com o display e da protoboard montada -->
![Protótipo com display no Wokwi](../imagens/prototipo_wokwi_v1.png)
![Protoboard montada com o display OLED](../imagens/protoboard_com_display.png)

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

O código final ficou bem mais enxuto. Ele ainda conecta no Wi-Fi, mas, em vez
de abrir um servidor, só envia a leitura para um endpoint via HTTP. O LED no
pino **G27** (com resistor de 330 Ω) é o alerta visual, e o sensor continua no
**G34** com o divisor 10k/10k. Segue o código que está rodando agora (rede e
senha escondidas):

```cpp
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
```

<!-- COLOQUE AQUI: circuito físico com o LED e o divisor, e fotos dos testes -->
![Circuito físico com LED (divisor 10k/10k, G27)](../imagens/circuito_sensor_5v_divisor_led_g27.png)
![Testes da Versão 2 com o LED](../imagens/testes_v2_led.png)

### Como a função funciona

A lógica é simples e direta:

- No `setup()`, configuro o pino do LED como saída e conecto no Wi-Fi.
- No `loop()`, leio o sensor com `analogRead(PIN_SENSOR)` (valor de 0 a 4095).
- Se a leitura passar de `LIMITE_GAS` (ajustei em 1500 depois de olhar o
  Serial Monitor com ar limpo), considero que tem gás: `alertaGas = true`.
- O LED acende na hora (`digitalWrite(PIN_LED, HIGH)`) se o alerta for
  verdadeiro, e apaga em ar limpo.
- A cada 5 segundos, monto um JSON com a leitura e o estado do alerta e mando
  para o servidor via `HTTPClient`. Se o Wi-Fi cair no meio, tento reconectar.

O detalhe do divisor: como ele corta a tensão pela metade, a leitura "crua" que
chega no ESP32 já está escalada. Por isso o `LIMITE_GAS` foi calibrado
observando o Serial Monitor em ar limpo e com o gás simulado (isqueiro sem
chama, por perto), e não um valor tirado do papel.

## Como rodar

1. Abra o `src/firmware.ino` (ou o arquivo do Wokwi) na Arduino IDE ou PlatformIO.
2. Preencha `ssid` e `password` com a sua rede Wi-Fi.
3. Ajuste `LIMITE_GAS` conforme o seu sensor (veja o Serial Monitor com ar limpo).
4. Faça o upload para o ESP32 e abra o Serial Monitor (115200 baud) para
   acompanhar as leituras.

## Estrutura do projeto

```
G-s-sensor/
├── README.md
├── src/
│   └── firmware.ino        # código final (Versão 2, com LED)
├── wokwi/
│   ├── diagram.json        # circuito simulado
│   └── firmware.ino        # cópia usada no simulador
└── imagens/                # fotos do protótipo e dos testes
```

## Próximos passos

Se eu fosse levar adiante, a melhoria mais óbvia seria trocar o envio via HTTP
por **MQTT**: um broker recebe a leitura e qualquer cliente assina o tópico,
sem precisar de um servidor HTTP próprio. Também daria para adicionar uma
**histerese** (dois limiares, um para acender e outro para apagar) para o LED
não ficar piscando quando a leitura fica na borda. Mas a Versão 2 já faz o que
se propôs: avisa quando tem gás.

## Sobre as imagens

As fotos enviadas durante o desenvolvimento devem ser colocadas na pasta
`imagens/` com os nomes usados acima. Mapeamento rápido:

| Arquivo recebido                  | Uso no README                        |
|-----------------------------------|--------------------------------------|
| `protoboard_com_display.png`      | Protótipo V1 com display             |
| `image-1.png`, `image-2.png`      | Testes iniciais do sensor (V1)       |
| `image-3.png`                     | Teste do MQ-2 completo (V1)          |
| `circuito_sensor_5v_divisor_led_g27.png` | Circuito V2 com LED (G27)    |
| `image-5.png`, `image-6.png`      | Testes da Versão 2 com o LED         |
