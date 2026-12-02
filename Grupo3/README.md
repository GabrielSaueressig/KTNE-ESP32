# Grupo 3 — Sequência de Sinais (Genius)

Módulo da bomba em que o jogador memoriza uma sequência de cores e a repete
em quatro botões, como no brinquedo Genius. Roda em um **TTGO T-Display
(ESP32)** com **4 botões de pressão** e segue o protocolo da Central (RFC 001,
README da raiz). A partir da 2ª rodada, parte da sequência fica escondida e só
pode ser descoberta pelas dicas que aparecem nos outros módulos.

Integrantes: Gabriel Baggio, Arthur B. e Diego.
Código: [`genius.cpp`](genius.cpp) (arquivo único).

## Como jogar

1. Na vez do módulo, a tela mostra quatro quadrados (2x2), que piscam numa
   sequência.
2. O jogador repete a sequência apertando o botão na **mesma posição** do
   quadrado.
3. A sequência começa com **2 sinais** e ganha 1 por rodada, até **6**
   (5 rodadas). A cada rodada o piscar fica mais rápido (de 600 ms a 400 ms).
4. Acertar a rodada de 6 sinais resolve o módulo: publica `SOLVED`.

| Quadrado | Posição   | Cor      | Botão   |
|----------|-----------|----------|---------|
| 0        | cima-esq  | verde    | GPIO 2  |
| 1        | cima-dir  | vermelho | GPIO 32 |
| 2        | baixo-esq | amarelo  | GPIO 15 |
| 3        | baixo-dir | azul     | GPIO 33 |

- Há **5 s** para cada toque; nos sinais ocultos, **20 s**. Uma barra na tela
  mostra o tempo que resta.
- Botão errado ou tempo esgotado: publica `ERROR` (1 strike), o módulo trava
  por 3 s e recomeça da rodada 1, com uma sequência nova.

## Sinais ocultos e a nossa dica

Só os **2 primeiros sinais piscam** sempre. Do 3º em diante, cada sinal novo
aparece **oculto**: no lugar dele, os quatro quadrados ficam cinza com `?`.
A cor só pode ser descoberta pela dica que aparece em **outro** módulo.

| Rodada | Sinais | Piscam | Ocultos | Dica enviada |
|--------|--------|--------|---------|--------------|
| 1      | 2      | 1º, 2º | —       | nenhuma      |
| 2      | 3      | 1º, 2º | 3º      | do 3º        |
| 3      | 4      | 1º, 2º | 3º, 4º  | só do 4º     |
| 4      | 5      | 1º, 2º | 3º a 5º | só do 5º     |
| 5      | 6      | 1º, 2º | 3º a 6º | só do 6º     |

Os ocultos das rodadas anteriores continuam escondidos, mas sem dica nova: o
jogador já a recebeu e precisa lembrar.

**Como a dica viaja.** Quando a exibição chega no oculto novo da rodada, o
módulo publica em `jogo/modulo/3/dica`:

```
3o = VERDE
```

O número é a posição do sinal na sequência (`3o` = terceiro); a cor é uma de
`VERDE`, `VERMELHO`, `AMARELO` ou `AZUL`. A Central sorteia um módulo online,
diferente do nosso, e entrega a dica em `jogo/modulo/<sorteado>/dica/3`. Quem
estiver nesse módulo deve dizer em voz alta, por exemplo, "o terceiro sinal
do Grupo 3 é verde". O texto é curto para caber numa linha da `drawDica()`
compartilhada.

**Depois de um erro** a sequência é sorteada de novo, então as dicas antigas
deixam de valer. Vale sempre a mais recente.

## Telas

**Na nossa vez** a tela fica em **retrato**:

- cabeçalho `SEQUENCIA`, estado da rede (`ONLINE`, `SEM REDE` ou `SOLO`) e o
  tempo da bomba;
- a grade 2x2;
- uma mensagem: `OBSERVE`, `SUA VEZ` (com o progresso), `OCULTO!`, `BOA!`,
  `ERRO!`, `TEMPO!` ou `RESOLVIDO`;
- a barra de tempo do toque: verde, amarela no sinal oculto e vermelha no
  fim;
- o serial da bomba no rodapé.

