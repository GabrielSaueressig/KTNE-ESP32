#include <WiFi.h>
#include <PubSubClient.h>
#include <TFT_eSPI.h>
#include <SPI.h>

// Defina o numero do seu grupo aqui (2 a 11)
#define MODULO_ID "2"
#define MODULO_NUM 2

#define TFT_BL_PIN 4
#define MAX_ERROS 3
constexpr unsigned long TEMPO_DICA_MS = 20000;

constexpr const char* WIFI_SSID     = "iot2022";
constexpr const char* WIFI_PASSWORD = "S3nhab0@";
constexpr const char* MQTT_BROKER   = "192.168.2.100";
constexpr int         MQTT_PORT     = 1883;

WiFiClient espClient;
PubSubClient client(espClient);
TFT_eSPI tft = TFT_eSPI();

enum EstadoJogo { LOBBY, RUNNING, VICTORY, DEFEAT };
EstadoJogo estadoJogo = LOBBY;

// Variaveis de estado sincronizadas pela rede
char serialBomba[8]    = "-----";
char listaModulos[64]  = "NENHUM MODULO ONLINE";
int  tempoRestante     = 300;
int  erros             = 0;
int  acertos           = 0;
int  totalModulos      = 0;
int  moduloAtivo       = 0;

bool minhaVez          = false;
bool jaResolvido       = false;
bool entrouNaMinhaVez  = false;

// Variaveis para deteccao de dicas recebidas
bool temDicaNova          = false;
bool temDicaAtiva         = false;
unsigned long inicioDicaMs = 0;
int  grupoOrigemDica      = 0;
char conteudoDica[64]     = "";

// Flags para redesenhar o display no loop()
bool precisaDesenharTela   = false;
bool precisaAtualizarDados = false;

void updateLobbyModules() {
  if (estadoJogo != LOBBY) return;

  tft.fillRect(0, 95, 240, 35, TFT_BLACK);

  if (strcmp(listaModulos, "NENHUM MODULO ONLINE") == 0) {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawCentreString(listaModulos, 120, 102, 2);
    return;
  }

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  uint8_t fonte = (tft.textWidth(listaModulos, 2) > 234) ? 1 : 2;
  int y = (fonte == 1) ? 106 : 102;
  tft.drawCentreString(listaModulos, 120, y, fonte);
}

