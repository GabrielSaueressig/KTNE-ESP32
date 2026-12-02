#include "Jogo.h"

#include "Log.h"
#include "Recorde.h"

// =============================================================================
//  Interface pública
// =============================================================================

void Jogo::iniciar(uint32_t agora) {
  irParaMenu(agora);
}

void Jogo::atualizar(uint32_t agora) {
  sincronizarComCentral(agora);

  switch (estado_) {
    case Estado::AGUARDANDO_VEZ:
      if (rede::minhaVez()) novaRodada(agora);
      else                  atualizarEspera(agora);
      break;

    case Estado::DIGITANDO:
      atualizarCronometro(agora);
      break;

    case Estado::CONFERINDO:
      if (esperou(agora, config::PAUSA_CONFERENCIA_MS)) conferirSenha(agora);
      break;

    case Estado::BLOQUEADO:
      atualizarCronometro(agora);  // o relógio continua correndo no bloqueio
      if (estado_ == Estado::BLOQUEADO && esperou(agora, config::BLOQUEIO_MS)) {
        voltarADigitar(agora);
      }
      break;

    case Estado::RODADA_VENCIDA:
      if (modoCentral_) {  // SOLVED é um por partida: fica desarmado
        atualizarEspera(agora);
        break;
      }
      if (esperou(agora, config::TEMPO_RESULTADO_MS)) {
        nivel_++;
        novaRodada(agora);
      }
      break;

    case Estado::TEMPO_ESGOTADO:
      if (esperou(agora, config::TEMPO_RESULTADO_MS)) {
        if (vidas_ > 0) novaRodada(agora);
        else            fimDeJogo(agora);
      }
      break;

    case Estado::MENU:
    case Estado::FIM_DE_JOGO:
      break;  // só reagem a teclas
  }
}

void Jogo::tratarTecla(char tecla, uint32_t agora) {
  switch (estado_) {
    case Estado::MENU:
      if (tecla == config::TECLA_CONFIRMAR) novaPartida(agora, false);
      break;

    case Estado::FIM_DE_JOGO:
      if (tecla == config::TECLA_CONFIRMAR) irParaMenu(agora);
      break;

    case Estado::AGUARDANDO_VEZ:
    case Estado::RODADA_VENCIDA:
      // Fora da vez só a tecla de dica funciona: mostra a última de novo
      if (emEspera() && tecla == config::TECLA_DICA && origemDica_) mostrarDica(agora);
      break;

    case Estado::DIGITANDO:
      if      (tecla == config::TECLA_LIMPAR) limparEntrada();
      else if (tecla == config::TECLA_APAGAR) apagarUltimoDigito();
      else if (tecla == config::TECLA_DICA)   enviarNossaDica();
      else if (isdigit(tecla))                digitar(tecla, agora);
      break;

    default:
      break;  // teclado travado nos demais estados
  }
}

// =============================================================================
//  Transições
// =============================================================================

void Jogo::irParaMenu(uint32_t agora) {
  modoCentral_ = false;
  mudarEstado(Estado::MENU, agora);
  tela::menu(recorde::carregar());
}

void Jogo::novaPartida(uint32_t agora, bool central) {
  LOG("Nova partida (%s)", central ? "Central" : "standalone");
  modoCentral_ = central;
  if (central) {  // dicas da partida anterior não valem mais
    origemDica_     = 0;
    dicaEnviada_    = false;
    qtdPosicoesG6_  = 0;
  }
  nivel_  = 1;
  vidas_  = config::VIDAS_INICIAIS;
  pontos_ = 0;
  if (central && !rede::minhaVez()) aguardarVez(agora);
  else                              novaRodada(agora);
}

void Jogo::novaRodada(uint32_t agora) {
  desafio_     = gerarDesafio(maiorNumeroAtomico());
  fimRodadaMs_ = agora + duracaoRodadaSegundos() * 1000UL;
  LOG("Rodada: nivel %u, vidas %u, senha %s", nivel_, vidas_, desafio_.senha);
  voltarADigitar(agora);
}

void Jogo::voltarADigitar(uint32_t agora) {
  limparEntrada();
  mudarEstado(Estado::DIGITANDO, agora);
  mostrarRodada("Digite a senha:", tela::COR_NORMAL, agora);
}

void Jogo::conferirSenha(uint32_t agora) {
  LOG("Conferindo %s (certa: %s)", entrada_, desafio_.senha);
  if (strcmp(entrada_, desafio_.senha) == 0) venceuRodada(agora);
  else                                       errouSenha(agora);
}