**Fora da vez** o módulo usa as telas compartilhadas de
`exemplos/exemplo_modulo.ino`, copiadas sem alteração. Elas foram feitas em
**paisagem**, então o display gira:

| Situação                                  | Tela                                                    |
|-------------------------------------------|---------------------------------------------------------|
| antes do START                            | `drawLobby()`: "AGUARDANDO INICIO" e módulos online     |
| partida rodando, não é a nossa vez        | `drawRunning()`: serial, grupo da vez, tempo, erros, progresso |
| já resolvemos (depois de 2 s de "RESOLVIDO") | `drawRunning()`                                      |
| chegou uma dica de outro grupo            | `drawDica()` por 20 s; dicas do Grupo 5 usam o radar deles, `draw_dica_g5()` |
| `VICTORY` / `DEFEAT`                      | `drawFinish()`                                          |

Sem conexão com o broker, o lobby e a tela da bomba mostram também
`SEM REDE - reconectando`.

## Estados do módulo

```mermaid
stateDiagram-v2
    [*] --> CONECTANDO
    CONECTANDO --> AGUARDANDO_CENTRAL: WiFi e broker ok
    CONECTANDO --> AGUARDANDO_SOLO: sem WiFi ou broker
    AGUARDANDO_CENTRAL --> AGUARDANDO_SOLO: ao ligar, nenhuma Central em 5 s
    AGUARDANDO_CENTRAL --> AGUARDANDO_VEZ: START
    AGUARDANDO_VEZ --> NOSSA_VEZ: ativo = 3
    AGUARDANDO_SOLO --> NOSSA_VEZ: aperta um botão
    state NOSSA_VEZ {
        [*] --> PREPARANDO
        PREPARANDO --> MOSTRANDO: 1 s
        MOSTRANDO --> ENTRADA: sequência exibida
        ENTRADA --> RODADA_OK: acertou a rodada
        RODADA_OK --> PREPARANDO: mais 1 sinal
        ENTRADA --> ERRO: botão errado ou tempo esgotado
        ERRO --> PREPARANDO: 3 s, sequência nova
    }
    NOSSA_VEZ --> RESOLVIDO: acertou a rodada de 6
    NOSSA_VEZ --> AGUARDANDO_VEZ: a vez passou ou a rede caiu
    RESOLVIDO --> NOSSA_VEZ: aperta um botão (só no solo)
    AGUARDANDO_SOLO --> AGUARDANDO_VEZ: START de partida nova
    VITORIA --> AGUARDANDO_CENTRAL: RESET
    DERROTA --> AGUARDANDO_CENTRAL: RESET
```

Além das setas do diagrama:

- em qualquer estado online, `VICTORY` leva a `VITORIA`, `DEFEAT` a `DERROTA`
  e `RESET` a `AGUARDANDO_CENTRAL`;
- em qualquer estado, **segurar qualquer botão por 5 s** leva a
  `AGUARDANDO_SOLO` (modo solo).

| Estado               | Tela                    | O que acontece |
|----------------------|-------------------------|----------------|
| `CONECTANDO`         | "Conectando"            | tenta o WiFi (até 10 s) e o broker |
| `AGUARDANDO_CENTRAL` | `drawLobby()`           | espera o START; se, ao ligar, nenhuma mensagem da Central chegar em 5 s, vai para o solo |
| `AGUARDANDO_VEZ`     | `drawRunning()`         | partida rodando, esperando `jogo/modulo/ativo` = 3. Também é para onde vai o jogo pausado quando a rede cai |
| `AGUARDANDO_SOLO`    | "MODO SOLO"             | sem Central: espera um botão para começar |
| `PREPARANDO`         | "OBSERVE / Rodada x de 5" | 1 s antes de cada sequência |
| `MOSTRANDO`          | quadrados piscando      | exibe a sequência; os botões são ignorados. No oculto novo, envia a dica |
| `ENTRADA`            | "SUA VEZ" + barra       | o jogador repete a sequência |
| `RODADA_OK`          | "BOA!"                  | 0,9 s e passa para a próxima rodada |
| `ERRO`               | grade vermelha          | publica `ERROR`, trava 3 s e recomeça da rodada 1 |
| `RESOLVIDO`          | "RESOLVIDO" e depois `drawRunning()` | publica `SOLVED`; continua recebendo dicas até o fim da partida |
| `VITORIA` / `DERROTA`| `drawFinish()`          | ordem da Central; espera o RESET |

