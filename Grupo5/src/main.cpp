#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_system.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <cmath>

#include "Config.h"
#include "Game.h"

#define RESTART_BUTTON_PIN 35 // Botao integrado do TTGO T-Display classico
#define HINT_BUTTON_PIN 0     // Segundo botao integrado (BOOT)
#define FIRE_BUTTON_PIN 13    // Botao externo de disparo, ligado entre GPIO13 e GND
constexpr unsigned long TEMPO_DICA_MS = 20000;

namespace {
enum GameState { LOBBY, RUNNING, WON, LOST };
GameState state = GAME_MODE_MQTT ? LOBBY : RUNNING;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
TFT_eSPI display;
Projectile projectile;
std::vector<Target> targets;
Line radarLine;
char matchSerial[8] = "-----";
int secondsLeft = 0;
bool receivedTime = false;
int activeModule = 0;
bool targetMapSent = false;
char sentHint[64] = "";
char receivedHint[64] = "";
int receivedHintOrigin = 0;
unsigned long receivedHintAt = 0;
bool receivedHintVisible = false;
bool receivedHintNeedsDraw = false;
bool solvedSent = false;
bool myTurn = !GAME_MODE_MQTT;
bool globalGameRunning = false;
bool waitingScreenNeedsDraw = false;
unsigned long lastMqttAttempt = 0;
unsigned long lastFrame = 0;
unsigned long restartDebounceAt = 0;
int restartButtonStable = HIGH;
int restartButtonLastReading = HIGH;
unsigned long hintDebounceAt = 0;
int hintButtonStable = HIGH;
int hintButtonLastReading = HIGH;

void drawAim(TFT_eSPI& screen, float joyX, float joyY) {
    const float magnitude = sqrtf(joyX * joyX + joyY * joyY);
    if (magnitude < 0.05f) return;

    const float directionX = joyX / magnitude;
    const float directionY = joyY / magnitude;
    constexpr float AIM_LENGTH = 14.0f;
    const int endX = CENTER_GAME_AREA_X + (int)lroundf(directionX * AIM_LENGTH);
    const int endY = CENTER_GAME_AREA_Y - (int)lroundf(directionY * AIM_LENGTH);
    screen.drawLine(CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y, endX, endY, TFT_YELLOW);
    screen.fillCircle(endX, endY, 2, TFT_YELLOW);
}

void buildG5HintString() {
    strcpy(sentHint, "R1");
    for (size_t i = 0; i < targets.size(); ++i) {
        const int xPercent = constrain((int)lroundf(
            (targets[i].position.x - (CENTER_GAME_AREA_X - RADAR_RADIUS)) * 99.0f /
            (2.0f * RADAR_RADIUS)), 0, 99);
        const int yPercent = constrain((int)lroundf(
            (targets[i].position.y - (CENTER_GAME_AREA_Y - RADAR_RADIUS)) * 99.0f /
            (2.0f * RADAR_RADIUS)), 0, 99);
        char item[12];
        snprintf(item, sizeof(item), "|%u%c%02d%02d", (unsigned)i,
                 targets[i].enemy ? 'E' : 'A', xPercent, yPercent);
        if (strlen(sentHint) + strlen(item) >= sizeof(sentHint)) {
            sentHint[0] = '\0';
            return;
        }
        strcat(sentHint, item);
    }
}

void newTargets() {
    targets = generateRandomTargets({CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y}, TARGET_RADIUS, RADAR_RADIUS, 6, 12);
    projectile.active = false;
    targetMapSent = false;
    solvedSent = false;
    buildG5HintString();
}

bool publishTargetMap() {
#if GAME_MODE_MQTT
    if (!mqtt.connected() || state != RUNNING || !myTurn) {
        Serial.println("Dica nao enviada: MQTT desconectado, jogo parado ou fora da vez.");
        return false;
    }
    if (sentHint[0] == '\0') return false;
    targetMapSent = mqtt.publish(RADAR_DICA_TOPIC, sentHint, false);
    Serial.printf("Dica enviada para %s: %s (%s)\n", RADAR_DICA_TOPIC,
                  sentHint, targetMapSent ? "OK" : "falhou");
    return targetMapSent;
#else
    return false;
#endif
}

void handleHintButton() {
    const int reading = digitalRead(HINT_BUTTON_PIN);
    if (reading != hintButtonLastReading) hintDebounceAt = millis();

    if (millis() - hintDebounceAt >= 40 && reading != hintButtonStable) {
        hintButtonStable = reading;
        if (hintButtonStable == LOW && GAME_MODE_MQTT) {
            if (state != RUNNING) {
                Serial.println("Dica nao enviada: partida nao esta em andamento.");
            } else if (!myTurn) {
                Serial.println("Dica nao enviada: ainda nao e a vez do G" MODULO_ID ".");
            } else {
                publishTargetMap();
            }
        }
    }
    hintButtonLastReading = reading;
}

void handleRestartButton() {
    const int reading = digitalRead(RESTART_BUTTON_PIN);
    if (reading != restartButtonLastReading) restartDebounceAt = millis();

    if (millis() - restartDebounceAt >= 40 && reading != restartButtonStable) {
        restartButtonStable = reading;
        if (restartButtonStable == LOW) {
            if (!GAME_MODE_MQTT) {
                newTargets();
                state = RUNNING;
                myTurn = true;
            } else if (globalGameRunning && myTurn && state == LOST) {
                // Reinicia apenas o desafio local; RESET global pertence a central.
                newTargets();
                state = RUNNING;
            }
        }
    }
    restartButtonLastReading = reading;
}

void publishEvent(const char* event) {
#if GAME_MODE_MQTT
    if (mqtt.connected() && state == RUNNING && myTurn) {
        const bool published = mqtt.publish("jogo/modulo/" MODULO_ID "/evento", event);
        Serial.printf("Evento %s em jogo/modulo/%s/evento: %s\n", event,
                      MODULO_ID, published ? "publicado" : "falhou");
    }
#endif
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
    char message[96];
    const unsigned int n = min(length, (unsigned int)sizeof(message) - 1);
    memcpy(message, payload, n);
    message[n] = '\0';

    if (strcmp(topic, "jogo/estado") == 0) {
        if (strcmp(message, "START") == 0) {
            if (state != RUNNING) newTargets();
            state = RUNNING;
            globalGameRunning = true;
            myTurn = !GAME_MODE_MQTT || activeModule == atoi(MODULO_ID);
            waitingScreenNeedsDraw = GAME_MODE_MQTT && !myTurn;
        } else if (strcmp(message, "RESET") == 0) {
            state = LOBBY;
            globalGameRunning = false;
            myTurn = false;
            waitingScreenNeedsDraw = false;
            receivedHint[0] = '\0';
            receivedHintVisible = false;
            secondsLeft = 0;
            receivedTime = false;
            newTargets();
        } else if (strcmp(message, "VICTORY") == 0) {
            state = WON;
            globalGameRunning = false;
            receivedHintVisible = false;
        } else if (strcmp(message, "DEFEAT") == 0) {
            state = LOST;
            globalGameRunning = false;
            receivedHintVisible = false;
        }
    } else if (strcmp(topic, "jogo/modulo/ativo") == 0) {
        activeModule = atoi(message);
        myTurn = (state == RUNNING && activeModule == atoi(MODULO_ID));
        waitingScreenNeedsDraw = GAME_MODE_MQTT && state == RUNNING && !myTurn;
    } else if (strcmp(topic, "jogo/serial") == 0) {
        strncpy(matchSerial, message, sizeof(matchSerial) - 1);
        matchSerial[sizeof(matchSerial) - 1] = '\0';
    } else if (strcmp(topic, "jogo/tempo") == 0) {
        secondsLeft = atoi(message);
        receivedTime = true;
    } else {
        char dicaPrefix[48];
        snprintf(dicaPrefix, sizeof(dicaPrefix), "jogo/modulo/%s/dica/", MODULO_ID);
        const size_t prefixLength = strlen(dicaPrefix);
        if (strncmp(topic, dicaPrefix, prefixLength) == 0) {
            char* end = nullptr;
            const long origin = strtol(topic + prefixLength, &end, 10);
            if (end != topic + prefixLength && *end == '\0' && origin >= 2 && origin <= 11) {
                strncpy(receivedHint, message, sizeof(receivedHint) - 1);
                receivedHint[sizeof(receivedHint) - 1] = '\0';
                receivedHintOrigin = (int)origin;
                receivedHintAt = millis();
                receivedHintVisible = true;
                receivedHintNeedsDraw = true;
                Serial.printf("Dica recebida do G%d: %s\n", receivedHintOrigin, receivedHint);
            }
        }
    }
}

void connectMqtt() {
#if GAME_MODE_MQTT
    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("Conectando ao Wi-Fi: %s\n", WIFI_SSID);
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        const unsigned long start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) delay(100);
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("Wi-Fi falhou (status=%d); nova tentativa em breve.\n", WiFi.status());
        return;
    }
    char clientId[24];
    snprintf(clientId, sizeof(clientId), "Radar_%s", MODULO_ID);
    char statusTopic[48];
    snprintf(statusTopic, sizeof(statusTopic), "jogo/modulo/%s/status", MODULO_ID);
    Serial.printf("Conectando ao MQTT %s:%d...\n", MQTT_BROKER, MQTT_PORT);
    if (mqtt.connect(clientId, statusTopic, 0, true, "OFFLINE")) {
        const bool statusPublished = mqtt.publish(statusTopic, "ONLINE", true);
        Serial.printf("MQTT conectado; publicacao de ONLINE em %s: %s (retain).\n",
                      statusTopic, statusPublished ? "OK" : "falhou");
        mqtt.subscribe("jogo/estado");
        mqtt.subscribe("jogo/serial");
        mqtt.subscribe("jogo/modulo/ativo");
        mqtt.subscribe("jogo/tempo");
        char hintTopic[48];
        snprintf(hintTopic, sizeof(hintTopic), "jogo/modulo/%s/dica/+", MODULO_ID);
        mqtt.subscribe(hintTopic);
    } else {
        Serial.printf("MQTT falhou (state=%d); nova tentativa em breve.\n", mqtt.state());
    }