void Jogo::venceuRodada(uint32_t agora) {
  if (modoCentral_) rede::publicarResolvido();
  segundosQuandoVenceu_ = segundosRestantes(agora);
  pontos_ += nivel_ * config::PONTOS_POR_NIVEL + segundosQuandoVenceu_;

  mudarEstado(Estado::RODADA_VENCIDA, agora);
  if (modoCentral_) {  // desarmado até o fim: tela de espera com a dica
    mostrarEspera();
    return;
  }
  mostrarRodada("Desarmado!", tela::COR_ACERTO, agora);
  tela::entrada(entrada_);
}

void Jogo::errouSenha(uint32_t agora) {
  if (modoCentral_) rede::publicarErro();
  if (vidas_ > 0) vidas_--;
  // Na Central quem declara a derrota é ela (DEFEAT após 3 strikes)
  if (vidas_ == 0 && !modoCentral_) {
    fimDeJogo(agora);
    return;
  }
  mudarEstado(Estado::BLOQUEADO, agora);
  mostrarRodada("Senha errada!", tela::COR_ERRO, agora);
  tela::entrada(entrada_);
}

void Jogo::esgotouTempo(uint32_t agora) {
  vidas_--;
  mudarEstado(Estado::TEMPO_ESGOTADO, agora);

  char mensagem[24];
  snprintf(mensagem, sizeof(mensagem), "Tempo! Era %s", desafio_.senha);
  mostrarRodada(mensagem, tela::COR_ERRO, agora);
}

void Jogo::fimDeJogo(uint32_t agora) {
  mudarEstado(Estado::FIM_DE_JOGO, agora);
  const bool novoRecorde = recorde::registrar(pontos_);
  tela::fimDeJogo(pontos_, recorde::carregar(), novoRecorde, desafio_.senha);
}

// =============================================================================
//  Central (MQTT)
// =============================================================================

void Jogo::sincronizarComCentral(uint32_t agora) {
  // shortcut: reage só a mudanças de jogo/estado; um START repetido sem
  // RESET no meio não reinicia a partida. Se a Central fizer isso, trocar
  // por um contador de partidas em Rede.
  const rede::EstadoPartida atual = rede::estadoPartida();
  if (atual != estadoCentral_) {
    estadoCentral_ = atual;
    LOG("Central: estado %d (0=ESPERA 1=RODANDO 2=VITORIA 3=DERROTA)", (int)atual);
    switch (atual) {
      case rede::EstadoPartida::RODANDO:
        novaPartida(agora, true);
        return;
      case rede::EstadoPartida::ESPERA:
        if (modoCentral_) irParaMenu(agora);
        return;
      case rede::EstadoPartida::VITORIA:
      case rede::EstadoPartida::DERROTA:
        if (modoCentral_) encerrarPartidaCentral(atual == rede::EstadoPartida::VITORIA, agora);
        return;
    }
  }

  // Dica nova: guarda e mostra (continua valendo após o SOLVED)
  uint8_t     origem;
  const char* conteudo;
  if (rede::novaDica(origem, conteudo)) {
    origemDica_ = origem;
    strlcpy(conteudoDica_, conteudo, sizeof(conteudoDica_));
    if (origem == 6) guardarPosicaoG6(conteudo);
    if (modoCentral_) {
      if (naMinhaRodada()) desenharRodapeCentral();
      else if (emEspera()) mostrarDica(agora);
    }
  }

  // Perdeu a vez no meio da rodada: trava o teclado até ser liberado de novo
  if (modoCentral_ && naMinhaRodada() && !rede::minhaVez()) aguardarVez(agora);
}

void Jogo::aguardarVez(uint32_t agora) {
  mudarEstado(Estado::AGUARDANDO_VEZ, agora);
  mostrarEspera();
}

void Jogo::enviarNossaDica() {
  // A dica é para os outros grupos: aqui só confirma o envio, sem mostrá-la
  if (!modoCentral_) {  // sem Central não há para quem mandar
    tela::mensagem("Sem Central");
    return;
  }
  if (dicaEnviada_) {
    tela::mensagem("Dica ja enviada");
    return;
  }
  char conteudo[24];
  montarNossaDica(conteudo, sizeof(conteudo));
  if (!rede::enviarDicaAleatoria(conteudo)) {
    tela::mensagem("Sem conexao!");
    return;
  }
  dicaEnviada_ = true;
  tela::mensagem("Dica enviada!");
}

