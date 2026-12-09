# X-Men: Children of the Atom Restored 1.0

Lançado em 9 de dezembro de 2026.

X-Men: Children of the Atom abriu a série Marvel e VS da Capcom, e o port de PlayStation de 1998, feito
pela Probe (Acclaim), foi a pior versão caseira. Para os lutadores caberem em 2 MB de RAM, a Probe cortou
milhares de quadros de animação; as lutas levam uns 16 segundos para carregar e rodam bem abaixo de 60
quadros por segundo; os modos extras do Saturn ficaram de fora. O Restored 1.0 resolve isso num
PlayStation de 2 MB comum, e aproveita a expansão de 8 MB quando o emulador ou o MiSTer tem.

Vídeo: https://youtu.be/Nm4XG9-uP2k

Patcher: https://pepasjc.github.io/xmencota/

## O que muda em relação ao disco de 1998

### Animação do arcade de volta

- **2.401 quadros do CPS2 restaurados para o jogador 1 e 1.564 para o jogador 2**, dos 4.423 que a
  Probe cortou dos 12 lutadores normais. A área do jogador 2 na RAM é menor, por isso ele recebe menos.
- Os quadros são convertidos do **seu próprio set do arcade (CPS2)** na hora de montar a imagem, e
  guardados num codec de sprites novo (DSM1), que um decodificador instalado no jogo lê um tile 16x16
  por vez.
- **EX OPTIONS → ARCADE FRAMES ON / OFF** volta para os quadros de 1998 (a partir da próxima luta).

### Até 60 FPS

Quadros por segundo em lutas do VERSUS, 25 segundos de jogo roteirizado no SwanStation, 2 MB quando não
indicado:

| Luta | Disco de 1998 | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| Wolverine vs Storm | 37,1 | **59,5** | 59,7 |
| Cyclops vs Colossus | 38,4 | **59,8** | 59,8 |
| Juggernaut vs Spiral | 44,9 | **58,6** | 59,7 |
| Silver Samurai vs Sentinel | 27,5 | **57,8** | 57,0 |
| Cyclops vs Sentinel, Hyper X sem parar | 28,6 | **55,8** | 57,1 |

Como: uma tabela hash no lugar da tabela de cache de tiles da Probe, um decodificador que já escreve os
pixels na ordem do PS1, um conversor de paletas que pula as que não mudaram, envio mais rápido de
primitivas para a GPU e, em 2 MB, "correr atrás do DMA": a lista de desenho do próximo quadro é montada
logo atrás da GPU enquanto ela ainda lê a do quadro atual, em vez de esperar ela terminar. Só isso levou
a luta mais pesada contra o Sentinel de 41,5 para 58,0 FPS em 2 MB.

### Carrega mais rápido que o original, mesmo em 2 MB

VERSUS, Wolverine vs Storm, as mesmas escolhas roteirizadas em cada versão (SwanStation):

| | Disco de 1998 | Restored 2 MB | Restored 8 MB |
|---|---:|---:|---:|
| PRESS START → seleção de lutadores | 7,56 s | 7,31 s | **1,50 s** |
| Lutadores escolhidos → luta | 16,50 s | 15,15 s | 13,02 s |
| Revanche: escolhidos → luta | 16,50 s | 15,13 s | **6,90 s** |

O disco restaurado lê mais dados que o original (lutadores e bancos de voz maiores) e mesmo assim carrega
mais rápido: as buscas repetidas de diretório e as esperas forçadas saíram do carregador de CD, e os
bancos de som vão para o chip de som por DMA, e não mais de 64 em 64 bytes.

### Modo 8 MB

Num emulador ou MiSTer configurado com 8 MB de RAM, a tela-título mostra **8MB RAM**. Menus, telas e
cenários ficam na memória (comprimidos), os lutadores continuam na memória entre uma luta e outra, e os
tiles de cada lutador são decodificados uma vez só. Os menus abrem na hora e a revanche carrega em uns 7
segundos. Num console de 2 MB comum a mesma imagem roda como a versão de 2 MB.

### A abertura do arcade, refeita

A abertura do modo de demonstração do arcade/Saturn passa depois do logo da Capcom: 17 cenas, 20,5
segundos a 60 FPS, desenhadas pela GPU do PlayStation, com música. START, X ou O pulam.

### Vozes melhores

94 vozes e efeitos foram trocados por versões tiradas da ROM de som QSound do arcade, a até 22.050 Hz (as
do port tinham qualidade menor). Também saem do seu set do arcade.