#endif
}

void drawLobby() {
    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_YELLOW, TFT_BLACK);
    display.drawCentreString("RADAR BALISTICO", 90, 28, 2);
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    display.drawCentreString("Aguardando central", 90, 65, 2);
    display.drawCentreString("G" MODULO_ID, 220, 5, 2);
}

void drawEnd(bool won) {
    const uint16_t background = won ? TFT_DARKGREEN : TFT_MAROON;
    display.fillScreen(background);
    display.setTextColor(TFT_WHITE, background);
    display.drawCentreString(won ? "VITORIA!" : "DERROTA!", 120, 20, 4);
    display.drawCentreString(won ? "Todos os inimigos abatidos" : "Voce atingiu um aliado", 120, 62, 2);
    display.setTextColor(TFT_YELLOW, background);
    if (won) {
        if (GAME_MODE_MQTT) display.drawCentreString("Partida concluida", 120, 104, 2);
        else {
            display.drawCentreString("Aperte GPIO35", 120, 96, 2);
            display.drawCentreString("para reiniciar", 120, 116, 2);
        }
    } else if (!GAME_MODE_MQTT || (globalGameRunning && myTurn)) {
        display.drawCentreString("Aperte o botao GPIO35", 120, 96, 2);
        display.drawCentreString("para reiniciar", 120, 116, 2);
    } else {
        display.drawCentreString("Aguardando RESET central", 120, 106, 2);
    }
}