void Jogo::montarNossaDica(char* destino, size_t tamanho) const {
  // Soma dos dígitos: ajuda a conferir o palpite sem revelar nenhum dígito
  unsigned soma = 0;
  for (const char* c = desafio_.senha; *c; c++) soma += *c - '0';
  snprintf(destino, tamanho, "Soma digitos: %u", soma);
}

// Igual ao case 6 do exemplo: sem espaços, maiúscula, ignora repetidas
void Jogo::guardarPosicaoG6(const char* conteudo) {
  char posicao[tela::TAMANHO_POSICAO_G6];
  size_t n = 0;
  for (const char* p = conteudo; *p && n < sizeof(posicao) - 1; p++) {
    if (!isspace((unsigned char)*p)) posicao[n++] = toupper((unsigned char)*p);
  }
  posicao[n] = '\0';
  if (n == 0 || qtdPosicoesG6_ >= tela::MAX_POSICOES_G6) return;
  for (uint8_t i = 0; i < qtdPosicoesG6_; i++) {
    if (strcmp(posicoesG6_[i], posicao) == 0) return;
  }
  strlcpy(posicoesG6_[qtdPosicoesG6_++], posicao, sizeof(posicao));
}

// Texto curto da última dica, para as linhas de resumo
void Jogo::textoDica(char* destino, size_t tamanho) const {
  if (origemDica_ == 6) {  // todas as bombas, não só a última
    strlcpy(destino, "bombas em", tamanho);
    for (uint8_t i = 0; i < qtdPosicoesG6_; i++) {
      strlcat(destino, " ", tamanho);
      strlcat(destino, posicoesG6_[i], tamanho);
    }
  } else if (origemDica_ == 5) {  // o texto do radar não se lê; só o desenho
    strlcpy(destino, "radar do canhao", tamanho);
  } else {
    strlcpy(destino, conteudoDica_, tamanho);
  }
}

bool Jogo::emEspera() const {
  return modoCentral_ &&
         (estado_ == Estado::AGUARDANDO_VEZ || estado_ == Estado::RODADA_VENCIDA);
}

tela::Bomba Jogo::dadosBomba() const {
  return {rede::serial(), rede::moduloAtivo(), rede::tempoCentral(),
          rede::errosBomba(), rede::acertosBomba(), rede::totalModulos()};
}

// Fora da vez: fecha a dica depois de TEMPO_DICA_MS e mantém a bomba em dia
void Jogo::atualizarEspera(uint32_t agora) {
  if (dicaNaTela_) {
    if (agora - inicioDicaNaTelaMs_ >= config::TEMPO_DICA_MS) mostrarEspera();
    return;
  }
  tela::dadosBomba(dadosBomba());
}

void Jogo::mostrarEspera() {
  dicaNaTela_ = false;
  char resumo[72] = "";
  if (origemDica_) textoDica(resumo, sizeof(resumo));
  tela::bomba(dadosBomba(), estado_ == Estado::RODADA_VENCIDA, origemDica_, resumo);
}

// Dica em tela cheia, como o drawDica() do exemplo da Central
void Jogo::mostrarDica(uint32_t agora) {
  dicaNaTela_ = true;
  inicioDicaNaTelaMs_ = agora;
  if      (origemDica_ == 5) tela::dicaRadarG5(conteudoDica_);
  else if (origemDica_ == 6) tela::dicaLabirintoG6(posicoesG6_, qtdPosicoesG6_);
  else                       tela::dicaRecebida(origemDica_, conteudoDica_);
}

void Jogo::desenharRodapeCentral() {
  char serial[12];
  snprintf(serial, sizeof(serial), "SN: %s", rede::serial());
  // Na nossa vez a dica cabe só resumida aqui
  char resumo[72] = "";
  if (origemDica_ && naMinhaRodada()) {
    char texto[64];
    textoDica(texto, sizeof(texto));
    snprintf(resumo, sizeof(resumo), "G%u: %s", (unsigned)origemDica_, texto);
  }
  tela::rodape(resumo, serial);
}

bool Jogo::naMinhaRodada() const {
  return estado_ == Estado::DIGITANDO || estado_ == Estado::CONFERINDO ||
         estado_ == Estado::BLOQUEADO;
}

