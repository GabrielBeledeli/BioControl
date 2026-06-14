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
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// ─── PINAGEM ──────────────────────────────────────────────
#define DHTPIN        4
#define DHTTYPE       DHT11
#define LDR_PIN       34

#define RELE_VENT     25
#define RELE_ASP      26
#define RELE_ILUM     27

#define BTN_VENT      32
#define BTN_ASP       33
#define BTN_ILUM      18

#define LED_VENT      14
#define LED_ASP       12
#define LED_ILUM      13

// ─── Wi-Fi ────────────────────────────────────────────────
const char* ssid     = "Gabriel";
const char* password = "7h329ijaY8";

// ─── MQTT ─────────────────────────────────────────────────
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port   = 1883;

char mqtt_client_id[32];

// — Tópicos publicação —
const char* topic_temperatura  = "biocontrol/temperatura";
const char* topic_umidade      = "biocontrol/umidade";
const char* topic_luminosidade = "biocontrol/luminosidade";
const char* topic_status_vent  = "biocontrol/status/ventilacao";
const char* topic_status_asp   = "biocontrol/status/aspersao";
const char* topic_status_ilum  = "biocontrol/status/iluminacao";
const char* topic_status_modo  = "biocontrol/status/modo";
const char* topic_atual_lim_tv  = "biocontrol/config/atual/limite_temp_vent";
const char* topic_atual_lim_ta  = "biocontrol/config/atual/limite_temp_asp";
const char* topic_atual_lim_ua  = "biocontrol/config/atual/limite_umid_asp";
const char* topic_atual_lim_lux = "biocontrol/config/atual/limite_lux_lig";
const char* topic_atual_hr_ini  = "biocontrol/config/atual/hora_inicio_luz";
const char* topic_atual_hr_fim  = "biocontrol/config/atual/hora_fim_luz";

// — Tópicos assinatura —
const char* topic_cmd_vent    = "biocontrol/cmd/ventilacao";
const char* topic_cmd_asp     = "biocontrol/cmd/aspersao";
const char* topic_cmd_ilum    = "biocontrol/cmd/iluminacao";
const char* topic_cmd_modo    = "biocontrol/cmd/modo";
const char* topic_cfg_lim_tv  = "biocontrol/config/limite_temp_vent";
const char* topic_cfg_lim_ta  = "biocontrol/config/limite_temp_asp";
const char* topic_cfg_lim_ua  = "biocontrol/config/limite_umid_asp";
const char* topic_cfg_lim_lux = "biocontrol/config/limite_lux_lig";
const char* topic_cfg_hr_ini  = "biocontrol/config/hora_inicio_luz";
const char* topic_cfg_hr_fim  = "biocontrol/config/hora_fim_luz";
const char* topic_sync_hora   = "biocontrol/status/hora_atual";

// ─── Limites dinâmicos ────────────────────────────────────
float limite_temp_vent = 25.0;
float limite_temp_asp  = 28.0;
float limite_umid_asp  = 60.0;
float limite_lux_lig   = 30.0;
int   hora_inicio_luz  = 4;
int   hora_fim_luz     = 22;
int   hora_atual       = 0;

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
unsigned long ultima_tentativa_mqtt = 0;
const long    intervalo             = 5000;
const long    intervalo_pub_limites = 15000;
const long    intervalo_reconexao   = 5000;  

DHT dht(DHTPIN, DHTTYPE);
WiFiClient   espClient;
PubSubClient mqttClient(espClient);

// ══════════════════════════════════════════════════════════
//  HELPERS DE ATUADORES
// ══════════════════════════════════════════════════════════

void setVentilacao(bool ligar) {
  ventilacao_ativa = ligar;
  digitalWrite(RELE_VENT, ligar ? LOW : HIGH);
  digitalWrite(LED_VENT,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_vent, ligar ? "1" : "0", true);
}

void setAspersao(bool ligar) {
  aspersao_ativa = ligar;
  digitalWrite(RELE_ASP, ligar ? LOW : HIGH);
  digitalWrite(LED_ASP,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_asp, ligar ? "1" : "0", true);
}

void setIluminacao(bool ligar) {
  iluminacao_ativa = ligar;
  digitalWrite(RELE_ILUM, ligar ? LOW : HIGH);
  digitalWrite(LED_ILUM,  ligar ? HIGH : LOW);
  mqttClient.publish(topic_status_ilum, ligar ? "1" : "0", true);
}

void publicarLimitesAtuais() {
  char buf[10];
  dtostrf(limite_temp_vent, 4, 1, buf); mqttClient.publish(topic_atual_lim_tv,  buf, true);
  dtostrf(limite_temp_asp,  4, 1, buf); mqttClient.publish(topic_atual_lim_ta,  buf, true);
  dtostrf(limite_umid_asp,  4, 1, buf); mqttClient.publish(topic_atual_lim_ua,  buf, true);
  dtostrf(limite_lux_lig,   4, 1, buf); mqttClient.publish(topic_atual_lim_lux, buf, true);
  
  itoa(hora_inicio_luz, buf, 10); mqttClient.publish(topic_atual_hr_ini, buf, true);
  itoa(hora_fim_luz,    buf, 10); mqttClient.publish(topic_atual_hr_fim, buf, true);
}