void draw_dica_g5(const char* hintPayload) {
    constexpr int HINT_RADAR_CX = 90;
    constexpr int HINT_RADAR_CY = 67;
    constexpr int HINT_RADAR_R = 60;

    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_YELLOW, TFT_BLACK);
    display.drawCentreString("DICA DO RADAR G5", 120, 3, 2);
    display.drawCircle(HINT_RADAR_CX, HINT_RADAR_CY, HINT_RADAR_R, TFT_WHITE);
    display.drawLine(HINT_RADAR_CX - HINT_RADAR_R, HINT_RADAR_CY,
                     HINT_RADAR_CX + HINT_RADAR_R, HINT_RADAR_CY, TFT_DARKGREY);
    display.drawLine(HINT_RADAR_CX, HINT_RADAR_CY - HINT_RADAR_R,
                     HINT_RADAR_CX, HINT_RADAR_CY + HINT_RADAR_R, TFT_DARKGREY);
    display.fillCircle(HINT_RADAR_CX, HINT_RADAR_CY, 3, TFT_CYAN);

    char payload[64];
    strncpy(payload, hintPayload, sizeof(payload) - 1);
    payload[sizeof(payload) - 1] = '\0';
    char* save = nullptr;
    char* token = strtok_r(payload, "|", &save);
    if (token == nullptr || strcmp(token, "R1") != 0) {
        display.setTextColor(TFT_RED, TFT_BLACK);
        display.drawCentreString("DICA G5 INDISPONIVEL", 120, 60, 2);
        return;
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
            display.drawCircle(x, y, TARGET_RADIUS, TFT_RED);
            display.drawPixel(x, y, TFT_RED);
        } else {
            display.fillCircle(x, y, TARGET_RADIUS, TFT_CYAN);
        }
    }

    display.setTextColor(TFT_DARKGREY, TFT_BLACK);
    display.drawString("INIMIGO", 8, 126, 1);
    display.drawCircle(4, 130, 3, TFT_RED);
    display.setTextColor(TFT_CYAN, TFT_BLACK);
    display.drawString("ALIADO", 175, 126, 1);
    display.fillCircle(170, 130, 3, TFT_CYAN);
}

