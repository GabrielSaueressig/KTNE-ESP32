#include "Game.h"
#include "Config.h"

#include <iostream>
#include <random>
#include <vector>

/* ============ TARGET ============ */

// Construtores
Target::Target(Point position, float radius, bool enemy, bool active)
{
    this->position = position;
    this->radius   = radius;
    this->enemy    = enemy;
    this->active   = active;
}

// Métodos
void Target::draw(TFT_eSPI& display, bool revealFaction) const
{
    if (!revealFaction)
    {
        // Online: contatos indistinguíveis até a tripulação receber a dica.
        display.drawCircle((int)position.x, (int)position.y, (int)radius, TFT_WHITE);
        display.drawPixel((int)position.x, (int)position.y, TFT_WHITE);
    }
    else if (this->enemy == false)
    {
        display.fillCircle(
            (int)position.x,
            (int)position.y,
            (int)radius,
            TFT_WHITE
        );
    }
    else 
    {
        display.drawCircle(
            (int)position.x,
            (int)position.y,
            (int)radius,
            TFT_WHITE
        );
    }
    
}

/* ========== PROJECTILE ========== */

// Construtores
Projectile::Projectile()
{
    this->prev_position = {0, 0};
    this->position      = {0, 0};
    this->velocity      = {0, 0};
    this->radius        = PROJECTILE_RADIUS;
    this->active        = false;
}

Projectile::Projectile(Point prev_position, Point position, Point velocity, float radius, bool active)
{
    this->prev_position = prev_position;
    this->position      = position;
    this->velocity      = velocity;
    this->radius        = radius;
    this->active        = active;
}

// Métodos
void Projectile::launch(Point origin, float direction_x, float direction_y)
{
    float lenght = sqrt(direction_x*direction_x + direction_y*direction_y);
    
    if (lenght < 0.01f) return; // Deadzone

    direction_x /= lenght;
    direction_y /= lenght;

    position      = origin;
    prev_position = origin;

    velocity.x =  (direction_x * PROJECTILE_SPEED);
    velocity.y =  (-direction_y * PROJECTILE_SPEED);

    active = true;
}

void Projectile::update(float dt)
{
    if (!active) return;

    prev_position = position;

    position.x += (velocity.x * dt) + WIND_X;
    position.y += (velocity.y * dt) + WIND_Y;

    if (position.x < -radius ||
        position.x > SCREEN_WIDTH + radius || 
        position.y < -radius ||
        position.y > SCREEN_HEIGHT + radius)
    {
        active = false;
    }
}

void Projectile::draw(TFT_eSPI& display) const
{
    if (!active) return;

    display.fillCircle(
        (int)position.x,
        (int)position.y,
        (int)radius,
        TFT_WHITE
    );
}

// Getters e Setters
bool Projectile::isActive()
{
    if (this->active)
    {
        return true;
    }

    return false;
}


/* ============ FUNCOES ============ */

std::vector<Target> generateRandomTargets(Point center, int target_radius, int radar_radius, int quant, float min_radius)
{
    std::vector<Target> targets;
    
    float max_raio_util = radar_radius - target_radius;
    if (min_radius > max_raio_util) {
        min_radius = max_raio_util; 
    }

    if (quant <= 0) return targets;

    // 1. Divide os 360 graus (2 * M_PI) igualmente pelo número de alvos
    float slice_angle = (2.0f * M_PI) / quant;

    for (int i = 0; i < quant; i++)
    {
        // 2. Define os limites da fatia atual
        float slice_min = i * slice_angle;
        float slice_max = (i + 1) * slice_angle;

        // 3. Sorteia um ângulo aleatório DENTRO dessa fatia específica
        float random_fraction = static_cast<float>(rand()) / RAND_MAX;
        float theta = slice_min + random_fraction * (slice_max - slice_min);

        // (Opcional/Avançado) Para evitar que fiquem muito previsíveis em ordem circular, 
        // você pode embaralhar as fatias antes ou somar um offset aleatório global a cada execução.

        // 4. Sorteia o raio usando a mesma lógica com o min_radius
        float r = min_radius + (max_raio_util - min_radius) * std::sqrt(static_cast<float>(rand()) / RAND_MAX);

        // 5. Calcula a posição final
        Point pos;
        pos.x = center.x + cos(theta) * r;
        pos.y = center.y + sin(theta) * r;

        Target target(pos, target_radius, true, true);
        targets.push_back(target);
    }

    for (int i=0; i<quant; i++)
    {
        if (i%2==0) targets[i].enemy = true;
        else targets[i].enemy = false;
    }

    return targets;
}