void drawLobby() {
  tft.fillScreen(TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawCentreString("Bomba", 120, 10, 4);

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawRightString("G" MODULO_ID, 232, 6, 2);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawCentreString("AGUARDANDO INICIO", 120, 45, 2);

  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawCentreString("SN: -----", 120, 70, 2);

  updateLobbyModules();
}

void drawRunning() {
  tft.fillScreen(TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("ERROS:", 10, 108, 2);
}

void updateRunningData() {
  tft.fillRect(10, 4, 115, 20, TFT_BLACK);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setCursor(10, 6, 2);
  tft.printf("SN: %s", serialBomba);

  char bufAtivo[16];
  if (moduloAtivo > 0) {
    snprintf(bufAtivo, sizeof(bufAtivo), "ATUAL: G%d", moduloAtivo);
  } else {
    snprintf(bufAtivo, sizeof(bufAtivo), "ATUAL: --");
  }
  tft.fillRect(130, 4, 105, 20, TFT_BLACK);
  tft.setTextColor(TFT_ORANGE, TFT_BLACK);
  tft.drawRightString(bufAtivo, 230, 6, 2);

  int tempo = (tempoRestante < 0) ? 0 : tempoRestante;
  int min = tempo / 60;
  int seg = tempo % 60;

  char bufTempo[10];
  snprintf(bufTempo, sizeof(bufTempo), "%02d:%02d", min, seg);
  tft.setTextColor(tempo <= 60 ? TFT_RED : TFT_WHITE, TFT_BLACK);
  tft.drawCentreString(bufTempo, 120, 30, 7);

  tft.fillRect(65, 106, 90, 20, TFT_BLACK);
  tft.setCursor(65, 108, 2);
  for (int i = 0; i < MAX_ERROS; i++) {
    if (i < erros) {
      tft.setTextColor(TFT_RED, TFT_BLACK);
      tft.print("X ");
    } else {
      tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
      tft.print("_ ");
    }
  }

  char bufProg[16];
  snprintf(bufProg, sizeof(bufProg), "%d/%d", acertos, totalModulos);
  tft.fillRect(160, 106, 75, 20, TFT_BLACK);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawRightString(bufProg, 230, 108, 2);
}

void drawFinish(bool vitoria) {
  if (vitoria) {
    tft.fillScreen(TFT_DARKGREEN);
    tft.setTextColor(TFT_WHITE, TFT_DARKGREEN);
    tft.drawCentreString("DESARMADA!", 120, 20, 4);
    tft.drawCentreString("VITORIA GERAL", 120, 60, 4);
    tft.setTextColor(TFT_LIGHTGREY, TFT_DARKGREEN);
    tft.drawCentreString("Aguardando Reset", 120, 105, 2);
  } else {
    tft.fillScreen(TFT_RED);
    tft.setTextColor(TFT_WHITE, TFT_RED);
    tft.drawCentreString("BOOM!", 120, 15, 6);
    tft.drawCentreString("BOMBA DETONADA", 120, 70, 4);
    tft.setTextColor(TFT_BLACK, TFT_RED);
    tft.drawCentreString("Aguardando Reset", 120, 110, 2);
  }
}

void drawDica() {
  switch (grupoOrigemDica) {
    case 2: {
      // Dica do Teclado/Senha Quimica (Grupo 2): "Soma digitos: <N>",
      // soma dos 4 digitos da senha (ajuda a conferir o palpite sem revelar digitos)
      tft.fillScreen(TFT_BLACK);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.drawCentreString("DICA DO TECLADO G2", 120, 3, 2);
      tft.drawFastHLine(10, 22, 220, TFT_DARKGREY);

      unsigned somaG2 = 0;
      if (sscanf(conteudoDica, "Soma digitos: %u", &somaG2) != 1) {
        // Formato inesperado: mostra o texto puro
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.drawCentreString(conteudoDica, 120, 60, 2);
        break;
      }

      tft.setTextColor(TFT_CYAN, TFT_BLACK);
      tft.drawCentreString("SOMA DOS DIGITOS DA SENHA:", 120, 30, 2);

      char numeroG2[8];
      snprintf(numeroG2, sizeof(numeroG2), "%u", somaG2);
      tft.setTextSize(2);
      tft.setTextColor(TFT_GREEN, TFT_BLACK);
      tft.drawCentreString(numeroG2, 120, 52, 4);
      tft.setTextSize(1);

      tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
      tft.drawCentreString("Avise quem esta jogando o TECLADO", 120, 115, 1);
      break;
    }

    case 5: {
      constexpr int HINT_RADAR_CX = 90;
      constexpr int HINT_RADAR_CY = 67;
      constexpr int HINT_RADAR_R = 60;
      constexpr int HINT_TARGET_RADIUS = 4;

      tft.fillScreen(TFT_BLACK);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.drawCentreString("DICA DO RADAR G5", 120, 3, 2);
      tft.drawCircle(HINT_RADAR_CX, HINT_RADAR_CY, HINT_RADAR_R, TFT_WHITE);
      tft.drawLine(HINT_RADAR_CX - HINT_RADAR_R, HINT_RADAR_CY,
                   HINT_RADAR_CX + HINT_RADAR_R, HINT_RADAR_CY, TFT_DARKGREY);
      tft.drawLine(HINT_RADAR_CX, HINT_RADAR_CY - HINT_RADAR_R,
                   HINT_RADAR_CX, HINT_RADAR_CY + HINT_RADAR_R, TFT_DARKGREY);
      tft.fillCircle(HINT_RADAR_CX, HINT_RADAR_CY, 3, TFT_CYAN);

      char payload[64];
      strncpy(payload, conteudoDica, sizeof(payload) - 1);
      payload[sizeof(payload) - 1] = '\0';
      char* save = nullptr;
      char* token = strtok_r(payload, "|", &save);
      if (token == nullptr || strcmp(token, "R1") != 0) {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.drawCentreString("DICA G5 INDISPONIVEL", 120, 60, 2);
        break;
      }

      while ((token = strtok_r(nullptr, "|", &save)) != nullptr) {
        if (strlen(token) != 6 || token[0] < '0' || token[0] > '9' ||
            (token[1] != 'E' && token[1] != 'A') ||
            token[2] < '0' || token[2] > '9' || token[3] < '0' || token[3] > '9' ||
            token[4] < '0' || token[4] > '9' || token[5] < '0' || token[5] > '9') continue;

        const int xPercent = (token[2] - '0') * 10 + token[3] - '0';
        const int yPercent = (token[4] - '0') * 10 + token[5] - '0';
        const int x = HINT_RADAR_CX - HINT_RADAR_R + (xPercent * 2 * HINT_RADAR_R) / 99;
        const int y = HINT_RADAR_CY - HINT_RADAR_R + (yPercent * 2 * HINT_RADAR_R) / 99;
        if (token[1] == 'E') {
          tft.drawCircle(x, y, HINT_TARGET_RADIUS, TFT_RED);
          tft.drawPixel(x, y, TFT_RED);
        } else {
          tft.fillCircle(x, y, HINT_TARGET_RADIUS, TFT_CYAN);
        }
      }

      tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
      tft.drawString("INIMIGO", 8, 126, 1);
      tft.drawCircle(4, 130, 3, TFT_RED);
      tft.setTextColor(TFT_CYAN, TFT_BLACK);
      tft.drawString("ALIADO", 175, 126, 1);
      tft.fillCircle(170, 130, 3, TFT_CYAN);
      break;
    }

    case 6: {
      // Estado das dicas do Labirinto (Grupo 6), mantido entre chamadas na mesma partida
      static char dicasG6[3][8];
      static int qtdDicasG6 = 0;
      static char serialDicasG6[8] = "";

      // Nova partida (serial diferente): descarta as dicas da partida anterior
      if (strcmp(serialBomba, serialDicasG6) != 0) {
        strncpy(serialDicasG6, serialBomba, sizeof(serialDicasG6) - 1);
        serialDicasG6[sizeof(serialDicasG6) - 1] = '\0';
        qtdDicasG6 = 0;
      }

      // Normaliza o texto: remove espacos e converte para maiusculo (ex.: " b4\n" -> "B4")
      char posG6[8];
      int n = 0;
      for (const char* p = conteudoDica; *p && n < (int)sizeof(posG6) - 1; p++) {
        if (!isspace((unsigned char)*p)) posG6[n++] = toupper((unsigned char)*p);
      }
      posG6[n] = '\0';

      // Verifica se a posicao ja foi recebida
      bool repetidaG6 = false;
      for (int i = 0; i < qtdDicasG6; i++) {
        if (strcmp(dicasG6[i], posG6) == 0) repetidaG6 = true;
      }

      // Guarda a nova posicao se for valida, inedita e ainda houver espaco (ate 3)
      if (n > 0 && !repetidaG6 && qtdDicasG6 < 3) {
        strcpy(dicasG6[qtdDicasG6++], posG6);
      }

      // Cabecalho com titulo e linha separadora
      tft.fillScreen(TFT_BLACK);
      tft.setTextDatum(MC_DATUM);
      tft.setTextSize(2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawString("LABIRINTO (G6)", 120, 12);
      tft.drawFastHLine(10, 26, 220, TFT_DARKGREY);

      if (qtdDicasG6 == 0) {
        tft.setTextSize(2);
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.drawString("Aguardando dica...", 120, 52);

        tft.setTextSize(1);
        tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        tft.drawString("Se aparecer a posicao de uma bomba,", 120, 84);
        tft.drawString("avise quem esta jogando o LABIRINTO", 120, 98);
        tft.drawString("para a bola NAO passar por ela.", 120, 112);
      } else {
        // Titulo no singular ou plural conforme a quantidade
        tft.setTextSize(2);
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.drawString(qtdDicasG6 == 1 ? "BOMBA EM:" : "BOMBAS EM:", 120, 40);

        // Monta uma linha com as posicoes separadas por dois espacos, sem estourar o buffer
        char linhaG6[32] = "";
        for (int i = 0; i < qtdDicasG6; i++) {
          if (i > 0) strncat(linhaG6, "  ", sizeof(linhaG6) - strlen(linhaG6) - 1);
          strncat(linhaG6, dicasG6[i], sizeof(linhaG6) - strlen(linhaG6) - 1);
        }

        // Reduz o tamanho da fonte conforme aumenta a quantidade, para caber na largura da tela
        tft.setTextSize(qtdDicasG6 == 1 ? 5 : (qtdDicasG6 == 2 ? 4 : 3));
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.drawString(linhaG6, 120, 74);

        // Instrucao para repassar a dica a quem joga o labirinto
        tft.setTextSize(1);
        tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        tft.drawString("Avise quem esta jogando o LABIRINTO:", 120, 108);
        tft.drawString("a bola NAO pode passar por ai!", 120, 122);
      }

      tft.setTextSize(1);
      tft.setTextDatum(TL_DATUM);
      break;
    }

    default: {
      tft.fillScreen(TFT_BLACK);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.drawCentreString("DICA RECEBIDA", 120, 10, 2);

      char origem[20];
      snprintf(origem, sizeof(origem), "De: Grupo %d", grupoOrigemDica);
      tft.setTextColor(TFT_CYAN, TFT_BLACK);
      tft.drawCentreString(origem, 120, 35, 2);

      tft.setTextColor(TFT_GREEN, TFT_BLACK);
      tft.drawCentreString(conteudoDica, 120, 75, 4);
      break;
    }
  }
}

void callbackMqtt(char* topic, byte* payload, unsigned int length) {
  char msg[64];
  unsigned int copyLen = length < (sizeof(msg) - 1) ? length : (sizeof(msg) - 1);
  memcpy(msg, payload, copyLen);
  msg[copyLen] = '\0';

  while (copyLen > 0 && (msg[copyLen - 1] == '\r' || msg[copyLen - 1] == '\n' || msg[copyLen - 1] == ' ')) {
    msg[--copyLen] = '\0';
  }

  // 1. Estados globais da partida
  if (strcmp(topic, "jogo/estado") == 0) {
    if (strcmp(msg, "START") == 0) {
      estadoJogo = RUNNING;
      jaResolvido = false;
      temDicaNova = false;
      temDicaAtiva = false;
      minhaVez = (moduloAtivo == MODULO_NUM);
      if (minhaVez) {
        entrouNaMinhaVez = true;
      } else {
        precisaDesenharTela = true;
      }
      // Resetar variaveis do desafio para nova partida
    } else if (strcmp(msg, "RESET") == 0) {
      estadoJogo = LOBBY;
      minhaVez = false;
      jaResolvido = false;
      temDicaNova = false;
      temDicaAtiva = false;
      entrouNaMinhaVez = false;
      erros = 0;
      acertos = 0;
      tempoRestante = 300;
      precisaDesenharTela = true;
    } else if (strcmp(msg, "VICTORY") == 0 || strcmp(msg, "DEFEAT") == 0) {
      estadoJogo = (strcmp(msg, "VICTORY") == 0) ? VICTORY : DEFEAT;
      minhaVez = false;
      temDicaNova = false;
      temDicaAtiva = false;
      entrouNaMinhaVez = false;
      precisaDesenharTela = true;
    }
  }

  // 2. Controle de turno (verifica se e a vez deste modulo)
  else if (strcmp(topic, "jogo/modulo/ativo") == 0) {
    moduloAtivo = atoi(msg);
    bool novaVez = (estadoJogo == RUNNING && moduloAtivo == MODULO_NUM);
    if (novaVez && !minhaVez) {
      entrouNaMinhaVez = true;
      temDicaAtiva = false;
    } else if (!novaVez && minhaVez && estadoJogo == RUNNING) {
      precisaDesenharTela = true;
    }
    minhaVez = novaVez;
    precisaAtualizarDados = true;
  }

  // 3. Serial, tempo, erros, acertos, total e modulos online
  else if (strcmp(topic, "jogo/serial") == 0) {
    strncpy(serialBomba, msg, sizeof(serialBomba) - 1);
    serialBomba[sizeof(serialBomba) - 1] = '\0';
    precisaAtualizarDados = true;
  } else if (strcmp(topic, "jogo/tempo") == 0) {
    tempoRestante = atoi(msg);
    precisaAtualizarDados = true;
  } else if (strcmp(topic, "jogo/erros") == 0) {
    erros = atoi(msg);
    precisaAtualizarDados = true;
  } else if (strcmp(topic, "jogo/acertos") == 0) {
    acertos = atoi(msg);
    precisaAtualizarDados = true;
  } else if (strcmp(topic, "jogo/total") == 0) {
    totalModulos = atoi(msg);
    precisaAtualizarDados = true;
  } else if (strcmp(topic, "jogo/modulos") == 0) {
    if (strcmp(msg, "0") == 0 || msg[0] == '\0') {
      strcpy(listaModulos, "NENHUM MODULO ONLINE");
    } else {
      strcpy(listaModulos, "ONLINE:");
      char copia[64];
      strncpy(copia, msg, sizeof(copia) - 1);
      copia[sizeof(copia) - 1] = '\0';
      char* tok = strtok(copia, " ");
      while (tok != nullptr) {
        char item[8];
        snprintf(item, sizeof(item), " G%s", tok);
        strncat(listaModulos, item, sizeof(listaModulos) - strlen(listaModulos) - 1);
        tok = strtok(nullptr, " ");
      }
    }
    precisaAtualizarDados = true;
  }

  // 4. Pistas recebidas (diretas ou roteadas pela Central)
  else {
    int idOrigem = 0;
    int pos = 0;
    if (sscanf(topic, "jogo/modulo/" MODULO_ID "/dica/%d%n", &idOrigem, &pos) == 1 && topic[pos] == '\0') {
      grupoOrigemDica = idOrigem;
      strncpy(conteudoDica, msg, sizeof(conteudoDica) - 1);
      conteudoDica[sizeof(conteudoDica) - 1] = '\0';
      temDicaNova = true;
      temDicaAtiva = true;
    }
  }
}

void reconectarMQTT() {
  while (!client.connected()) {
    if (client.connect("Modulo_" MODULO_ID,
                       "jogo/modulo/" MODULO_ID "/status",
                       0,
                       true,
                       "OFFLINE")) {
      client.publish("jogo/modulo/" MODULO_ID "/status", "ONLINE", true);

      client.subscribe("jogo/estado");
      client.subscribe("jogo/serial");
      client.subscribe("jogo/modulo/ativo");
      client.subscribe("jogo/tempo");
      client.subscribe("jogo/erros");
      client.subscribe("jogo/acertos");
      client.subscribe("jogo/total");
      client.subscribe("jogo/modulos");
      client.subscribe("jogo/modulo/" MODULO_ID "/dica/+");
    } else {
      delay(1000);
    }
  }
}

void registrarSucesso() {
  if (estadoJogo != RUNNING || !minhaVez || jaResolvido) return;
  jaResolvido = true;
  client.publish("jogo/modulo/" MODULO_ID "/evento", "SOLVED");
}

void registrarErro() {
  if (estadoJogo != RUNNING || !minhaVez || jaResolvido) return;
  client.publish("jogo/modulo/" MODULO_ID "/evento", "ERROR");
}

void enviarDicaDireta(int destino, const char* conteudo) {
  if (estadoJogo != RUNNING) return;
  char topico[36];
  snprintf(topico, sizeof(topico), "jogo/modulo/%d/dica/" MODULO_ID, destino);
  client.publish(topico, conteudo);
}

void enviarDicaAleatoria(const char* conteudo) {
  if (estadoJogo != RUNNING) return;
  client.publish("jogo/modulo/" MODULO_ID "/dica", conteudo);
}

void setup() {
  Serial.begin(115200);

  pinMode(TFT_BL_PIN, OUTPUT);
  digitalWrite(TFT_BL_PIN, HIGH);

  tft.init();
  tft.setRotation(1);
  drawLobby();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(250);

  client.setServer(MQTT_BROKER, MQTT_PORT);
  client.setCallback(callbackMqtt);
}

void loop() {
  if (!client.connected()) reconectarMQTT();
  client.loop();

  // Exibe a dica recebida na tela por 20 segundos
  if (temDicaNova) {
    temDicaNova = false;
    inicioDicaMs = millis();
    drawDica();
  }

  if (temDicaAtiva && (millis() - inicioDicaMs >= TEMPO_DICA_MS)) {
    temDicaAtiva = false;
    if (!minhaVez) {
      precisaDesenharTela = true;
    }
  }

  // Quando nao for a vez do modulo e nao houver dica ativa, mostra a tela compartilhada
  if (!minhaVez && !temDicaAtiva) {
    if (precisaDesenharTela) {
      precisaDesenharTela = false;
      precisaAtualizarDados = false;
      if (estadoJogo == LOBBY)        drawLobby();
      else if (estadoJogo == RUNNING) { drawRunning(); updateRunningData(); }
      else if (estadoJogo == VICTORY) drawFinish(true);
      else if (estadoJogo == DEFEAT)  drawFinish(false);
    } else if (precisaAtualizarDados) {
      precisaAtualizarDados = false;
      if (estadoJogo == LOBBY)        updateLobbyModules();
      else if (estadoJogo == RUNNING) updateRunningData();
    }
  }

  // Quando for a vez deste modulo, executa o desafio do grupo
  if (estadoJogo == RUNNING && minhaVez) {
    if (entrouNaMinhaVez) {
      entrouNaMinhaVez = false;
      // Limpe e desenhe a tela do seu desafio aqui!
    }

    // Exemplo:
    // if (jogadorAcertou()) registrarSucesso();
    // if (jogadorErrou())   registrarErro();
  }
}