void drawIncomingHint() {
    if (receivedHintOrigin == 5 && strncmp(receivedHint, "R1|", 3) == 0) {
        draw_dica_g5(receivedHint);
        return;
    }

    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_YELLOW, TFT_BLACK);
    char title[24];
    snprintf(title, sizeof(title), "DICA DO GRUPO %d", receivedHintOrigin);
    display.drawCentreString(title, 120, 10, 2);

    // Outros grupos mantem seus payloads como texto ate fornecerem um renderer proprio.
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    constexpr size_t CHARS_PER_LINE = 38;
    for (size_t offset = 0, row = 0; offset < strlen(receivedHint); offset += CHARS_PER_LINE, ++row) {
        char line[CHARS_PER_LINE + 1];
        const size_t count = min(CHARS_PER_LINE, strlen(receivedHint) - offset);
        memcpy(line, receivedHint + offset, count);
        line[count] = '\0';
        display.drawString(line, 4, 55 + row * 14, 1);
    }
    display.setTextColor(TFT_DARKGREY, TFT_BLACK);
    display.drawCentreString("Dica visivel por 20 segundos", 120, 119, 1);
}

void drawWaitingTurn() {
    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_YELLOW, TFT_BLACK);
    display.drawCentreString("PARTIDA INICIADA", 120, 32, 2);
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    display.drawCentreString("Aguardando vez do G5", 120, 65, 2);
    display.drawCentreString("Central controla o turno", 120, 94, 2);
}