## Mensagens MQTT

Broker `192.168.2.100:1883`, texto puro (sem JSON).

| Tópico                     | Direção | Retain | Payload | Quando |
|----------------------------|---------|--------|---------|--------|
| `jogo/modulo/3/status`     | publica | sim    | `ONLINE`; `OFFLINE` como Last Will | ao conectar; o broker publica `OFFLINE` se a placa cair |
| `jogo/modulo/3/evento`     | publica | não    | `SOLVED` / `ERROR` | só na nossa vez: `ERROR` a cada erro, `SOLVED` ao resolver |
| `jogo/modulo/3/dica`       | publica | não    | ex.: `3o = VERDE` | uma vez por rodada, a partir da 2ª; a Central sorteia quem recebe |
| `jogo/estado`              | assina  | sim    | `START`, `RESET`, `VICTORY`, `DEFEAT` | controla os estados acima |
| `jogo/modulo/ativo`        | assina  | sim    | grupo da vez, ou `0` | o desafio só roda quando é `3` |
| `jogo/serial`              | assina  | sim    | ex.: `B4-92` ou `-----` | mostrado nas telas |
| `jogo/tempo`               | assina  | não    | segundos restantes | relógio, 1 vez por segundo |
| `jogo/erros`, `jogo/acertos`, `jogo/total` | assina | sim | números | tela `drawRunning()` |
| `jogo/modulos`             | assina  | sim    | ex.: `2 3 5` ou `0` | lista de módulos no lobby |
| `jogo/modulo/3/dica/+`     | assina  | não    | dica de outro grupo | o último nível do tópico é o grupo que enviou |

Uma vez típica do módulo:

```mermaid
sequenceDiagram
    participant C as Central (Grupo 1)
    participant M as Módulo 3
    participant O as Outro módulo
    M->>C: jogo/modulo/3/status = ONLINE
    C->>M: jogo/estado = START
    C->>M: jogo/modulo/ativo = 3
    Note over M: rodada 2, a exibição chega no 3º sinal (oculto)
    M->>C: jogo/modulo/3/dica = 3o = VERDE
    C->>O: jogo/modulo/(sorteado)/dica/3 = 3o = VERDE
    Note over O: alguém lê a dica em voz alta para o jogador
    M->>C: jogo/modulo/3/evento = ERROR (a cada erro)
    M->>C: jogo/modulo/3/evento = SOLVED
    C->>M: jogo/modulo/ativo = próximo grupo
```

## Circuito

![Ligação dos botões no TTGO T-Display](docs/circuito.svg)

| Botão              | GPIO | Outro lado |
|--------------------|------|------------|
| cima-esq (verde)   | 2    | GND        |
| cima-dir (vermelho)| 32   | GND        |
| baixo-esq (amarelo)| 15   | GND        |
| baixo-dir (azul)   | 33   | GND        |

- Não precisa de resistor: o código liga o pull-up interno do ESP32
  (`INPUT_PULLUP`). Solto = HIGH, apertado = LOW. O repique é filtrado por
  software (debounce de 30 ms).
- Monte os botões na mesma disposição 2x2 da tela.
- Display: o integrado do T-Display (ST7789, 135x240), sem ligação extra.
- Não use GPIO 34 a 39 (não têm pull-up), o GPIO 12 nem os pinos do display
  (4, 5, 16, 18, 19, 23).
- Ao ligar, o módulo testa os quatro botões e avisa na tela se algum parece
  preso ou solto ("APERTADO?" ou "FLUTUANDO").

## Modo solo (sem Central)

O módulo entra no modo solo quando:

- o WiFi não conecta em 10 s ou o broker não responde ao ligar;
- ao ligar, conecta, mas nenhuma mensagem da Central chega em 5 s;
- alguém **segura qualquer botão por 5 s**, em qualquer tela.

