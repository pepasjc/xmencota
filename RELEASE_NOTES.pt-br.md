# X-Men: Children of the Atom Restored 1.1

Traz os finais do arcade, um modo Training e mais quadros da animação CPS2 cortada para o port restaurado
de PlayStation. Roda num PlayStation de 2 MB comum; usa 8 MB de RAM quando o emulador ou o MiSTer tem.

- Patcher: https://pepasjc.github.io/xmencota/ (ou o `xmencota-restored-patcher.html` deste release)
- Detalhes: [README](https://github.com/pepasjc/xmencota#readme)

## Mudanças na 1.1

- Os 13 finais do arcade e os créditos do arcade, com o som do arcade.
- TRAINING no menu do título: opções do boneco, gravação, comandos na tela, dano, frame data, hitboxes.
- Mais animação do arcade com 2 MB: 3.334 dos 4.423 quadros cortados para o jogador 1 e 2.758 para o
  jogador 2.
- Com 8 MB, os 4.423 quadros cortados para os dois jogadores, em todos os modos.
- O Sentinel tem quadros do arcade: todas as poses dele com 8 MB, 80 de 1.458 com 2 MB.
- As poses que o arcade segura por mais de 255 quadros agora duram o mesmo que no arcade.
- Novos botões padrão: Quadrado, Triângulo e R1 são socos; X, Círculo e R2 são chutes; L1 aperta os três
  socos e L2 os três chutes.
- A tela de título mostra a versão e o modo de RAM: `1.1 2MB` ou `1.1 8MB`.
- Num console de 8 MB, a opção 8MB MODE em EX OPTIONS (ON por padrão) em OFF roda o jogo de 2 MB. A escolha
  fica salva no memory card.

### Metamorphosis da Spiral

- **2 MB, Versus e Arcade:** a Metamorphosis completa do arcade, contra todos os lutadores. No Versus, lute
  no cenário do jogador 2. No Arcade, jogue no controle 1.
  Nessas lutas as vozes e os efeitos tocam numa taxa menor (8.000 Hz ou mais) para abrir espaço.
  Com a Spiral como jogador 1 contra o Sentinel o jogo fica mais lento nos momentos mais cheios.
- **2 MB, Training, Survival e Group Battle:** as imagens do port de PlayStation.
- **8 MB:** as imagens do port de PlayStation, em todos os modos.

### Correções

- O jogo podia travar na tela VS quando se apertava START.
- O quadro do Akuma na seleção de personagens fica vazio, como no arcade
  ([#2](https://github.com/pepasjc/xmencota/issues/2)).
- A tela do próximo adversário no Arcade mostra os dez rostos do arcade, sem a fileira dos personagens
  escondidos.
- Andar para a frente podia mostrar a animação de andar para trás quando o controle marcava as duas
  direções por um instante. Corrigido para os dois jogadores
  ([#5](https://github.com/pepasjc/xmencota/issues/5)).
- Uma leitura do disco que falha é tentada de novo durante o loading.
- O menu do memory card mostra NOT SAVED até o cartão confirmar a gravação.
- UNCANNY MASTER não é mais liberada depois de um continue.

### Problemas conhecidos

- Num PlayStation de 2 MB, as lutas contra o Sentinel podem ficar bem abaixo de 60 FPS. A correção está
  planejada para a 1.2.
- No XStation, a 1.0 podia parar depois da abertura ([#1](https://github.com/pepasjc/xmencota/issues/1)). A 1.1 muda o modo como
  a abertura libera o leitor de CD. Nenhum XStation confirmou a correção ainda.

## O que você precisa

Nenhum dado do jogo vem incluído. Você precisa dos seus próprios arquivos:

- **Disco:** X-Men: Children of the Atom (USA) (SLUS-00044), dump Redump. Qualquer um destes serve, e
  não precisa de programa para juntar as faixas:

  | Seus arquivos | Tamanho | SHA-1 |
  | --- | --- | --- |
  | Só a faixa 01 | 194.239.920 bytes | `d9f338a72183484fc96bcc643849c3a37fcb1bc0` |
  | Os 19 arquivos de faixa, ou a pasta deles | | cada faixa é conferida |
  | Um `.bin` com as 19 faixas | 532.198.800 bytes | `ef5e633f0f360d31ce610de54035ad436dfc83fd` |

- **Romset do arcade:** CPS2 `xmcota.zip` (MAME / FBNeo, Euro 950331). Os nomes dos arquivos não
  importam (conferidos por CRC-32). Um zip clone só funciona junto com o `xmcota.zip` pai.

## Como aplicar

1. Abra a página do patcher num navegador de computador (de 2 a 3 GB de memória livre). Nada é
   enviado.
2. Escolha o disco e o `xmcota.zip`. A montagem leva de 2 a 4 minutos.
3. Baixe o resultado:
   - Com arquivos de faixa: um `.bin` novo da faixa 01 e um `.cue`. Coloque os dois ao lado dos seus
     arquivos originais das faixas 02 a 19 e abra o `.cue` novo. As faixas de áudio não mudam.
   - Com um `.bin` só, ou com os 19 arquivos de faixa: um `.bin` com `.cue`, e o `.cu2` para um PSIO.

Resultado: `X-Men - Children of the Atom (USA) [Restored v1.1].bin` / `.cue` / `.cu2`

- Tamanho: 658.164.864 bytes
- SHA-1: `dd58809792487e389eef3e0a4711d4d19f9ada9c`
- Track 01: SHA-1 `41cab79d016514eb6bb076456f179444261578e4`

A página confere o resultado com esses hashes. Os saves do memory card da 1.0 continuam valendo.

## Onde roda

A 1.1 ainda não foi testada em PS2, PS3, PSP e PS Vita.

- **PS1** (PSIO), **MiSTer**, **emuladores** (SwanStation, DuckStation, Beetle PSX). Para o modo 8 MB,
  ligue a opção de 8 MB de RAM do emulador.
- **PS2** (POPStarter / OPL) e **PS3** (webMAN): não precisa de `CHEATS.TXT`. Conquistas e saves no
  memory card ficam desligados nesses consoles, e passa o vídeo de abertura original.
- **PSP / PS Vita** (Adrenaline): EBOOT de PS1, feito por exemplo com o pop-fe.

Sem afiliação ou aprovação da Capcom, Marvel ou Acclaim.