void updateGame(float dt) {
    if (GAME_MODE_MQTT && !myTurn) return;
    const float x = normalizeJoystickAxes(analogRead(JOY_X), CENTER_X, true);
    const float y = normalizeJoystickAxes(analogRead(JOY_Y), CENTER_Y);
    static bool wasPressed = false;
    const bool pressed = digitalRead(FIRE_BUTTON_PIN) == LOW;
    if (pressed && !wasPressed && !projectile.isActive()) {
        projectile.launch({(float)CENTER_GAME_AREA_X, (float)CENTER_GAME_AREA_Y}, x, y);
    }
    wasPressed = pressed;
    projectile.update(dt);

    display.fillScreen(TFT_BLACK);
    drawGameArea(display);
    drawRadar(display);
    radarLine = drawRadarSweep(display);
    drawAim(display, x, y);
    for (size_t i = 0; i < targets.size(); ++i) {
        Target& target = targets[i];
        if (!target.active) continue;
        if (intercept(radarLine, target.position, target.radius)) {
#if GAME_MODE_MQTT
            target.draw(display, false);
#else
            if (target.enemy) {
                display.drawCircle((int)target.position.x, (int)target.position.y,
                                   (int)target.radius, TFT_RED);
                display.drawPixel((int)target.position.x, (int)target.position.y, TFT_RED);
            } else {
                display.fillCircle((int)target.position.x, (int)target.position.y,
                                   (int)target.radius, TFT_GREEN);
            }
#endif
        }
        if (projectile.active && hits(target.position, target.radius+2, projectile)) {
            projectile.active = false;
            target.active = false;
            if (!target.enemy) {
#if GAME_MODE_MQTT
                publishEvent("ERROR");
                state = LOST;
#else
                state = LOST;
#endif
            }
        }
    }
    if (hits({CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y}, RADAR_RADIUS, projectile)) projectile.active = false;
    projectile.draw(display);

    bool anyEnemy = false;
    for (const Target& target : targets) if (target.active && target.enemy) anyEnemy = true;
    if (!anyEnemy && !solvedSent) {
        solvedSent = true;
#if GAME_MODE_MQTT
        publishEvent("SOLVED");
#endif
        state = WON;
    }
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    if (GAME_MODE_MQTT) {
        char timeText[8];
        display.setTextColor(TFT_CYAN, TFT_BLACK);
        display.drawCentreString("TEMPO", MAX_GAME_AREA + 33, 5, 2);
        if (!receivedTime) strcpy(timeText, "--:--");
        else {
            const int remaining = secondsLeft > 0 ? secondsLeft : 0;
            snprintf(timeText, sizeof(timeText), "%02d:%02d", remaining / 60, remaining % 60);
            display.setTextColor(remaining <= 30 ? TFT_RED : TFT_WHITE, TFT_BLACK);
        }
        display.drawCentreString(timeText, MAX_GAME_AREA + 33, 26, 2);
    }
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    if (GAME_MODE_MQTT) {
        display.drawString(myTurn ? (targetMapSent ? "Dica enviada" : "A: enviar dica") : "Aguardando vez", 4, 115, 1);
    } else display.drawString("Offline: inimigos em circulo", 4, 115, 1);
}
}

void setup() {
    Serial.begin(115200);
    pinMode(JOY_X, INPUT);
    pinMode(JOY_Y, INPUT);
    pinMode(JOY_B, INPUT_PULLUP);
    pinMode(FIRE_BUTTON_PIN, INPUT_PULLUP);
    pinMode(RESTART_BUTTON_PIN, INPUT); // GPIO35 tem pull-up na placa TTGO
    pinMode(HINT_BUTTON_PIN, INPUT_PULLUP);
    display.init();
    display.setRotation(1);
    randomSeed(esp_random());
    newTargets();
#if GAME_MODE_MQTT
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setCallback(mqttCallback);
    drawLobby();
#endif
}

void loop() {
    handleRestartButton();
#if GAME_MODE_MQTT
    if (!mqtt.connected() && millis() - lastMqttAttempt > 3000) {
        lastMqttAttempt = millis();
        connectMqtt();
    }
    mqtt.loop();
    handleHintButton();
    if (receivedHintVisible && millis() - receivedHintAt >= TEMPO_DICA_MS) {
        receivedHintVisible = false;
        receivedHintNeedsDraw = false;
        if (!myTurn) waitingScreenNeedsDraw = true;
    }
#endif
    const unsigned long now = millis();
    const float dt = (now - lastFrame) / 1000.0f;
    lastFrame = now;
    static GameState renderedState = (GameState)-1;
    if (state == RUNNING) {
        if (GAME_MODE_MQTT && receivedHintVisible) {
            if (receivedHintNeedsDraw) {
                drawIncomingHint();
                receivedHintNeedsDraw = false;
            }
        } else if (GAME_MODE_MQTT && !myTurn) {
            if (waitingScreenNeedsDraw) drawWaitingTurn();
            waitingScreenNeedsDraw = false;
        } else {
            waitingScreenNeedsDraw = false;
            updateGame(dt);
        }
    }
    // updateGame pode encerrar a rodada neste mesmo ciclo; desenha a tela final
    // depois da atualizacao para nao perder a transicao.
    if (state != RUNNING && state != renderedState) {
        if (state == LOBBY) drawLobby();
        else drawEnd(state == WON);
    }
    renderedState = state;
    delay(30);
}