float lerLuminosidade() {
  int raw = analogRead(LDR_PIN);
  return (raw / 4095.0) * 100.0;
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  String t = String(topic);

  if (t == topic_cmd_modo) {
    if (msg == "AUTO")   { modo_automatico = true; }
    if (msg == "MANUAL") { modo_automatico = false; }
    mqttClient.publish(topic_status_modo, modo_automatico ? "AUTO" : "MANUAL", true);
    return;
  }

  if (!modo_automatico) {
    if (t == topic_cmd_vent) { setVentilacao(msg == "1"); return; }
    if (t == topic_cmd_asp)  { setAspersao(msg == "1");   return; }
    if (t == topic_cmd_ilum) { setIluminacao(msg == "1"); return; }
  }

  if (t == topic_cfg_lim_tv) {
    float v = atof(msg.c_str());
    if (v > 0 && v < 60) { limite_temp_vent = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_cfg_lim_ta) {
    float v = atof(msg.c_str());
    if (v > 0 && v < 60) { limite_temp_asp = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_cfg_lim_ua) {
    float v = atof(msg.c_str());
    if (v >= 0 && v <= 100) { limite_umid_asp = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_cfg_lim_lux) {
    float v = atof(msg.c_str());
    if (v >= 0 && v <= 100) { limite_lux_lig = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_cfg_hr_ini) {
    int v = atoi(msg.c_str());
    if (v >= 0 && v <= 23) { hora_inicio_luz = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_cfg_hr_fim) {
    int v = atoi(msg.c_str());
    if (v >= 0 && v <= 23) { hora_fim_luz = v; publicarLimitesAtuais(); }
    return;
  }
  if (t == topic_sync_hora) {
    hora_atual = atoi(msg.c_str());
    return;
  }
}

void reconnectMQTT() {
  unsigned long agora = millis();
  if (agora - ultima_tentativa_mqtt < intervalo_reconexao) return;
  ultima_tentativa_mqtt = agora;

  Serial.print("Conectando ao MQTT... ");
  if (mqttClient.connect(mqtt_client_id)) {
    Serial.println("OK!");
    mqttClient.subscribe(topic_cmd_vent);
    mqttClient.subscribe(topic_cmd_asp);
    mqttClient.subscribe(topic_cmd_ilum);
    mqttClient.subscribe(topic_cmd_modo);
    mqttClient.subscribe(topic_cfg_lim_tv);
    mqttClient.subscribe(topic_cfg_lim_ta);
    mqttClient.subscribe(topic_cfg_lim_ua);
    mqttClient.subscribe(topic_cfg_lim_lux);
    mqttClient.subscribe(topic_cfg_hr_ini);
    mqttClient.subscribe(topic_cfg_hr_fim);
    mqttClient.subscribe(topic_sync_hora);

    publicarLimitesAtuais();
    mqttClient.publish(topic_status_modo, "AUTO", true);
    mqttClient.publish(topic_cmd_modo, "AUTO", true); 
  } else {
    Serial.print("Erro "); Serial.println(mqttClient.state());
  }
}

void piscarFeedback(int vezes) {
  for (int i = 0; i < vezes; i++) {
    digitalWrite(LED_VENT, HIGH); digitalWrite(LED_ASP, HIGH); digitalWrite(LED_ILUM, HIGH);
    delay(200);
    digitalWrite(LED_VENT, LOW); digitalWrite(LED_ASP, LOW); digitalWrite(LED_ILUM, LOW);
    delay(200);
  }
  digitalWrite(LED_VENT, ventilacao_ativa ? HIGH : LOW);
  digitalWrite(LED_ASP, aspersao_ativa ? HIGH : LOW);
  digitalWrite(LED_ILUM, iluminacao_ativa ? HIGH : LOW);
}

void verificarBotoes() {
  unsigned long agora = millis();
  if (digitalRead(BTN_VENT) == LOW && digitalRead(BTN_ASP) == LOW) {
    unsigned long inicioHold = millis();
    while (digitalRead(BTN_VENT) == LOW && digitalRead(BTN_ASP) == LOW) {
      if (millis() - inicioHold > 1000) {
        modo_automatico = !modo_automatico;
        mqttClient.publish(topic_status_modo, modo_automatico ? "AUTO" : "MANUAL", true);
        piscarFeedback(modo_automatico ? 3 : 1);
        while(digitalRead(BTN_VENT) == LOW || digitalRead(BTN_ASP) == LOW) delay(10);
        return;
      }
      delay(10);
    }
  }

  if (digitalRead(BTN_VENT) == LOW && (agora - debounce_vent > DEBOUNCE_MS)) {
    delay(50);
    if (digitalRead(BTN_VENT) == LOW) {
      debounce_vent = agora;
      if (modo_automatico) {
        modo_automatico = false;
        mqttClient.publish(topic_status_modo, "MANUAL", true);
        piscarFeedback(1);
      }
      setVentilacao(!ventilacao_ativa);
    }
  }

  if (digitalRead(BTN_ASP) == LOW && (agora - debounce_asp > DEBOUNCE_MS)) {
    delay(50);
    if (digitalRead(BTN_ASP) == LOW) {
      debounce_asp = agora;
      if (modo_automatico) {
        modo_automatico = false;
        mqttClient.publish(topic_status_modo, "MANUAL", true);
        piscarFeedback(1);
      }
      setAspersao(!aspersao_ativa);
    }
  }

  if (digitalRead(BTN_ILUM) == LOW && (agora - debounce_ilum > DEBOUNCE_MS)) {
    delay(50);
    if (digitalRead(BTN_ILUM) == LOW) {
      debounce_ilum = agora;
      if (modo_automatico) {
        modo_automatico = false;
        mqttClient.publish(topic_status_modo, "MANUAL", true);
        piscarFeedback(1);
      }
      setIluminacao(!iluminacao_ativa);
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n=== BioControl Ready ===");
  modo_automatico = true;

  pinMode(RELE_VENT, OUTPUT); digitalWrite(RELE_VENT, HIGH);
  pinMode(RELE_ASP,  OUTPUT); digitalWrite(RELE_ASP,  HIGH);
  pinMode(RELE_ILUM, OUTPUT); digitalWrite(RELE_ILUM, HIGH);
  pinMode(LED_VENT,  OUTPUT); digitalWrite(LED_VENT,  LOW);
  pinMode(LED_ASP,   OUTPUT); digitalWrite(LED_ASP,   LOW);
  pinMode(LED_ILUM,  OUTPUT); digitalWrite(LED_ILUM,  LOW);

  pinMode(BTN_VENT, INPUT_PULLUP);
  pinMode(BTN_ASP,  INPUT_PULLUP);
  pinMode(BTN_ILUM, INPUT_PULLUP);

  dht.begin();
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }

  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(mqtt_client_id, sizeof(mqtt_client_id), "BioCtrl_%02X%02X%02X", mac[3], mac[4], mac[5]);

  mqttClient.setKeepAlive(60);
  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setCallback(mqttCallback);
}

void loop() {
  verificarBotoes();
  if (!mqttClient.connected()) reconnectMQTT();
  else mqttClient.loop();

  unsigned long agora = millis();
  if (agora - ultima_pub_limites >= intervalo_pub_limites) {
    ultima_pub_limites = agora;
    if (mqttClient.connected()) publicarLimitesAtuais();
  }

  if (agora - ultima_leitura >= intervalo) {
    ultima_leitura = agora;

    float umid = dht.readHumidity();
    float temp = dht.readTemperature();
    float lux  = lerLuminosidade();

    if (isnan(umid) || isnan(temp)) return;

    Serial.println("\n--- STATUS BIOCONTROL ---");
    Serial.print("Temp: "); Serial.print(temp, 1); Serial.print("C | ");
    Serial.print("Umid: "); Serial.print(umid, 1); Serial.print("% | ");
    Serial.print("Luz: ");  Serial.print(lux, 1);  Serial.println("%");
    
    Serial.print("Modo: "); Serial.print(modo_automatico ? "AUTO" : "MANUAL");
    Serial.print(" | Hora: "); Serial.print(hora_atual); Serial.print("h");
    Serial.print(" | Janela: "); Serial.print(hora_inicio_luz); Serial.print("h-"); Serial.print(hora_fim_luz); Serial.println("h");
    
    Serial.print("Vent: "); Serial.print(ventilacao_ativa ? "ON " : "OFF");
    Serial.print(" | Asp: "); Serial.print(aspersao_ativa ? "ON " : "OFF");
    Serial.print(" | Ilum: "); Serial.println(iluminacao_ativa ? "ON " : "OFF");
    Serial.println("-------------------------");

    if (mqttClient.connected()) {
      char buf[10];
      dtostrf(temp, 4, 1, buf); mqttClient.publish(topic_temperatura, buf);
      dtostrf(umid, 4, 1, buf); mqttClient.publish(topic_umidade, buf);
      dtostrf(lux,  4, 1, buf); mqttClient.publish(topic_luminosidade, buf);
    }

    if (modo_automatico) {
      if ((temp > limite_temp_vent) != ventilacao_ativa) setVentilacao(!ventilacao_ativa);
      if (((temp > limite_temp_asp) && (umid < limite_umid_asp)) != aspersao_ativa) setAspersao(!aspersao_ativa);
      
      // Lógica de Iluminação Local (baseada na hora enviada pelo Node-RED)
      bool dentroDoHorario = false;
      if (hora_inicio_luz < hora_fim_luz) {
        dentroDoHorario = (hora_atual >= hora_inicio_luz && hora_atual < hora_fim_luz);
      } else {
        dentroDoHorario = (hora_atual >= hora_inicio_luz || hora_atual < hora_fim_luz);
      }

      bool deveLigarLuz = (lux < limite_lux_lig) && dentroDoHorario;
      if (deveLigarLuz != iluminacao_ativa) setIluminacao(deveLigarLuz);
    }
  }
}
