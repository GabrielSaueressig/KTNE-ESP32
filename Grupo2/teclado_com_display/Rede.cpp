#include "Rede.h"

#include <PubSubClient.h>
#include <WiFi.h>
#include "Config.h"
#include "Log.h"

namespace {

WiFiClient   wifi;
PubSubClient mqtt(wifi);

char topicoStatus[32];
char topicoEvento[32];
char topicoDicaAleatoria[32];
char prefixoDica[32];  // "jogo/modulo/<ID>/dica/"
char assinaturaDica[32];
char idCliente[16];

rede::EstadoPartida estado = rede::EstadoPartida::ESPERA;
bool     vez        = false;
uint8_t  ativo      = 0;  // jogo/modulo/ativo (0 = ninguém)
uint8_t  erros      = 0;  // jogo/erros
uint8_t  acertos    = 0;  // jogo/acertos
uint8_t  total      = 0;  // jogo/total
bool     resolvido  = false;
char     serialBomba[8] = "-----";
uint16_t tempo      = 0;

bool    temDica   = false;
uint8_t origemDica = 0;
char    dica[128] = "";  // radar do Grupo 5 chega a ~86 caracteres

uint32_t ultimaTentativaMs = 0;
bool     wifiConectado     = false;  // só para logar quando muda

bool partidaNaMinhaVez() {
  return mqtt.connected() && estado == rede::EstadoPartida::RODANDO && vez;
}

void aoReceber(char* topico, byte* payload, unsigned int tamanho) {
  char msg[sizeof(dica)];
  if (tamanho > sizeof(msg) - 1) tamanho = sizeof(msg) - 1;
  memcpy(msg, payload, tamanho);
  msg[tamanho] = '\0';
  while (tamanho > 0 && isspace((unsigned char)msg[tamanho - 1])) msg[--tamanho] = '\0';

  // jogo/tempo chega 1x por segundo: fora do log para não poluir
  if (strcmp(topico, "jogo/tempo") != 0) LOG("MQTT <- %s: %s", topico, msg);

  if (strcmp(topico, "jogo/estado") == 0) {
    if (strcmp(msg, "START") == 0) {
      estado    = rede::EstadoPartida::RODANDO;
      resolvido = false;
      temDica   = false;
    } else if (strcmp(msg, "RESET") == 0) {
      estado    = rede::EstadoPartida::ESPERA;
      vez       = false;
      resolvido = false;
      temDica   = false;
      erros     = 0;
      acertos   = 0;
    } else if (strcmp(msg, "VICTORY") == 0) {
      estado = rede::EstadoPartida::VITORIA;
      vez    = false;
    } else if (strcmp(msg, "DEFEAT") == 0) {
      estado = rede::EstadoPartida::DERROTA;
      vez    = false;
    }
  } else if (strcmp(topico, "jogo/modulo/ativo") == 0) {
    ativo = atoi(msg);
    vez   = ativo == config::MODULO_ID;
  } else if (strcmp(topico, "jogo/serial") == 0) {
    strlcpy(serialBomba, msg, sizeof(serialBomba));
  } else if (strcmp(topico, "jogo/tempo") == 0) {
    tempo = atoi(msg);
  } else if (strcmp(topico, "jogo/erros") == 0) {
    erros = atoi(msg);
  } else if (strcmp(topico, "jogo/acertos") == 0) {
    acertos = atoi(msg);
  } else if (strcmp(topico, "jogo/total") == 0) {
    total = atoi(msg);
  } else {
    // jogo/modulo/<ID>/dica/<ORIGEM>
    const size_t n = strlen(prefixoDica);
    int origem = 0, pos = 0;
    if (strncmp(topico, prefixoDica, n) == 0 &&
        sscanf(topico + n, "%d%n", &origem, &pos) == 1 && topico[n + pos] == '\0') {
      origemDica = origem;
      strlcpy(dica, msg, sizeof(dica));
      temDica = true;
    }
  }
}

void conectarMqtt() {
  // LWT: se a placa cair, o broker publica OFFLINE (retain) por nós
  LOG("MQTT: conectando em %s:%u...", config::MQTT_BROKER, config::MQTT_PORTA);
  if (!mqtt.connect(idCliente, topicoStatus, 0, true, "OFFLINE")) {
    // códigos em PubSubClient.h (MQTT_CONNECTION_TIMEOUT = -4, etc.)
    LOG("MQTT: falhou (state=%d), nova tentativa em %lu ms", mqtt.state(),
        (unsigned long)config::INTERVALO_RECONEXAO_MS);
    return;
  }
  LOG("MQTT: conectado como %s", idCliente);

  mqtt.publish(topicoStatus, "ONLINE", true);
  // serial antes do estado: os retidos chegam nessa ordem, então o serial já
  // está certo quando o START (retido) faz o jogo desenhar a rodada
  mqtt.subscribe("jogo/serial");
  mqtt.subscribe("jogo/estado");
  mqtt.subscribe("jogo/modulo/ativo");
  mqtt.subscribe("jogo/tempo");
  mqtt.subscribe("jogo/erros");
  mqtt.subscribe("jogo/acertos");
  mqtt.subscribe("jogo/total");
  mqtt.subscribe(assinaturaDica);
}

}  // namespace

