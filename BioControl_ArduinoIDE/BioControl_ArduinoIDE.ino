/*                    BioControl
 * ============================================================
 *  SISTEMA BioControl — AMBIÊNCIA PARA CONFINAMENTO BOVINO
 *
 *  Sensores  : DHT11 (temp/umid) + LDR (luminosidade)
 *  Atuadores : Relé Ventilação (GPIO25) + Relé Aspersão (GPIO26)
 *            + Relé Iluminação (GPIO27)
 *  Botões    : Ventilação (GPIO32) + Aspersão (GPIO33)
 *            + Iluminação (GPIO18)
 *  LEDs      : Ventilação (GPIO14) + Aspersão (GPIO12)
 *            + Iluminação (GPIO13)
 *
 *  Autores: Gabriel Beledeli Hul; Alisson Eraldo da Silva
 * ============================================================
 *
 *  TÓPICOS MQTT — PUBLICAÇÃO (ESP32 → App / Node-RED)
 *  ─────────────────────────────────────────────────────────
 *  biocontrol/temperatura              → leitura °C
 *  biocontrol/umidade                  → leitura %
 *  biocontrol/luminosidade             → leitura lux (0-100%)
 *  biocontrol/status/ventilacao        → "1" / "0"
 *  biocontrol/status/aspersao          → "1" / "0"
 *  biocontrol/status/iluminacao        → "1" / "0"
 *  biocontrol/config/atual/limite_temp_vent
 *  biocontrol/config/atual/limite_temp_asp
 *  biocontrol/config/atual/limite_umid_asp
 *  biocontrol/config/atual/limite_lux_lig
 *
 *  TÓPICOS MQTT — ASSINATURA (App / Node-RED → ESP32)
 *  ─────────────────────────────────────────────────────────
 *  biocontrol/cmd/ventilacao           → "1" / "0"
 *  biocontrol/cmd/aspersao             → "1" / "0"
 *  biocontrol/cmd/iluminacao           → "1" / "0"
 *  biocontrol/cmd/modo                 → "AUTO" / "MANUAL"
 *  biocontrol/config/limite_temp_vent  → ex: "22.5"
 *  biocontrol/config/limite_temp_asp   → ex: "25.0"
 *  biocontrol/config/limite_umid_asp   → ex: "60.0"
 *  biocontrol/config/limite_lux_lig    → ex: "30.0"
 * ============================================================
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// ─── PINAGEM ──────────────────────────────────────────────
// Sensores
#define DHTPIN        4       // DHT11 — data
#define DHTTYPE       DHT11
#define LDR_PIN       34      // LDR — saída analógica (ADC1)

// Relés (LOW = ativo na maioria dos módulos de mercado)
#define RELE_VENT     25      // Ventiladores
#define RELE_ASP      26      // Aspersores
#define RELE_ILUM     27      // Iluminação

// Botões físicos (todos com INPUT_PULLUP interno)
#define BTN_VENT      32
#define BTN_ASP       33
#define BTN_ILUM      18

// LEDs indicativos
#define LED_VENT      14
#define LED_ASP       12
#define LED_ILUM      13

// ─── Wi-Fi ────────────────────────────────────────────────
const char* ssid     = "ENG_SOFT";
const char* password = "software";

// ─── MQTT ─────────────────────────────────────────────────
const char* mqtt_server    = "broker.hivemq.com";
const int   mqtt_port      = 1883;
const char* mqtt_client_id = "BioControl_ESP32_01";

// — Publicação — leituras
const char* topic_temperatura  = "biocontrol/temperatura";
const char* topic_umidade      = "biocontrol/umidade";
const char* topic_luminosidade = "biocontrol/luminosidade";

// — Publicação — status dos atuadores
const char* topic_status_vent = "biocontrol/status/ventilacao";
const char* topic_status_asp  = "biocontrol/status/aspersao";
const char* topic_status_ilum = "biocontrol/status/iluminacao";

// — Publicação — limites atuais (retain=true → app sempre recebe)
const char* topic_atual_lim_tv  = "biocontrol/config/atual/limite_temp_vent";
const char* topic_atual_lim_ta  = "biocontrol/config/atual/limite_temp_asp";
const char* topic_atual_lim_ua  = "biocontrol/config/atual/limite_umid_asp";
const char* topic_atual_lim_lux = "biocontrol/config/atual/limite_lux_lig";

// — Assinatura — comandos manuais
const char* topic_cmd_vent = "biocontrol/cmd/ventilacao";
const char* topic_cmd_asp  = "biocontrol/cmd/aspersao";
const char* topic_cmd_ilum = "biocontrol/cmd/iluminacao";
const char* topic_cmd_modo = "biocontrol/cmd/modo";

// — Assinatura — configuração dinâmica dos limites
const char* topic_cfg_lim_tv  = "biocontrol/config/limite_temp_vent";
const char* topic_cfg_lim_ta  = "biocontrol/config/limite_temp_asp";
const char* topic_cfg_lim_ua  = "biocontrol/config/limite_umid_asp";
const char* topic_cfg_lim_lux = "biocontrol/config/limite_lux_lig";

// ─── Limites dinâmicos (alteráveis via MQTT em tempo real) ─
float limite_temp_vent = 25.0;  // °C → liga ventilação
float limite_temp_asp  = 28.0;  // °C → condição para aspersão
float limite_umid_asp  = 60.0;  // %  → umidade mínima para aspersão
float limite_lux_lig   = 30.0;  // %  → abaixo disso liga iluminação

// ─── Estado dos atuadores ─────────────────────────────────
bool ventilacao_ativa = false;
bool aspersao_ativa   = false;
bool iluminacao_ativa = false;
bool modo_automatico  = true;

// ─── Debounce dos botões ──────────────────────────────────
unsigned long debounce_vent = 0;
unsigned long debounce_asp  = 0;
unsigned long debounce_ilum = 0;
const long    DEBOUNCE_MS   = 250;

// ─── Timers ───────────────────────────────────────────────
unsigned long ultima_leitura        = 0;
unsigned long ultima_pub_limites    = 0;
const long    intervalo             = 5000;   // leitura dos sensores
const long    intervalo_pub_limites = 15000;  // publica limites no MQTT

DHT dht(DHTPIN, DHTTYPE);
WiFiClient   espClient;
PubSubClient mqttClient(espClient);

// ══════════════════════════════════════════════════════════
//  HELPERS DE ATUADORES
// ══════════════════════════════════════════════════════════

void setVentilacao(bool ligar) {
  ventilacao_ativa = ligar;
  digitalWrite(RELE_VENT, ligar ? LOW : HIGH);  // relé ativo em LOW
  digitalWrite(LED_VENT,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_vent, ligar ? "1" : "0", true);
  Serial.print("Ventilacao: "); Serial.println(ligar ? "LIGADA" : "DESLIGADA");
}

void setAspersao(bool ligar) {
  aspersao_ativa = ligar;
  digitalWrite(RELE_ASP, ligar ? LOW : HIGH);
  digitalWrite(LED_ASP,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_asp, ligar ? "1" : "0", true);
  Serial.print("Aspersao: "); Serial.println(ligar ? "LIGADA" : "DESLIGADA");
}

void setIluminacao(bool ligar) {
  iluminacao_ativa = ligar;
  digitalWrite(RELE_ILUM, ligar ? LOW : HIGH);
  digitalWrite(LED_ILUM,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_ilum, ligar ? "1" : "0", true);
  Serial.print("Iluminacao: "); Serial.println(ligar ? "LIGADA" : "DESLIGADA");
}

// ══════════════════════════════════════════════════════════
//  PUBLICA LIMITES ATUAIS (retain=true — Node-RED e app
//  recebem o valor mesmo ao reconectar)
// ══════════════════════════════════════════════════════════
void publicarLimitesAtuais() {
  char buf[10];

  dtostrf(limite_temp_vent, 4, 1, buf);
  mqttClient.publish(topic_atual_lim_tv, buf, true);

  dtostrf(limite_temp_asp, 4, 1, buf);
  mqttClient.publish(topic_atual_lim_ta, buf, true);

  dtostrf(limite_umid_asp, 4, 1, buf);
  mqttClient.publish(topic_atual_lim_ua, buf, true);

  dtostrf(limite_lux_lig, 4, 1, buf);
  mqttClient.publish(topic_atual_lim_lux, buf, true);

  Serial.println("[MQTT] Limites publicados.");
}

// ══════════════════════════════════════════════════════════
//  LEITURA DO LDR → percentual 0-100
//  GPIO34 é ADC1 (12 bits: 0-4095)
//  Divisor de tensão: LDR + 10kΩ pull-down
//  Mais luz = maior tensão = maior valor ADC = maior %
// ══════════════════════════════════════════════════════════
float lerLuminosidade() {
  int raw = analogRead(LDR_PIN);
  float pct = (raw / 4095.0) * 100.0;
  return pct;
}

// ══════════════════════════════════════════════════════════
//  CALLBACK MQTT
// ══════════════════════════════════════════════════════════
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  String t = String(topic);

  Serial.print("[MQTT] "); Serial.print(t);
  Serial.print(" → "); Serial.println(msg);

  // ── Modo AUTO / MANUAL ──────────────────────────────────
  if (t == topic_cmd_modo) {
    if (msg == "AUTO") {
      modo_automatico = true;
      Serial.println("Modo: AUTOMATICO");
    } else if (msg == "MANUAL") {
      modo_automatico = false;
      Serial.println("Modo: MANUAL");
    }
    return;
  }

  // ── Comandos manuais (só executados no modo MANUAL) ─────
  if (!modo_automatico) {
    if (t == topic_cmd_vent) { setVentilacao(msg == "1"); return; }
    if (t == topic_cmd_asp)  { setAspersao(msg == "1");   return; }
    if (t == topic_cmd_ilum) { setIluminacao(msg == "1"); return; }
  }

  // ── Configuração dinâmica dos limites ───────────────────
  if (t == topic_cfg_lim_tv) {
    float v = atof(msg.c_str());
    if (v > 0 && v < 60) {
      limite_temp_vent = v;
      Serial.print("Novo limite temp ventilacao: "); Serial.println(v, 1);
      publicarLimitesAtuais();
    }
    return;
  }
  if (t == topic_cfg_lim_ta) {
    float v = atof(msg.c_str());
    if (v > 0 && v < 60) {
      limite_temp_asp = v;
      Serial.print("Novo limite temp aspersao: "); Serial.println(v, 1);
      publicarLimitesAtuais();
    }
    return;
  }
  if (t == topic_cfg_lim_ua) {
    float v = atof(msg.c_str());
    if (v >= 0 && v <= 100) {
      limite_umid_asp = v;
      Serial.print("Novo limite umidade aspersao: "); Serial.println(v, 1);
      publicarLimitesAtuais();
    }
    return;
  }
  if (t == topic_cfg_lim_lux) {
    float v = atof(msg.c_str());
    if (v >= 0 && v <= 100) {
      limite_lux_lig = v;
      Serial.print("Novo limite luminosidade iluminacao: "); Serial.println(v, 1);
      publicarLimitesAtuais();
    }
    return;
  }
}

// ══════════════════════════════════════════════════════════
//  RECONEXÃO MQTT
// ══════════════════════════════════════════════════════════
void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Conectando ao broker MQTT...");
    if (mqttClient.connect(mqtt_client_id)) {
      Serial.println(" conectado!");

      // Comandos
      mqttClient.subscribe(topic_cmd_vent);
      mqttClient.subscribe(topic_cmd_asp);
      mqttClient.subscribe(topic_cmd_ilum);
      mqttClient.subscribe(topic_cmd_modo);

      // Limites dinâmicos
      mqttClient.subscribe(topic_cfg_lim_tv);
      mqttClient.subscribe(topic_cfg_lim_ta);
      mqttClient.subscribe(topic_cfg_lim_ua);
      mqttClient.subscribe(topic_cfg_lim_lux);

      delay(300);
      publicarLimitesAtuais();

    } else {
      Serial.print("Falhou (rc=");
      Serial.print(mqttClient.state());
      Serial.println("). Tentando em 5s...");
      delay(5000);
    }
  }
}

// ══════════════════════════════════════════════════════════
//  LEITURA DOS BOTÕES FÍSICOS (toggle com debounce)
//  Botões em modo MANUAL: alternam o atuador correspondente
//  Botão pressionado em AUTO: ignora (não interrompe lógica)
// ══════════════════════════════════════════════════════════
void verificarBotoes() {
  unsigned long agora = millis();

  // Botão Ventilação (GPIO32 — pull-up interno, LOW quando pressionado)
  if (digitalRead(BTN_VENT) == LOW && (agora - debounce_vent > DEBOUNCE_MS)) {
    debounce_vent = agora;
    if (!modo_automatico) {
      setVentilacao(!ventilacao_ativa);
      Serial.println("[BTN] Ventilacao alternada manualmente.");
    } else {
      Serial.println("[BTN] Ignorado — modo AUTO ativo.");
    }
  }

  // Botão Aspersão (GPIO33 — pull-up interno)
  if (digitalRead(BTN_ASP) == LOW && (agora - debounce_asp > DEBOUNCE_MS)) {
    debounce_asp = agora;
    if (!modo_automatico) {
      setAspersao(!aspersao_ativa);
      Serial.println("[BTN] Aspersao alternada manualmente.");
    } else {
      Serial.println("[BTN] Ignorado — modo AUTO ativo.");
    }
  }

  // Botão Iluminação (GPIO18 — pull-up interno disponível)
  if (digitalRead(BTN_ILUM) == LOW && (agora - debounce_ilum > DEBOUNCE_MS)) {
    debounce_ilum = agora;
    if (!modo_automatico) {
      setIluminacao(!iluminacao_ativa);
      Serial.println("[BTN] Iluminacao alternada manualmente.");
    } else {
      Serial.println("[BTN] Ignorado — modo AUTO ativo.");
    }
  }
}

// ══════════════════════════════════════════════════════════
//  SETUP
// ══════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== Sistema BioControl ===");

  // Saídas
  pinMode(RELE_VENT, OUTPUT); digitalWrite(RELE_VENT, HIGH); // relé desligado
  pinMode(RELE_ASP,  OUTPUT); digitalWrite(RELE_ASP,  HIGH);
  pinMode(RELE_ILUM, OUTPUT); digitalWrite(RELE_ILUM, HIGH);
  pinMode(LED_VENT,  OUTPUT); digitalWrite(LED_VENT,  LOW);
  pinMode(LED_ASP,   OUTPUT); digitalWrite(LED_ASP,   LOW);
  pinMode(LED_ILUM,  OUTPUT); digitalWrite(LED_ILUM,  LOW);

  // Entradas
  pinMode(BTN_VENT, INPUT_PULLUP);
  pinMode(BTN_ASP,  INPUT_PULLUP);
  pinMode(BTN_ILUM, INPUT_PULLUP);   // GPIO18 — pull-up interno

  // Sensor DHT11
  dht.begin();

  // Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Conectando ao Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
  }
  Serial.print("\nWi-Fi OK — IP: ");
  Serial.println(WiFi.localIP());

  // MQTT
  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setCallback(mqttCallback);

  Serial.println("Setup concluido.\n");
}

// ══════════════════════════════════════════════════════════
//  LOOP
// ══════════════════════════════════════════════════════════
void loop() {
  if (!mqttClient.connected()) reconnectMQTT();
  mqttClient.loop();

  verificarBotoes();

  unsigned long agora = millis();

  // ── Publicação periódica dos limites ────────────────────
  if (agora - ultima_pub_limites >= intervalo_pub_limites) {
    ultima_pub_limites = agora;
    publicarLimitesAtuais();
  }

  // ── Leitura dos sensores e lógica de controle ───────────
  if (agora - ultima_leitura >= intervalo) {
    ultima_leitura = agora;

    float umidade     = dht.readHumidity();
    float temperatura = dht.readTemperature();
    float luminosidade = lerLuminosidade();

    if (isnan(umidade) || isnan(temperatura)) {
      Serial.println("[ERRO] Falha na leitura do DHT11.");
      return;
    }

    // Log serial
    Serial.println("─────────────────────────────");
    Serial.print("Temperatura  : "); Serial.print(temperatura, 1);  Serial.println(" C");
    Serial.print("Umidade      : "); Serial.print(umidade, 1);      Serial.println(" %");
    Serial.print("Luminosidade : "); Serial.print(luminosidade, 1); Serial.println(" %");
    Serial.print("Modo         : "); Serial.println(modo_automatico ? "AUTO" : "MANUAL");
    Serial.print("Lim.Vent     : "); Serial.print(limite_temp_vent, 1); Serial.println(" C");
    Serial.print("Lim.Asp Temp : "); Serial.print(limite_temp_asp, 1);  Serial.println(" C");
    Serial.print("Lim.Asp Umid : "); Serial.print(limite_umid_asp, 1);  Serial.println(" %");
    Serial.print("Lim.Lux Lig  : "); Serial.print(limite_lux_lig, 1);   Serial.println(" %");

    // Publica leituras no MQTT
    char buf[10];
    dtostrf(temperatura,   4, 1, buf); mqttClient.publish(topic_temperatura,  buf);
    dtostrf(umidade,       4, 1, buf); mqttClient.publish(topic_umidade,      buf);
    dtostrf(luminosidade,  4, 1, buf); mqttClient.publish(topic_luminosidade, buf);

    // ── Lógica automática ───────────────────────────────
    if (modo_automatico) {

      // Ventilação: liga se temperatura acima do limite
      bool deveVentilar = (temperatura > limite_temp_vent);
      if (deveVentilar != ventilacao_ativa) setVentilacao(deveVentilar);

      // Aspersão: liga se temperatura E umidade acima/abaixo dos limites
      bool deveAspersar = (temperatura > limite_temp_asp) && (umidade < limite_umid_asp);
      if (deveAspersar != aspersao_ativa) setAspersao(deveAspersar);

      // Iluminação: liga se luminosidade abaixo do limite (ambiente escuro)
      bool deveLigarLuz = (luminosidade < limite_lux_lig);
      if (deveLigarLuz != iluminacao_ativa) setIluminacao(deveLigarLuz);
    }

    Serial.print("Ventilacao   : "); Serial.println(ventilacao_ativa ? "LIGADA" : "DESLIGADA");
    Serial.print("Aspersao     : "); Serial.println(aspersao_ativa   ? "LIGADA" : "DESLIGADA");
    Serial.print("Iluminacao   : "); Serial.println(iluminacao_ativa ? "LIGADA" : "DESLIGADA");
  }
}
