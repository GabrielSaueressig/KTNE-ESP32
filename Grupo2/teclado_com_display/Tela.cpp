#include "Tela.h"

#include <SPI.h>
#include <Adafruit_GFX.h>
#include "Config.h"
#include "Elementos.h"

namespace tela {

namespace {

constexpr uint16_t LARGURA = 240;
constexpr uint16_t ALTURA  = 135;
constexpr uint16_t MARGEM  = 6;

constexpr uint16_t Y_PLACAR   = 4;
constexpr uint16_t Y_DICAS    = 30;
constexpr uint16_t Y_MENSAGEM = 62;
constexpr uint16_t Y_ENTRADA  = 86;
constexpr uint16_t Y_RODAPE   = 124;

constexpr uint8_t LARGURA_CARACTERE = 6;  // fonte padrão no tamanho 1
constexpr uint8_t ALTURA_CARACTERE  = 8;

constexpr uint16_t X_VIDAS       = 80;
constexpr uint16_t RAIO_VIDA     = 6;
constexpr uint16_t ESPACO_VIDAS  = 18;
constexpr uint16_t X_TEMPO       = 180;
constexpr uint16_t ALERTA_TEMPO_S = 10;

constexpr uint16_t COR_TEXTO     = ST77XX_WHITE;
constexpr uint16_t COR_VIDA      = ST77XX_RED;
constexpr uint16_t COR_VIDA_VAZIA = 0x4208;  // cinza
constexpr uint16_t COR_CINZA_ESCURO = 0x7BEF;  // TFT_DARKGREY do TFT_eSPI
constexpr uint16_t COR_CINZA_CLARO  = 0xD69A;  // TFT_LIGHTGREY do TFT_eSPI
constexpr uint16_t COR_LARANJA      = 0xFDA0;  // TFT_ORANGE do TFT_eSPI

// Tela da bomba (espera), mesma disposição do drawRunning() do exemplo
constexpr uint8_t  MAX_ERROS_BOMBA   = 3;      // a Central explode no 3º strike
constexpr uint16_t ALERTA_BOMBA_S    = 60;     // relógio fica vermelho
constexpr uint16_t Y_BOMBA_TOPO      = 6;      // serial e módulo atual
constexpr uint16_t Y_BOMBA_RELOGIO   = 30;     // MM:SS, tamanho 6 (48 px)
constexpr uint16_t Y_BOMBA_SITUACAO  = 84;     // nossa situação (aguarde/desarmado)
constexpr uint16_t Y_BOMBA_DICA      = 96;     // resumo da última dica
constexpr uint16_t Y_BOMBA_BASE      = 108;    // erros e progresso
constexpr uint16_t X_BOMBA_MARCAS    = 88;     // "X X _" logo depois de "ERROS:"

Adafruit_ST7789 tft(config::PINO_TFT_CS, config::PINO_TFT_DC, config::PINO_TFT_RST);
uint16_t corFundoAtual = COR_NORMAL;

void limpar(uint16_t corFundo) {
  corFundoAtual = corFundo;
  tft.fillScreen(corFundo);
  tft.setTextColor(COR_TEXTO, corFundo);
}

void escrever(uint16_t x, uint16_t y, uint8_t tamanho, const char* texto) {
  tft.setTextSize(tamanho);
  tft.setCursor(x, y);
  tft.print(texto);
}

// Centralizado na largura da tela; y é o topo do texto.
void escreverCentro(uint16_t y, uint8_t tamanho, const char* texto) {
  const uint16_t largura = strlen(texto) * LARGURA_CARACTERE * tamanho;
  escrever(largura < LARGURA ? (LARGURA - largura) / 2 : 0, y, tamanho, texto);
}

void desenharVidas(uint8_t vidas) {
  for (uint8_t i = 0; i < config::VIDAS_INICIAIS; i++) {
    const uint16_t cor = (i < vidas) ? COR_VIDA : COR_VIDA_VAZIA;
    tft.fillCircle(X_VIDAS + i * ESPACO_VIDAS, Y_PLACAR + RAIO_VIDA + 1, RAIO_VIDA, cor);
  }
}

void desenharPlacar(const Placar& placar) {
  char texto[8];
  snprintf(texto, sizeof(texto), "Nv%u", (unsigned)placar.nivel);
  escrever(MARGEM, Y_PLACAR, 2, texto);
  desenharVidas(placar.vidas);
  tempo(placar.segundosRestantes);
}

void desenharDicas(const Desafio& desafio) {
  tft.setTextSize(3);
  tft.setCursor(MARGEM, Y_DICAS);
  for (uint8_t i = 0; i < desafio.quantidadeElementos; i++) {
    tft.print(elementos::simbolo(desafio.numerosAtomicos[i]));
    tft.print(' ');
  }
}

// Escreve quebrando em linhas (de preferência nos espaços).
void escreverQuebrado(uint16_t y, const char* texto, uint8_t maxLinhas,
                      uint8_t tamanho = 1) {
  constexpr size_t MAX_POR_LINHA = (LARGURA - 2 * MARGEM) / LARGURA_CARACTERE;
  const size_t porLinha = MAX_POR_LINHA / tamanho;
  char linha[MAX_POR_LINHA + 1];
  for (uint8_t l = 0; l < maxLinhas && *texto; l++) {
    size_t n = strlen(texto);
    if (n > porLinha) {
      size_t corte = porLinha;
      while (corte > 0 && texto[corte] != ' ') corte--;
      n = corte > 0 ? corte : porLinha;  // palavra maior que a linha: corta
    }
    memcpy(linha, texto, n);
    linha[n] = '\0';
    escrever(MARGEM, y + l * (ALTURA_CARACTERE + 2) * tamanho, tamanho, linha);
    texto += n;
    while (*texto == ' ') texto++;
  }
}

void escreverDireita(uint16_t xFim, uint16_t y, uint8_t tamanho, const char* texto) {
  const uint16_t largura = strlen(texto) * LARGURA_CARACTERE * tamanho;
  escrever(largura < xFim ? xFim - largura : 0, y, tamanho, texto);
}

// O que está desenhado na tela da bomba, para só redesenhar o que mudou
struct BombaNaTela {
  bool     valida = false;
  char     serial[8] = "";
  uint8_t  ativo = 0;
  uint16_t segundos = 0;
  uint8_t  erros = 0;
  uint8_t  acertos = 0;
  uint8_t  total = 0;
} bombaNaTela;

void desenharTopoBomba(const Bomba& b) {
  char texto[16];
  tft.fillRect(0, Y_BOMBA_TOPO - 2, LARGURA, 2 * ALTURA_CARACTERE + 4, corFundoAtual);
  snprintf(texto, sizeof(texto), "SN: %s", b.serial);
  tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
  escrever(MARGEM, Y_BOMBA_TOPO, 2, texto);

  if (b.ativo > 0) snprintf(texto, sizeof(texto), "ATUAL: G%u", (unsigned)b.ativo);
  else             strlcpy(texto, "ATUAL: --", sizeof(texto));
  tft.setTextColor(COR_LARANJA, corFundoAtual);
  escreverDireita(LARGURA - MARGEM, Y_BOMBA_TOPO, 2, texto);
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void desenharRelogioBomba(uint16_t segundos) {
  char texto[8];
  snprintf(texto, sizeof(texto), "%02u:%02u", (unsigned)(segundos / 60) % 100,
           (unsigned)(segundos % 60));
  tft.setTextColor(segundos <= ALERTA_BOMBA_S ? ST77XX_RED : COR_TEXTO, corFundoAtual);
  escreverCentro(Y_BOMBA_RELOGIO, 6, texto);  // largura fixa: sobrescreve o anterior
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void desenharErrosBomba(uint8_t erros) {
  tft.fillRect(X_BOMBA_MARCAS, Y_BOMBA_BASE, 6 * 2 * LARGURA_CARACTERE, 2 * ALTURA_CARACTERE,
               corFundoAtual);
  tft.setTextSize(2);
  tft.setCursor(X_BOMBA_MARCAS, Y_BOMBA_BASE);
  for (uint8_t i = 0; i < MAX_ERROS_BOMBA; i++) {
    tft.setTextColor(i < erros ? ST77XX_RED : COR_CINZA_ESCURO, corFundoAtual);
    tft.print(i < erros ? "X " : "_ ");
  }
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void desenharProgressoBomba(uint8_t acertos, uint8_t total) {
  constexpr uint16_t X_INICIO = X_BOMBA_MARCAS + 6 * 2 * LARGURA_CARACTERE;
  tft.fillRect(X_INICIO, Y_BOMBA_BASE, LARGURA - X_INICIO, 2 * ALTURA_CARACTERE, corFundoAtual);
  char texto[12];
  snprintf(texto, sizeof(texto), "%u/%u", (unsigned)acertos, (unsigned)total);
  tft.setTextColor(ST77XX_CYAN, corFundoAtual);
  escreverDireita(LARGURA - MARGEM, Y_BOMBA_BASE, 2, texto);
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void desenharRodape(uint32_t pontos) {
  char texto[24];
  snprintf(texto, sizeof(texto), "Pontos: %lu", (unsigned long)pontos);
  escrever(MARGEM, Y_RODAPE, 1, texto);
}

}  // namespace

void iniciar() {
  pinMode(config::PINO_TFT_BL, OUTPUT);
  digitalWrite(config::PINO_TFT_BL, HIGH);  // liga a luz de fundo

  // Pinos SPI do T-Display precisam ser definidos antes do init
  SPI.begin(config::PINO_TFT_SCLK, -1, config::PINO_TFT_MOSI, config::PINO_TFT_CS);
  tft.init(ALTURA, LARGURA);
  tft.setRotation(1);  // horizontal: 240x135
}

void menu(uint32_t recorde) {
  limpar(COR_NORMAL);
  escrever(MARGEM, 6, 3, "SENHA");
  escrever(MARGEM, 34, 3, "QUIMICA");

  escrever(MARGEM, 70, 1, "Senha = numeros atomicos em ordem");
  escrever(MARGEM, 82, 1, "Ex: Ne C B -> 1065");
  escrever(MARGEM, 94, 1, "* limpa   D apaga   A dica");

  char texto[24];
  snprintf(texto, sizeof(texto), "Recorde: %lu", (unsigned long)recorde);
  escrever(MARGEM, 110, 1, texto);
  escrever(MARGEM, Y_RODAPE, 1, "Aperte # para jogar");
}

void rodada(const Desafio& desafio, const Placar& placar,
            const char* mensagem, uint16_t corFundo) {
  limpar(corFundo);
  desenharPlacar(placar);
  desenharDicas(desafio);
  escrever(MARGEM, Y_MENSAGEM, 2, mensagem);
  desenharRodape(placar.pontos);
}

void tempo(uint16_t segundosRestantes) {
  const bool acabando = segundosRestantes <= ALERTA_TEMPO_S;
  tft.setTextColor(acabando ? ST77XX_YELLOW : COR_TEXTO, corFundoAtual);

  char texto[6];
  snprintf(texto, sizeof(texto), "%3us", (unsigned)segundosRestantes);
  escrever(X_TEMPO, Y_PLACAR, 2, texto);

  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void entrada(const char* digitado) {
  // Completa com espaços para apagar dígitos removidos com a tecla D
  char texto[config::TAMANHO_SENHA + 1];
  snprintf(texto, sizeof(texto), "%-*s", config::TAMANHO_SENHA, digitado);
  escrever(MARGEM, Y_ENTRADA, 4, texto);
}

void mensagem(const char* texto) {
  tft.fillRect(0, Y_MENSAGEM, LARGURA, 2 * ALTURA_CARACTERE, corFundoAtual);
  escrever(MARGEM, Y_MENSAGEM, 2, texto);
}

void bomba(const Bomba& dados, bool desarmado, uint8_t origemDica, const char* dica) {
  limpar(COR_NORMAL);
  bombaNaTela.valida = false;  // força o desenho de todos os dados
  dadosBomba(dados);

  // Nossa situação (o exemplo não tem; substitui a antiga tela AGUARDE)
  if (desarmado) {
    tft.setTextColor(ST77XX_GREEN, corFundoAtual);
    escreverCentro(Y_BOMBA_SITUACAO, 1, "G2 DESARMADO! Aguarde a equipe");
  } else {
    tft.setTextColor(COR_CINZA_CLARO, corFundoAtual);
    escreverCentro(Y_BOMBA_SITUACAO, 1, "AGUARDE: vez de outro grupo");
  }

  // Resumo da última dica (a tela cheia dela some depois de um tempo)
  if (origemDica) {
    char resumo[64];
    snprintf(resumo, sizeof(resumo), "Dica G%u (A mostra): %s", (unsigned)origemDica, dica);
    resumo[(LARGURA - 2 * MARGEM) / LARGURA_CARACTERE] = '\0';  // uma linha só
    tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
    escrever(MARGEM, Y_BOMBA_DICA, 1, resumo);
  }

  tft.setTextColor(COR_TEXTO, corFundoAtual);
  escrever(10, Y_BOMBA_BASE, 2, "ERROS:");
}

void dadosBomba(const Bomba& b) {
  BombaNaTela& t = bombaNaTela;
  if (!t.valida || strcmp(t.serial, b.serial) != 0 || t.ativo != b.ativo) {
    desenharTopoBomba(b);
  }
  if (!t.valida || t.segundos != b.segundos) desenharRelogioBomba(b.segundos);
  if (!t.valida || t.erros != b.erros)       desenharErrosBomba(b.erros);
  if (!t.valida || t.acertos != b.acertos || t.total != b.total) {
    desenharProgressoBomba(b.acertos, b.total);
  }
  t.valida = true;
  strlcpy(t.serial, b.serial, sizeof(t.serial));
  t.ativo    = b.ativo;
  t.segundos = b.segundos;
  t.erros    = b.erros;
  t.acertos  = b.acertos;
  t.total    = b.total;
}

// Portado do default de drawDica() (exemplos/exemplo_modulo.ino, KTNE-ESP32).
// O exemplo escreve a dica numa linha só, em fonte grande; aqui a fonte
// diminui e o texto quebra em linhas quando não cabe.
void dicaRecebida(uint8_t origem, const char* conteudo) {
  limpar(COR_NORMAL);
  tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
  escreverCentro(10, 2, "DICA RECEBIDA");

  char texto[20];
  snprintf(texto, sizeof(texto), "De: Grupo %u", (unsigned)origem);
  tft.setTextColor(ST77XX_CYAN, corFundoAtual);
  escreverCentro(35, 2, texto);

  tft.setTextColor(ST77XX_GREEN, corFundoAtual);
  const size_t n = strlen(conteudo);
  if (n * 3 * LARGURA_CARACTERE <= LARGURA - 2 * MARGEM) {
    escreverCentro(70, 3, conteudo);
  } else if (n * 2 * LARGURA_CARACTERE <= LARGURA - 2 * MARGEM) {
    escreverCentro(72, 2, conteudo);
  } else {
    escreverQuebrado(62, conteudo, 3, 2);
  }
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

// Portado do case 5 de drawDica() (exemplos/exemplo_modulo.ino, KTNE-ESP32).
// Formato: "R1|<id><E|A><xx><yy>|...", x e y em % (00-99) do quadrado que
// envolve o radar; E = inimigo, A = aliado. O id pode ter 1 ou 2 dígitos
// (o G5 sorteia até 12 alvos).
void dicaRadarG5(const char* conteudo) {
  constexpr int16_t CX = 90;
  constexpr int16_t CY = 67;
  constexpr int16_t R  = 60;
  constexpr int16_t RAIO_ALVO = 4;

  limpar(COR_NORMAL);
  tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
  escreverCentro(3, 2, "DICA DO RADAR G5");
  tft.drawCircle(CX, CY, R, COR_TEXTO);
  tft.drawFastHLine(CX - R, CY, 2 * R + 1, COR_CINZA_ESCURO);
  tft.drawFastVLine(CX, CY - R, 2 * R + 1, COR_CINZA_ESCURO);
  tft.fillCircle(CX, CY, 3, ST77XX_CYAN);

  if (strncmp(conteudo, "R1", 2) != 0 || (conteudo[2] != '|' && conteudo[2] != '\0')) {
    tft.setTextColor(ST77XX_RED, corFundoAtual);
    escreverCentro(60, 2, "DICA G5 INDISPONIVEL");
    tft.setTextColor(COR_TEXTO, corFundoAtual);
    return;
  }

  for (const char* p = conteudo; (p = strchr(p, '|')) != nullptr;) {
    const char* q = ++p;
    while (isdigit((unsigned char)*q)) q++;  // id do alvo
    if (q == p || q - p > 2 || (*q != 'E' && *q != 'A')) continue;
    const bool inimigo = *q++ == 'E';
    if (!isdigit((unsigned char)q[0]) || !isdigit((unsigned char)q[1]) ||
        !isdigit((unsigned char)q[2]) || !isdigit((unsigned char)q[3]) ||
        (q[4] != '|' && q[4] != '\0')) continue;
    const int16_t x = CX - R + ((q[0] - '0') * 10 + (q[1] - '0')) * 2 * R / 99;
    const int16_t y = CY - R + ((q[2] - '0') * 10 + (q[3] - '0')) * 2 * R / 99;
    if (inimigo) {
      tft.drawCircle(x, y, RAIO_ALVO, ST77XX_RED);
      tft.drawPixel(x, y, ST77XX_RED);
    } else {
      tft.fillCircle(x, y, RAIO_ALVO, ST77XX_CYAN);
    }
  }

  tft.setTextColor(COR_CINZA_ESCURO, corFundoAtual);
  escrever(8, 126, 1, "INIMIGO");
  tft.drawCircle(4, 130, 3, ST77XX_RED);
  tft.setTextColor(ST77XX_CYAN, corFundoAtual);
  escrever(175, 126, 1, "ALIADO");
  tft.fillCircle(170, 130, 3, ST77XX_CYAN);
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

// Portado do case 6 de drawDica() (exemplos/exemplo_modulo.ino, KTNE-ESP32).
// No exemplo, o y do texto é o centro (MC_DATUM); aqui é o topo, por isso
// cada y abaixo é o do exemplo menos metade da altura (4 * tamanho).
void dicaLabirintoG6(const char posicoes[][TAMANHO_POSICAO_G6], uint8_t quantidade) {
  limpar(COR_NORMAL);
  escreverCentro(12 - 8, 2, "LABIRINTO (G6)");
  tft.drawFastHLine(10, 26, 220, COR_CINZA_ESCURO);

  if (quantidade == 0) {
    tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
    escreverCentro(52 - 8, 2, "Aguardando dica...");
    tft.setTextColor(COR_CINZA_CLARO, corFundoAtual);
    escreverCentro(84 - 4, 1, "Se aparecer a posicao de uma bomba,");
    escreverCentro(98 - 4, 1, "avise quem esta jogando o LABIRINTO");
    escreverCentro(112 - 4, 1, "para a bola NAO passar por ela.");
    tft.setTextColor(COR_TEXTO, corFundoAtual);
    return;
  }

  tft.setTextColor(ST77XX_YELLOW, corFundoAtual);
  escreverCentro(40 - 8, 2, quantidade == 1 ? "BOMBA EM:" : "BOMBAS EM:");

  // Posições separadas por dois espaços, ex.: "B4  C2  A1"
  char linha[32] = "";
  for (uint8_t i = 0; i < quantidade; i++) {
    if (i > 0) strlcat(linha, "  ", sizeof(linha));
    strlcat(linha, posicoes[i], sizeof(linha));
  }
  // Fonte menor conforme a quantidade, para caber na largura
  const uint8_t tamanho = quantidade == 1 ? 5 : (quantidade == 2 ? 4 : 3);
  tft.setTextColor(ST77XX_RED, corFundoAtual);
  escreverCentro(74 - 4 * tamanho, tamanho, linha);

  tft.setTextColor(COR_CINZA_CLARO, corFundoAtual);
  escreverCentro(108 - 4, 1, "Avise quem esta jogando o LABIRINTO:");
  escreverCentro(122 - 4, 1, "a bola NAO pode passar por ai!");
  tft.setTextColor(COR_TEXTO, corFundoAtual);
}

void rodape(const char* esquerda, const char* direita) {
  tft.fillRect(0, Y_RODAPE, LARGURA, ALTURA_CARACTERE, corFundoAtual);

  const int larguraDireita = strlen(direita) * LARGURA_CARACTERE;
  escrever(LARGURA - MARGEM - larguraDireita, Y_RODAPE, 1, direita);

  // Um caractere de folga entre os dois textos
  const int cabem = (LARGURA - 2 * MARGEM - larguraDireita) / LARGURA_CARACTERE - 1;
  if (cabem <= 0) return;
  char texto[64];
  snprintf(texto, sizeof(texto), "%.*s", cabem, esquerda);
  escrever(MARGEM, Y_RODAPE, 1, texto);
}

void fimDeJogo(uint32_t pontos, uint32_t recorde, bool novoRecorde,
               const char* ultimaSenha) {
  limpar(COR_ALERTA);
  escrever(MARGEM, 6, 3, "BOOM!");

  char texto[32];
  snprintf(texto, sizeof(texto), "Senha era %s", ultimaSenha);
  escrever(MARGEM, 40, 2, texto);

  snprintf(texto, sizeof(texto), "Pontos: %lu", (unsigned long)pontos);
  escrever(MARGEM, 66, 2, texto);

  if (novoRecorde) {
    escrever(MARGEM, 90, 2, "Novo recorde!");
  } else {
    snprintf(texto, sizeof(texto), "Recorde: %lu", (unsigned long)recorde);
    escrever(MARGEM, 90, 2, texto);
  }
  escrever(MARGEM, Y_RODAPE, 1, "Aperte # para voltar");
}

void aviso(const char* titulo, const char* detalhe, const char* rodape,
           uint16_t corFundo) {
  limpar(corFundo);
  escrever(MARGEM, 6, 3, titulo);
  escrever(MARGEM, 50, 2, detalhe);
  if (rodape) escrever(MARGEM, Y_RODAPE, 1, rodape);
}

}  // namespace tela
