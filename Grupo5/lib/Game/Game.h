#pragma once
#include <TFT_eSPI.h>
#include <vector>

#include "Config.h"

/* Representa um par ordenado de coordenadas no plano */
struct Point
{
    float x;
    float y;
};

struct Line
{
    Point start;
    Point end;    
};

/* Representa um alvo inimigo/aliado. */
class Target
{    
public:
    Point position;
    float radius;
    bool enemy;
    bool active;

    // Construtores e destrutor
    Target(Point position, float radius, bool enemy, bool active);    
    // ~Target();

    // Métodos
    void draw(TFT_eSPI& display, bool revealFaction = true) const;

    // Getters e Setters

};

class Projectile
{    
public:
    Point prev_position;
    Point position;
    Point velocity;
    float radius;
    bool active;
    
    // Construtores e destrutor
    Projectile();
    Projectile(Point prev_posivion, Point position, Point velocity, float radius, bool active);

    // Métodos
    void launch(Point origin, float direction_x, float direction_y);
    void update(float dt);
    void draw(TFT_eSPI& display) const;

    // Getters e Setters
    bool isActive();

};

/* ============ FUNCOES ============ */

// bool insideCircle(Point pos, int center, int radius);

/* Gera uma lista de alvos aleatórios dentro de um circulo */
std::vector<Target> generateRandomTargets(Point center, int target_radius, int radar_radius, int quant, float min_radius);

/* Converte os valores brutos lidos do Joystick para valores normalizados
 * entre -1.0 e 1.0. */
float normalizeJoystickAxes(int raw_value, int center, bool invert=false, float deadzone=DEADZONE);

/* Desenha a borda retangular que delimita a área total
 * do jogo. */
void drawGameArea(TFT_eSPI& display);

/* Desenha a estrutura do radar. */
void drawRadar(TFT_eSPI& display);

/* Desenha o efeito de varredura que passa sobre o radar. */
Line drawRadarSweep(TFT_eSPI& display);

/* Verifica se um segmento de reta cruza um alvo. */
bool hitsTarget(Target target, Point start_point, Point end_point);

/* Função genérica que verifica se um segmento de reta passa por um círculo. */
bool intercept(Line reta, Point center, float radius);

bool hits(Point center, float radius, Projectile projectile);

void draw_game_over(TFT_eSPI& display);

void draw_hint(std::vector<Target>& targets, int n, TFT_eSPI& display);