### Modos e opções novos

- **Survival** e **Group Battle**, inspirados na versão de Saturn. Survival: lutas de um round em
  sequência, a vida passa para a próxima com uma pequena recuperação, e o recorde fica salvo. Group
  Battle: 1P contra CPU ou 1P contra 2P, times de até 5, escolhidos à mão ou no AUTO.
- **Juggernaut, Magneto e Akuma** numa nova terceira linha da seleção de personagens, para os dois jogadores, no
  Arcade e no Versus (EX OPTIONS → HIDDEN CHARACTERS).
- **ARCADE AI: FAIR** (o padrão) faz a CPU reagir menos nas primeiras fases do Arcade e do Survival,
  subindo fase a fase; as dificuldades HARD e HARDEST e o ARCADE AI: ARCADE mantêm a IA da Capcom como
  ela é.
- **EX OPTIONS** no menu do título: ARCADE FRAMES, HIDDEN CHARACTERS, ARCADE AI, INFINITE X-POWER,
  ACHIEVEMENT POPUP, FPS METER. Fica salvo no memory card.
- **40 conquistas embutidas, valendo 600 pontos**, com aviso na tela ao desbloquear e uma página
  ACHIEVEMENTS no menu do título, salvas no memory card. Só desbloqueiam em partidas de verdade (não na
  demonstração, nem com INFINITE X-POWER ligado).
- O menu do título agora tem sete itens: ARCADE MODE, VERSUS MODE, SURVIVAL MODE, GROUP BATTLE,
  ACHIEVEMENTS, EX OPTIONS, OPTIONS. As telas da Acclaim, da Probe e do aviso legal são puladas.

### Correções de bugs

- **Leitor de sprites:** uma leitura de byte com sinal (`lb`) onde devia ser sem sinal (`lbu`) estragava
  partes de sprite com mais de 8 tiles de altura; corrigido nos três caminhos do descritor.
- **ARCADE FRAMES OFF travava a luta no ROUND 1** quando o jogador 2 usava um lutador: o BIN do jogador 2
  tem a sua própria organização de quadros, e agora ganha a sua própria tabela.
- **NOW LOADING** aparecia por cima do menu novo quando um carregamento começava pelo título; ali ele
  desceu para baixo do menu (e no modo 8 MB nem aparece).
- **INFINITE X-POWER / X-POWER OVERDRIVE** passavam a barra um ponto além do máximo real (142): os
  Hyper X ficavam bloqueados e a aura do Magneto entrava em loop até o jogo ficar sem objetos.
  Corrigido.
- **Um travamento quando a lista de desenho enchia** com um sprite espelhado em seguida: um desvio
  estava no delay slot de outro desvio no código de sprites. Corrigido, e o build agora verifica isso em
  todos os arquivos assembly.

## Como obter

Nenhum dado do jogo vem junto. Você monta a imagem a partir do seu disco e do seu set do arcade com o
patcher no navegador: https://pepasjc.github.io/xmencota/, ou com o `xmencota-restored-patcher.html` anexado
a este lançamento (a mesma página num arquivo só). Ele roda no seu computador e nada é enviado para fora.

Você precisa de:

- **O disco:** X-Men: Children of the Atom (USA) (SLUS-00044), um dump do Redump: o `.bin` com as 19
  faixas num arquivo só, 532.198.800 bytes, SHA-1 `ef5e633f0f360d31ce610de54035ad436dfc83fd`. O dump do
  Redump com as faixas separadas precisa ser juntado num `.bin` único antes. Um `.iso`, outro lançamento
  ou uma imagem já modificada é recusado, com o motivo.
- **O set do arcade:** `xmcota.zip` do CPS2 (MAME / FBNeo, Euro 950331). Os 20 arquivos dele são
  reconhecidos por CRC-32 e tamanho, então os nomes não importam. Um zip de clone (como o `xmcotau`) só
  funciona junto com o `xmcota.zip` pai.

Abra a página do patcher, escolha os dois arquivos e baixe o `.bin` e o `.cue`. Precisa de um navegador
de computador com cerca de 1 GB de memória livre; leva cerca de um minuto e meio.

O resultado é `X-Men - Children of the Atom (USA) [Restored v1.0].bin` / `.cue`, uma imagem só para
consoles de 2 MB e de 8 MB. A página confere com o lançamento: SHA-1
`ba4b97786e7f5d3f9563d8893ee407215c1a1120` (541.185.792 bytes).

