// =============================================================================
//  Máquina de estados do jogo.
//
//   MENU ──#──> DIGITANDO ──4 dígitos──> CONFERINDO ──certa──> RODADA_VENCIDA
//                 ▲   │                      │                      │
//                 │   └─tempo acabou─┐     errada                próximo nível
//                 │                  ▼       ▼                      │
//                 │          TEMPO_ESGOTADO◄─BLOQUEADO              │
//                 └──────────────────┴───────┴──────────────────────┘
//
//   O relógio continua correndo durante o BLOQUEADO; se acabar ali, a
//   rodada vai para TEMPO_ESGOTADO.
//   Errar a senha ou deixar o tempo acabar custa 1 vida. Sem vidas, a
//   partida vai para FIM_DE_JOGO; '#' volta ao MENU.
//   Todas as esperas usam millis(): o loop nunca fica travado em delay().
//
//  Modo Central (RFC 001): START da Central começa uma partida mesmo no
//  meio de uma standalone. Nesse modo:
//   - o teclado só funciona na vez do módulo (AGUARDANDO_VEZ fora dela);
//   - o tempo mostrado é o de jogo/tempo e quem encerra é a Central;
//   - acertar publica SOLVED e o módulo fica desarmado (uma rodada só);
//   - errar publica ERROR; a derrota vem da Central (3 strikes);
//   - RESET volta ao MENU; VICTORY/DEFEAT mostram a tela final;
//   - na nossa vez, TECLA_DICA envia nossa dica (soma dos dígitos da senha)
//     para a Central sortear quem recebe; uma vez por partida. A tela só
//     confirma o envio, sem mostrar a dica. No standalone não envia nada;
//   - fora da vez (antes dela ou depois do SOLVED) a tela é a da bomba,
//     igual à do exemplo da Central (serial, grupo da vez, relógio, erros,
//     progresso). Dica nova aparece em tela cheia por TEMPO_DICA_MS e depois
//     fica resumida na tela da bomba; TECLA_DICA mostra de novo. Na vez, a
//     dica fica resumida no rodapé, ao lado do serial.
// =============================================================================
#pragma once

#include <Arduino.h>
#include "Config.h"
#include "Desafio.h"
#include "Rede.h"
#include "Tela.h"

class Jogo {
 public:
  void iniciar(uint32_t agora);
  void atualizar(uint32_t agora);
  void tratarTecla(char tecla, uint32_t agora);

 private:
  enum class Estado {
    MENU,
    AGUARDANDO_VEZ,
    DIGITANDO,
    CONFERINDO,
    BLOQUEADO,
    RODADA_VENCIDA,
    TEMPO_ESGOTADO,
    FIM_DE_JOGO
  };

  // Transições
  void irParaMenu(uint32_t agora);
  void novaPartida(uint32_t agora, bool central);
  void novaRodada(uint32_t agora);
  void conferirSenha(uint32_t agora);
  void venceuRodada(uint32_t agora);
  void errouSenha(uint32_t agora);
  void esgotouTempo(uint32_t agora);
  void fimDeJogo(uint32_t agora);
  void voltarADigitar(uint32_t agora);

  // Central (MQTT)
  void sincronizarComCentral(uint32_t agora);
  void aguardarVez(uint32_t agora);
  void encerrarPartidaCentral(bool vitoria, uint32_t agora);
  void enviarNossaDica();
  void montarNossaDica(char* destino, size_t tamanho) const;
  void guardarPosicaoG6(const char* conteudo);
  void textoDica(char* destino, size_t tamanho) const;  // resumo da última dica
  bool emEspera() const;  // fora da vez no modo Central (antes ou depois do SOLVED)
  void atualizarEspera(uint32_t agora);
  void mostrarEspera();
  void mostrarDica(uint32_t agora);
  tela::Bomba dadosBomba() const;
  void desenharRodapeCentral();
  bool naMinhaRodada() const;  // digitando, conferindo ou bloqueado

  // Entrada do jogador
  void digitar(char tecla, uint32_t agora);
  void apagarUltimoDigito();
  void limparEntrada();

  // Tempo da rodada
  void atualizarCronometro(uint32_t agora);
  uint16_t segundosRestantes(uint32_t agora) const;
  uint16_t duracaoRodadaSegundos() const;
  uint8_t  maiorNumeroAtomico() const;

  void mudarEstado(Estado novo, uint32_t agora);
  bool esperou(uint32_t agora, uint32_t duracaoMs) const;
  Placar placar(uint32_t agora) const;
  void mostrarRodada(const char* mensagem, uint16_t corFundo, uint32_t agora);

  Estado   estado_ = Estado::MENU;
  uint32_t inicioEstadoMs_ = 0;
  uint32_t fimRodadaMs_ = 0;
  uint16_t ultimoSegundoMostrado_ = 0;
  uint16_t segundosQuandoVenceu_ = 0;

  Desafio  desafio_{};
  char     entrada_[config::TAMANHO_SENHA + 1] = "";
  uint8_t  digitados_ = 0;

  bool modoCentral_ = false;  // partida atual foi iniciada pela Central
  rede::EstadoPartida estadoCentral_ = rede::EstadoPartida::ESPERA;  // último visto
  uint8_t origemDica_ = 0;         // 0 = nenhuma dica recebida nesta partida
  char    conteudoDica_[128] = "";  // mesmo tamanho do buffer em Rede.cpp
  bool    dicaEnviada_ = false;    // nossa dica sai só uma vez por partida
  // Labirinto (G6) manda uma posição de bomba por dica; guarda até 3 por partida
  char    posicoesG6_[tela::MAX_POSICOES_G6][tela::TAMANHO_POSICAO_G6] = {};
  uint8_t qtdPosicoesG6_ = 0;
  bool     dicaNaTela_ = false;  // tela cheia da dica aberta (fora da vez)
  uint32_t inicioDicaNaTelaMs_ = 0;

  uint8_t  nivel_ = 1;
  uint8_t  vidas_ = config::VIDAS_INICIAIS;
  uint32_t pontos_ = 0;
};
