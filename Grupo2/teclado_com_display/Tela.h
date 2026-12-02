// =============================================================================
//  Desenho no display (240x135, horizontal).
//
//    y=4   nível, vidas e tempo restante
//    y=30  dicas: símbolos dos elementos sorteados
//    y=62  mensagem de status
//    y=86  senha sendo digitada
//    y=124 pontuação (no modo Central: última dica recebida + serial)
//
//  Fora da vez (modo Central), bomba() mostra a tela de espera igual à do
//  exemplo da Central (serial, módulo atual, relógio, erros, progresso), e
//  as dicas recebidas aparecem em tela cheia por um tempo.
// =============================================================================
#pragma once

#include <Arduino.h>
#include <Adafruit_ST7789.h>
#include "Desafio.h"

struct Placar {
  uint8_t  nivel;
  uint8_t  vidas;
  uint16_t segundosRestantes;
  uint32_t pontos;
};

namespace tela {

constexpr uint16_t COR_NORMAL  = ST77XX_BLACK;
constexpr uint16_t COR_ACERTO  = 0x03E0;  // verde escuro, legível com texto branco
constexpr uint16_t COR_ERRO    = ST77XX_RED;
constexpr uint16_t COR_ALERTA  = 0x7800;  // vermelho escuro

void iniciar();

void menu(uint32_t recorde);

// Redesenha a tela inteira da rodada.
void rodada(const Desafio& desafio, const Placar& placar,
            const char* mensagem, uint16_t corFundo);

// Atualizações parciais, sem piscar a tela.
void tempo(uint16_t segundosRestantes);
void entrada(const char* digitado);
void mensagem(const char* texto);

// Tela de espera da bomba, igual ao drawRunning()/updateRunningData() do
// exemplo da Central (exemplos/exemplo_modulo.ino, KTNE-ESP32):
//   y=6   SN: <serial>            ATUAL: G<n>
//   y=30          MM:SS  (vermelho no último minuto)
//   y=84  nossa situação (aguarde / desarmado)   <- não tem no exemplo
//   y=96  resumo da última dica                  <- não tem no exemplo
//   y=108 ERROS: X X _                    acertos/total
struct Bomba {
  const char* serial;
  uint8_t  ativo;     // grupo da vez (0 = ninguém)
  uint16_t segundos;  // tempo restante
  uint8_t  erros;
  uint8_t  acertos;
  uint8_t  total;
};
// Desenha a tela inteira (origemDica 0 = sem dica para resumir).
void bomba(const Bomba& dados, bool desarmado, uint8_t origemDica, const char* dica);
// Atualiza só os dados que mudaram desde o último desenho; chamar a cada loop.
void dadosBomba(const Bomba& dados);

// Tela cheia de uma dica sem desenho próprio (default do drawDica() do exemplo).
void dicaRecebida(uint8_t origem, const char* conteudo);

// Telas cheias das dicas dos grupos 5 e 6, iguais às do drawDica() de
// exemplos/exemplo_modulo.ino (repo KTNE-ESP32 da Central).
constexpr uint8_t TAMANHO_POSICAO_G6 = 8;  // ex.: "B4" + folga
constexpr uint8_t MAX_POSICOES_G6    = 3;
void dicaRadarG5(const char* conteudo);
void dicaLabirintoG6(const char posicoes[][TAMANHO_POSICAO_G6], uint8_t quantidade);

// Reescreve a linha de baixo: texto à esquerda (cortado se não couber) e
// texto à direita, alinhado na borda.
void rodape(const char* esquerda, const char* direita);

void fimDeJogo(uint32_t pontos, uint32_t recorde, bool novoRecorde,
               const char* ultimaSenha);

// Tela cheia simples: título grande, uma linha de detalhe e rodapé opcional.
void aviso(const char* titulo, const char* detalhe, const char* rodape,
           uint16_t corFundo);

}  // namespace tela
