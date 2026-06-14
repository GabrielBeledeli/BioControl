# 🐮 BioControl - Sistema de Ambientação para Confinamento de Gado

Este documento descreve a arquitetura de comunicação MQTT do sistema BioControl, detalhando quem gera e quem consome cada informação.

## 🌐 Configurações de Rede
*   **Broker:** `broker.hivemq.com`
*   **Porta:** `1883`
*   **Prefixo dos Tópicos:** `biocontrol/`

---

## 📊 1. Monitoramento (Sensores e Indicadores)
| Tópico | Descrição | Origem (Publisher) | Destino (Subscriber) |
| :--- | :--- | :--- | :--- |
| `biocontrol/temperatura` | Temperatura em °C | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/umidade` | Umidade Relativa em % | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/luminosidade` | Nível de Luz em % | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/indicador/itu` | Índice de Temperatura e Umidade | **Node-RED** | MQTT Panel |

---

## ⚡ 2. Status em Tempo Real (Atuadores e Sistema)
*Estes tópicos refletem o estado REAL dos componentes no hardware.*

| Tópico | Descrição | Origem (Publisher) | Destino (Subscriber) |
| :--- | :--- | :--- | :--- |
| `biocontrol/status/ventilacao` | Estado da Ventilação (`1`=ON, `0`=OFF) | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/status/aspersao` | Estado da Aspersão (`1`=ON, `0`=OFF) | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/status/iluminacao` | Estado da Iluminação (`1`=ON, `0`=OFF) | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/status/modo` | Modo do Sistema (`AUTO` ou `MANUAL`) | ESP32 | Node-RED / MQTT Panel |
| `biocontrol/status/hora_atual` | Sincronização de Hora (0-23) | **Node-RED** | ESP32 |

---

## ⚙️ 3. Configurações (Setpoints)
*Valores usados para a lógica automática do ESP32.*

| Tópico | Descrição | Origem (Publisher) | Destino (Subscriber) |
| :--- | :--- | :--- | :--- |
| `biocontrol/config/limite_temp_vent` | Define temp. para ligar ventilação | Node-RED / MQTT Panel | ESP32 |
| `biocontrol/config/limite_temp_asp` | Define temp. para ligar aspersão | Node-RED / MQTT Panel | ESP32 |
| `biocontrol/config/limite_umid_asp` | Define umidade para ligar aspersão | Node-RED / MQTT Panel | ESP32 |
| `biocontrol/config/limite_lux_lig` | Define luz para ligar iluminação | Node-RED / MQTT Panel | ESP32 |
| `biocontrol/config/hora_inicio_luz` | Define hora inicial permitida (luz) | Node-RED / MQTT Panel | ESP32 |
| `biocontrol/config/hora_fim_luz` | Define hora final permitida (luz) | Node-RED / MQTT Panel | ESP32 |

### 🔄 Confirmação de Configuração (Feedback do Hardware)
*O ESP32 publica nestes tópicos para confirmar que salvou o novo limite.*
*   `biocontrol/config/atual/limite_temp_vent`
*   `biocontrol/config/atual/limite_temp_asp`
*   `biocontrol/config/atual/limite_umid_asp`
*   `biocontrol/config/atual/limite_lux_lig`
*   `biocontrol/config/atual/hora_inicio_luz`
*   `biocontrol/config/atual/hora_fim_luz`

---

## 🎮 4. Comandos Manuais (Sincronização)
*Nesta arquitetura, o comando pode vir da nuvem ou dos botões físicos.*

| Tópico | Descrição | Origem (Publisher) | Destino (Subscriber) |
| :--- | :--- | :--- | :--- |
| `biocontrol/cmd/modo` | Alterna modo (`AUTO`/`MANUAL`) | Node-RED / MQTT Panel / **ESP32 (Botões)** | ESP32 / Node-RED / MQTT Panel |
| `biocontrol/cmd/ventilacao` | Comando Ventilação (`1`/`0`) | Node-RED / MQTT Panel / **ESP32 (Botões)** | ESP32 / Node-RED / MQTT Panel |
| `biocontrol/cmd/aspersao` | Comando Aspersão (`1`/`0`) | Node-RED / MQTT Panel / **ESP32 (Botões)** | ESP32 / Node-RED / MQTT Panel |
| `biocontrol/cmd/iluminacao` | Comando Iluminação (`1`/`0`) | Node-RED / MQTT Panel / **ESP32 (Botões)** | ESP32 / Node-RED / MQTT Panel |

---

## Desenvolvido Por

- **Gabriel Beledeli Hul**
- **Alisson Eraldo**

---

Engenharia de Software 5A — Centro Universitário Campo Real