namespace rede {

void iniciar() {
  const int id = config::MODULO_ID;
  snprintf(topicoStatus,        sizeof(topicoStatus),        "jogo/modulo/%d/status", id);
  snprintf(topicoEvento,        sizeof(topicoEvento),        "jogo/modulo/%d/evento", id);
  snprintf(topicoDicaAleatoria, sizeof(topicoDicaAleatoria), "jogo/modulo/%d/dica", id);
  snprintf(prefixoDica,         sizeof(prefixoDica),         "jogo/modulo/%d/dica/", id);
  snprintf(assinaturaDica,      sizeof(assinaturaDica),      "jogo/modulo/%d/dica/+", id);
  snprintf(idCliente,           sizeof(idCliente),           "Modulo_%d", id);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(config::WIFI_SSID, config::WIFI_SENHA);
  LOG("Wi-Fi: conectando em %s...", config::WIFI_SSID);

  mqtt.setServer(config::MQTT_BROKER, config::MQTT_PORTA);
  mqtt.setCallback(aoReceber);
  mqtt.setSocketTimeout(2);  // limita quanto o connect() pode travar o loop

  ultimaTentativaMs = millis() - config::INTERVALO_RECONEXAO_MS;  // tenta já
}

void atualizar(uint32_t agora) {
  const bool wifiAgora = WiFi.status() == WL_CONNECTED;
  if (wifiAgora != wifiConectado) {
    wifiConectado = wifiAgora;
    if (wifiAgora) LOG("Wi-Fi: conectado, IP %s", WiFi.localIP().toString().c_str());
    else           LOG("Wi-Fi: desconectado");
  }
  if (!wifiAgora) return;  // o Wi-Fi reconecta sozinho

  if (mqtt.connected()) {
    mqtt.loop();
    return;
  }
  if (agora - ultimaTentativaMs < config::INTERVALO_RECONEXAO_MS) return;
  ultimaTentativaMs = agora;
  conectarMqtt();
}

bool          conectado()     { return mqtt.connected(); }
EstadoPartida estadoPartida() { return estado; }
bool          minhaVez()      { return vez; }
const char*   serial()        { return serialBomba; }
uint16_t      tempoCentral()  { return tempo; }
uint8_t       moduloAtivo()   { return ativo; }
uint8_t       errosBomba()    { return erros; }
uint8_t       acertosBomba()  { return acertos; }
uint8_t       totalModulos()  { return total; }

bool novaDica(uint8_t& origem, const char*& conteudo) {
  if (!temDica) return false;
  temDica  = false;
  origem   = origemDica;
  conteudo = dica;
  return true;
}

void publicarResolvido() {
  if (!partidaNaMinhaVez() || resolvido) {
    LOG("MQTT: SOLVED nao enviado (conectado=%d vez=%d resolvido=%d)",
        mqtt.connected(), vez, resolvido);
    return;
  }
  resolvido = true;
  const bool ok = mqtt.publish(topicoEvento, "SOLVED");
  LOG("MQTT -> %s: SOLVED%s", topicoEvento, ok ? "" : " (FALHOU)");
}

void publicarErro() {
  if (!partidaNaMinhaVez() || resolvido) {
    LOG("MQTT: ERROR nao enviado (conectado=%d vez=%d resolvido=%d)",
        mqtt.connected(), vez, resolvido);
    return;
  }
  const bool ok = mqtt.publish(topicoEvento, "ERROR");
  LOG("MQTT -> %s: ERROR%s", topicoEvento, ok ? "" : " (FALHOU)");
}

bool enviarDica(uint8_t destino, const char* conteudo) {
  if (!mqtt.connected() || estado != EstadoPartida::RODANDO) return false;
  char topico[36];
  snprintf(topico, sizeof(topico), "jogo/modulo/%d/dica/%d", destino, config::MODULO_ID);
  const bool ok = mqtt.publish(topico, conteudo);
  LOG("MQTT -> %s: %s%s", topico, conteudo, ok ? "" : " (FALHOU)");
  return ok;
}

bool enviarDicaAleatoria(const char* conteudo) {
  if (!mqtt.connected() || estado != EstadoPartida::RODANDO) return false;
  const bool ok = mqtt.publish(topicoDicaAleatoria, conteudo);
  LOG("MQTT -> %s: %s%s", topicoDicaAleatoria, conteudo, ok ? "" : " (FALHOU)");
  return ok;
}

}  // namespace rede
