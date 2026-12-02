# Grupo 2 — Senha Química (teclado 4x4)

Módulo da bomba em que o jogador descobre uma senha de 4 dígitos a partir de
símbolos da tabela periódica. Roda em um **TTGO T-Display (ESP32)** com um
**teclado matricial 4x4** e segue o protocolo da Central (RFC 001, README da
raiz).

Código completo e testes: https://github.com/NicholasZortea/Trabalho-final---IOT

## Como jogar

1. O display mostra símbolos de elementos químicos, por exemplo `Ne C B`.
2. A senha é a junção, em ordem, dos **números atômicos**:
   `Ne C B` → `10` `6` `5` → **`1065`**.
3. Digite os 4 dígitos; a senha é conferida automaticamente.
   - Certa: publica `SOLVED` e o módulo fica desarmado.
   - Errada: publica `ERROR` (strike) e o teclado trava por 3 s.

| Tecla | Função                                                        |
|-------|---------------------------------------------------------------|
| `0-9` | digita                                                        |
| `D`   | apaga o último dígito                                         |
| `*`   | apaga tudo                                                    |
| `#`   | sem Central: começa a partida / volta ao menu                 |
| `A`   | na nossa vez: envia nossa dica; fora da vez: mostra a última dica recebida |

Sem a Central o módulo também funciona sozinho (níveis, vidas e recorde).

## Nossa dica

Na nossa vez, `A` publica em `jogo/modulo/2/dica` (a Central sorteia quem
recebe), uma vez por partida:

```
Soma digitos: 12
```

É a soma dos 4 dígitos da senha: ajuda a conferir o palpite sem revelar
nenhum dígito. O `case 2` do `drawDica()` em `exemplos/exemplo_modulo.ino`
desenha essa dica (soma em fonte grande e o aviso para chamar quem está no
teclado).

## Tela fora da vez

Igual à do `exemplo_modulo.ino`: serial, grupo da vez, relógio, erros e
módulos resolvidos. Dica recebida aparece em tela cheia por 20 s, com as
telas próprias do G5 (radar) e do G6 (posições das bombas, até 3) portadas
do exemplo; depois fica resumida na tela da bomba.

## Tópicos MQTT

| Tópico                        | Direção | Uso                                   |
|-------------------------------|---------|---------------------------------------|
| `jogo/modulo/2/status`        | publica | `ONLINE` (retain), `OFFLINE` (LWT)    |
| `jogo/modulo/2/evento`        | publica | `SOLVED` / `ERROR`, só na nossa vez   |
| `jogo/modulo/2/dica`          | publica | nossa dica, destino sorteado          |
| `jogo/estado`                 | assina  | `START`, `RESET`, `VICTORY`, `DEFEAT` |
| `jogo/modulo/ativo`           | assina  | grupo da vez                          |
| `jogo/serial`                 | assina  | serial da bomba                       |
| `jogo/tempo`                  | assina  | segundos restantes                    |
| `jogo/erros`, `jogo/acertos`, `jogo/total` | assina | tela da bomba          |
| `jogo/modulo/2/dica/+`        | assina  | dicas recebidas                       |

## Hardware

| Teclado | GPIO           |
|---------|----------------|
| Linhas  | 13, 17, 21, 22 |
| Colunas | 25, 26, 27, 32 |

Display: o integrado do T-Display (ST7789, 135x240). Esquema em
[`docs/circuito.svg`](docs/circuito.svg).

## Bibliotecas

- Keypad (Mark Stanley)
- Adafruit ST7735 and ST7789 Library + Adafruit GFX
- PubSubClient (Nick O'Leary)
- Core ESP32 (Espressif): `WiFi` e `Preferences`

Placa na Arduino IDE: **LilyGo T-Display**. Abrir
`teclado_com_display/teclado_com_display.ino`.