float normalizeJoystickAxes(int raw_value, int center, bool invert, float deadzone)
{
    int delta = raw_value - center;

    // Ignora movimentos dentro da deadzone configurada
    if (abs(delta) < deadzone) 
    {
        return 0.0f;
    }

    float value;
    if (delta > 0)
    {
        value = (float)delta/(4095 - center);
    }
    else 
    {
        value = (float)delta/center;
    }

    value = constrain(value, -1.0f, 1.0f);

    // Inverte os valores do eixo
    if (invert) { value = -value; }

    return value;
}

void drawGameArea(TFT_eSPI& display) 
{
    display.drawRect(0, 0, MAX_GAME_AREA, SCREEN_HEIGHT, TFT_WHITE);
    display.drawRect(3 + MAX_GAME_AREA, 0, (SCREEN_WIDTH-MAX_GAME_AREA-3), SCREEN_HEIGHT, TFT_WHITE);
}

void drawRadar(TFT_eSPI& display)
{
    display.drawCircle(CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y, RADAR_RADIUS, TFT_WHITE);
}

float radar_angle = 0.0f;
Line drawRadarSweep(TFT_eSPI& display)
{
    int end_x = CENTER_GAME_AREA_X + cos(radar_angle) * RADAR_RADIUS;
    int end_y = CENTER_GAME_AREA_Y + sin(radar_angle) * RADAR_RADIUS;

    Point start = {CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y};
    Point end   = {end_x, end_y};

    display.drawLine(
        start.x, start.y,
        end.x, end.y,
        TFT_WHITE
    );

    radar_angle += 0.06f;
    if (radar_angle >= 2.0f * PI)
    {
        radar_angle -= 2.0f * PI;
    }

    Line line = {start, end};
    
    return line;
}

void draw_game_over(TFT_eSPI& display)
{
    display.fillScreen(TFT_BLACK);
    display.setTextSize(2);               // Escala do texto (1 = padrão 6x8 px, 2 = dobro, etc.)
    display.setTextColor(TFT_WHITE, TFT_BLACK); // Texto branco sobre fundo preto
    display.setCursor(0, 0);              // Posição (x, y) em pixels (canto superior esquerdo)
    display.println(F("Se ferrou"));

    display.setTextSize(1);
    display.setCursor(0, 16);
    display.println(F("Voce matou varios inocentes..."));

    
}

float calculateDistance(Point p1, Point p2) 
{
    float dx = p1.x - p2.x;
    float dy = p1.y - p2.y;
    return std::sqrt(dx * dx + dy * dy);
}

float clamp(float val, float min_val, float max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

bool intercept(Line reta, Point center, float radius)
{
    Point a  = reta.start;
    Point b  = reta.end;
    Point c  = center;

    Point ab, ac;

    // Vetor AB
    ab.x = b.x - a.x;  
    ab.y = b.y - a.y;  

    // Vetor AC
    ac.x = c.x - a.x;
    ac.y = c.y - a.y;

    float ort = ac.x * ab.x + ac.y * ab.y;
    float nor = ab.x * ab.x + ab.y * ab.y;
    float t   = ort/nor;

    t = clamp(t, 0, 1);

    // Encontrar o ponto mais prox, P = A + t AB
    Point p;
    p.x = a.x + t * ab.x;
    p.y = a.y + t * ab.y;

    // Distancia d(P, C)
    float dpc = calculateDistance(p, c);

    if (dpc <= radius) return true;
    return false;
}

bool hits(Point center, float radius, Projectile projectile)
{
    float r1 = radius;
    Point c1 = center;
    
    float r2 = projectile.radius;
    Point c2 = projectile.position;

    float d  = calculateDistance(c1, c2);

    if ( ((std::abs(r1 - r2) < d) && (d < r1+r2)) || 
           d == r1+r2 || d == std::abs(r1-r2))
    {
        return true;
    }

    return false;
}

void draw_hint(std::vector<Target>& targets, int n, TFT_eSPI& display)
{
    display.fillScreen(TFT_BLACK);
    display.drawCircle(CENTER_GAME_AREA_X, CENTER_GAME_AREA_Y, RADAR_RADIUS, TFT_WHITE);

    for (int i = 0; i < n && i < static_cast<int>(targets.size()); i++)
    {
        targets[i].draw(display);
    }
}
