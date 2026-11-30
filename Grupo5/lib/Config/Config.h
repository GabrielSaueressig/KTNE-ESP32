#pragma once

// MQTT & WiFi
#define MODULO_ID "5"

// Publicação da dica para a central. Troque o tópico se o Grupo 1 combinar outro.
#define RADAR_DICA_TOPIC "jogo/modulo/5/dica"

// 0: partida local iniciada ao ligar; 1: partida controlada pela central MQTT.
#define GAME_MODE_MQTT 1

// Preencha estes valores para o modo MQTT (na mesma rede da central).
constexpr char WIFI_SSID[]     = "iot2022";
constexpr char WIFI_PASSWORD[] = "S3nhab0@";
constexpr char MQTT_BROKER[]   = "192.168.2.100";
constexpr int   MQTT_PORT     = 1883;

// Display - TTGO T-Display clássico, em orientação horizontal
#define SCREEN_WIDTH 240
#define SCREEN_HEIGHT 135

#define MAX_GAME_AREA SCREEN_WIDTH*3/4
#define CENTER_GAME_AREA_X (MAX_GAME_AREA/2)
#define CENTER_GAME_AREA_Y (SCREEN_HEIGHT/2)

// Radar
#define RADAR_RADIUS 60
#define CENTER_RADIUS 5

// Joystick
#define JOY_Y 33
#define JOY_X 32
#define JOY_B 25

#define DEADZONE 100
#define CENTER_X 2048
#define CENTER_Y 2048

// Alvo
#define TARGET_RADIUS 4

// Projétil
#define PROJECTILE_RADIUS 2
#define PROJECTILE_SPEED 60.0f

#define WIND_X 0
#define WIND_Y 0