void Jogo::encerrarPartidaCentral(bool vitoria, uint32_t agora) {
  mudarEstado(Estado::FIM_DE_JOGO, agora);
  recorde::registrar(pontos_);

  char detalhe[24];
  snprintf(detalhe, sizeof(detalhe), "Pontos: %lu", (unsigned long)pontos_);
  tela::aviso(vitoria ? "VITORIA!" : "BOOM!", detalhe, "Aperte # para voltar",
              vitoria ? tela::COR_ACERTO : tela::COR_ALERTA);
}

// =============================================================================
//  Entrada do jogador
// =============================================================================

void Jogo::digitar(char tecla, uint32_t agora) {
  if (digitados_ >= config::TAMANHO_SENHA) return;

  entrada_[digitados_++] = tecla;
  entrada_[digitados_]   = '\0';
  tela::entrada(entrada_);

  if (digitados_ == config::TAMANHO_SENHA) mudarEstado(Estado::CONFERINDO, agora);
}

void Jogo::apagarUltimoDigito() {
  if (digitados_ == 0) return;
  entrada_[--digitados_] = '\0';
  tela::entrada(entrada_);
}

void Jogo::limparEntrada() {
  digitados_  = 0;
  entrada_[0] = '\0';
  if (estado_ == Estado::DIGITANDO) tela::entrada(entrada_);
}

// =============================================================================
//  Tempo da rodada e dificuldade
// =============================================================================

void Jogo::atualizarCronometro(uint32_t agora) {
  const uint16_t restantes = segundosRestantes(agora);
  if (restantes == 0 && !modoCentral_) {  // na Central o fim do tempo vira DEFEAT
    esgotouTempo(agora);
    return;
  }
  if (restantes != ultimoSegundoMostrado_) {
    ultimoSegundoMostrado_ = restantes;
    tela::tempo(restantes);
  }
}

uint16_t Jogo::segundosRestantes(uint32_t agora) const {
  if (modoCentral_) return rede::tempoCentral();
  // Subtração com sinal: funciona mesmo quando millis() dá a volta
  const int32_t faltamMs = (int32_t)(fimRodadaMs_ - agora);
  if (faltamMs <= 0) return 0;
  return (faltamMs + 999) / 1000;  // arredonda para cima: "1s" até o fim
}

uint16_t Jogo::duracaoRodadaSegundos() const {
  const uint16_t reducao = (nivel_ - 1) * config::REDUCAO_TEMPO_POR_NIVEL_S;
  if (reducao >= config::TEMPO_RODADA_INICIAL_S - config::TEMPO_RODADA_MINIMO_S) {
    return config::TEMPO_RODADA_MINIMO_S;
  }
  return config::TEMPO_RODADA_INICIAL_S - reducao;
}

uint8_t Jogo::maiorNumeroAtomico() const {
  const uint16_t maior = config::NUMERO_ATOMICO_NIVEL_1 +
                         (nivel_ - 1) * config::AUMENTO_NUMERO_POR_NIVEL;
  return maior < config::NUMERO_ATOMICO_MAXIMO ? maior : config::NUMERO_ATOMICO_MAXIMO;
}

// =============================================================================
//  Auxiliares
// =============================================================================

void Jogo::mudarEstado(Estado novo, uint32_t agora) {
  // Mesma ordem do enum Jogo::Estado
  static const char* const NOMES[] = {"MENU", "AGUARDANDO_VEZ", "DIGITANDO", "CONFERINDO",
                                      "BLOQUEADO", "RODADA_VENCIDA",
                                      "TEMPO_ESGOTADO",
                                      "FIM_DE_JOGO"};
  LOG("Estado: %s -> %s", NOMES[(int)estado_], NOMES[(int)novo]);
  estado_         = novo;
  inicioEstadoMs_ = agora;
}

bool Jogo::esperou(uint32_t agora, uint32_t duracaoMs) const {
  return agora - inicioEstadoMs_ >= duracaoMs;
}

Placar Jogo::placar(uint32_t agora) const {
  const uint16_t segundos = (estado_ == Estado::RODADA_VENCIDA)
                              ? segundosQuandoVenceu_
                              : segundosRestantes(agora);
  return {nivel_, vidas_, segundos, pontos_};
}

void Jogo::mostrarRodada(const char* mensagem, uint16_t corFundo, uint32_t agora) {
  const Placar atual = placar(agora);
  ultimoSegundoMostrado_ = atual.segundosRestantes;
  tela::rodada(desafio_, atual, mensagem, corFundo);
  if (modoCentral_) desenharRodapeCentral();  // pontos dão lugar a dica + serial
}