Um builder de linha de comando que gera a mesma imagem vai ser publicado junto com o pepa-tools, o
conjunto de ferramentas em que ele se baseia.

## Compatibilidade

- **Emuladores:** verificado pelos testes automáticos do projeto no SwanStation (2 MB e 8 MB) e no
  Beetle PSX (2 MB). O DuckStation deve se comportar como o SwanStation (mesma família de emuladores),
  mas não está nos testes automáticos. O modo 8 MB precisa de uma opção do emulador como "Enable 8MB
  RAM" (SwanStation, DuckStation) ou de um MiSTer configurado para isso.
- **MiSTer:** boot, título e demonstração foram conferidos durante o desenvolvimento.
- **PS1 de verdade:** a imagem final foi testada num PS1 com PSIO.
- **PS2 (POPStarter / OPL):** testado, roda sem nenhum `CHEATS.TXT` (veja abaixo). No PS2 toca o
  vídeo de abertura original do disco no lugar da abertura restaurada.
- **PS3 (webMAN, PSX ISO):** testado, roda com o mesmo perfil seguro do POPS no PS2 (veja abaixo),
  sem linhas pretas nas lutas. Um PS2 rodando o disco no modo PS1 usa o mesmo perfil.
- **PSP / PS Vita (Adrenaline):** testado como EBOOT de PS1 (por exemplo feito com o pop-fe, que
  converte o áudio de CD para ATRAC3) num PS Vita: tudo funciona (conquistas, saves, abertura restaurada).

## PS2 (POPStarter / OPL) e PS3

- O POPS do PS2 não precisa de `CHEATS.TXT`. O zip do release ainda traz um em `PS2 OPL/` (duas
  linhas, `$SAFEMODE` e `$COMPATIBILITY_0x04`); dá para colocá-lo (nome em maiúsculas) na pasta do jogo
  no POPStarter, `POPS/<nome do VCD sem .VCD>/`, mas é opcional. (O jogo original termina cada quadro
  com uma corrida que o POPS perde sem `$COMPATIBILITY_0x04`: menu preto e imagem piscando. Esta imagem
  corrige essa corrida, em todos os consoles.)
- A imagem detecta ao iniciar o POPS do PS2 e o modo PS1 de um PS2 ou PS3 (pela data da BIOS) e
  desliga o que esses aparelhos não aguentam bem ou que não tem uso lá: conquistas (sem verificação,
  sem aviso de desbloqueio; a página ACHIEVEMENTS diz NOT AVAILABLE ON PS2/PS3), gravação no memory card (as EX OPTIONS funcionam, mas não são salvas) e três das otimizações
  de 2 MB, trocadas pelo código original do jogo (a troca de tela, a ordem de desenhar e esperar a GPU
  e o envio dos gráficos). Os quadros restaurados, o modo 60 FPS, os personagens escondidos, Survival e
  Group Battle continuam ligados. O medidor de FPS (EX OPTIONS) continua disponível.
- A abertura é o vídeo de abertura original do disco: a abertura restaurada roda em câmera lenta no
  POPS.
- No PS3 não é preciso configurar nada: a imagem escolhe esse perfil sozinha. Testado com webMAN
  (PSX ISO): sem linhas pretas nas lutas.
- Conhecido no POPS do PS2: linhas pretas de vez em quando nas lutas, como no jogo original no POPS.
  Sem lentidão.

## Problemas conhecidos

- Os Hyper X nas lutas contra o Sentinel ainda caem abaixo de 60 FPS em 2 MB de vez em quando (média de
  55,8 FPS no teste acima).
- O jogador 2 tem menos quadros restaurados que o jogador 1 (1.564 contra 2.401); o Sentinel usa os
  quadros do port.
- Alguns arquivos que cresceram (alguns lutadores, os bancos de som deles, a tela de seleção) agora
  ficam depois dos vídeos no disco, então carregá-los custa uma busca mais longa. No geral, carrega mais
  rápido que o original mesmo assim.
- Com 8 MB, o boot até a tela-título demora mais (51,3 s contra 41,5 s em 2 MB no teste acima, contando
  desde que o console liga), porque os menus e cenários são carregados para a memória nessa hora.

Como tudo funciona (em inglês): [docs/patch.md](https://github.com/pepasjc/xmencota/blob/main/docs/patch.md) e
[docs/architecture.md](https://github.com/pepasjc/xmencota/blob/main/docs/architecture.md).

Sem afiliação com a Capcom, a Marvel ou a Acclaim, nem endosso delas. O patch não contém dados do jogo.