No solo **toda a sequência pisca** (sem ocultos nem dicas), cada toque tem 5 s
e nada é publicado para a Central. Ao resolver, qualquer botão começa outra
partida. O módulo volta ao jogo em rede quando recebe o START de uma
**partida nova**; para voltar a uma partida que já estava em andamento,
reinicie a placa.

## Queda de rede

- Se a conexão cair **na nossa vez**, o desafio pausa, porque a Central não
  receberia o resultado. Quando a rede volta, ele recomeça se ainda for a
  vez do módulo.
- `ERROR`, `SOLVED` e a dica que não puderam ser enviados ficam guardados e
  saem na reconexão, se ainda for a vez do módulo.
- O START que o broker reenvia a cada reconexão não reinicia uma partida em
  andamento: o módulo compara o serial da bomba.

## Dois aparelhos (co-op)

O módulo pode ser jogado com duas placas: uma mostra a sequência e a outra só
tem os botões. O papel de cada placa é definido em `PAPEL_ATUAL`, no início de
`genius.cpp`:

| `PAPEL_ATUAL`    | Placa |
|------------------|-------|
| `0` completo     | mostra a sequência e lê os próprios botões (uma placa só) |
| `1` observador   | mostra a sequência; recebe os toques da placa jogadora |
| `2` jogador      | só os botões; não vê a sequência |
| `3` loopback     | uma placa só, mas os toques passam pelo broker (teste do co-op). **É o valor no código entregue** |

As placas conversam por `jogo/modulo/3/interno/seq` (a sequência sorteada) e
`jogo/modulo/3/interno/botao` (cada toque), que a Central não assina. Só a
placa que não é a jogadora fala com a Central (status, eventos e dicas).
Assim, desligar a jogadora não deixa o módulo `OFFLINE`. No modo solo,
qualquer placa joga sozinha, como no papel `0`.

## Configuração e compilação

Bibliotecas (Arduino IDE, Gerenciador de Bibliotecas):

- **TFT_eSPI** (Bodmer). Em `User_Setup_Select.h`, comente
  `#include <User_Setup.h>` e descomente
  `#include <User_Setups/Setup25_TTGO_T_Display.h>`.
- **PubSubClient** (Nick O'Leary).

Placa: **ESP32 Dev Module** (ou **TTGO T1**), pacote esp32 da Espressif.

Os ajustes ficam no início de `genius.cpp`:

| Constante                | Valor | O que faz |
|--------------------------|-------|-----------|
| `TAMANHO_INICIAL` / `TAMANHO_MAXIMO` | 2 / 6 | sinais na primeira e na última rodada |
| `TEMPO_LIMITE_TOQUE_MS`  | 5000  | tempo para cada toque |
| `TEMPO_LIMITE_OCULTO_MS` | 20000 | tempo para cada sinal oculto |
| `BLOQUEIO_ERRO_MS`       | 3000  | trava depois de um erro |
| `USAR_SINAL_OCULTO`      | 1     | `0` desliga ocultos e dicas |
| `RODADA_OCULTA`          | 2     | primeira rodada com sinal oculto |
| `DICA_DESTINO`           | 0     | `0`: a Central sorteia; `N`: dica direto para o Grupo N |
| `TEMPO_SEGURAR_SOLO_MS`  | 5000  | quanto segurar um botão para ir ao modo solo |
| `ROTACAO_DISPLAY` / `ROTACAO_COMPARTILHADA` | 0 / 1 | retrato no jogo, paisagem nas telas compartilhadas (use 2 / 3 se ficar de cabeça para baixo) |
| `MODO_TESTE_BOTOES`      | 0     | `1`: só testa os botões, sem jogo nem rede |
| `WIFI_SSID`, `MQTT_BROKER` | `iot2022`, `192.168.2.100` | rede e broker da sala |

## Cuidados

- Segurar um botão por 5 s **durante a nossa vez** leva ao modo solo, e a
  Central fica esperando o Grupo 3 até o tempo acabar. Ao repetir a
  sequência, esse aperto também conta como jogada.
- Se o módulo entrou sozinho no modo solo com o WiFi conectado, mas o broker
  fora do ar, o primeiro toque rápido pode não ser lido enquanto ele tenta
  reconectar. Segure o botão por cerca de 3 s.
