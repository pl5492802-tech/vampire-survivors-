SURVIVORS 360 - estilo Vampire Survivors para Xbox 360 (xsdk)

PUBLICAR NO GITHUB
1. Extraia a pasta survivors360 deste ZIP.
2. Crie um repositorio no GitHub.
3. Envie TODO o conteudo da pasta survivors360 para a raiz do repositorio, incluindo a pasta oculta .github/workflows.
4. Abra a aba Actions. O workflow "Gerar XEX" compila o projeto quando houver push ou ao executar manualmente.
5. Quando terminar, abra a execucao do workflow e baixe o artefato "Survivors-360".

O workflow gera default.xex e copia sprites.raw e title.raw. Se music.mp3 existir na raiz do repositorio, tambem gera music.raw; sem music.mp3 a compilacao continua sem musica.
Para executar no console, coloque default.xex, sprites.raw, title.raw e, se gerado, music.raw no local esperado pelo carregador.

ARQUIVOS PRINCIPAIS
- main.c, rede.c, rede.h: codigo do jogo e rede.
- sprites.raw e title.raw: atlas de sprites e tela inicial ja preparados.
- atlas_preview.png: visualizacao do atlas.
- *.png e prep_*.py: artes e scripts de preparacao dos sprites incluidos.
- .github/workflows/build.yml: compilacao automatica pelo GitHub Actions.

IMPORTANTE SOBRE O ESTADO
Este pacote contem o codigo-fonte e os recursos integrados ate a sequencia Mad Forest de 00:00 a 30:00. O workflow de compilacao esta configurado, mas este pacote ainda nao foi compilado nem testado em hardware Xbox 360.

Inimigos: o Morcego usa 12 quadros animados da imagem 121482.png (prep_morcego.py cola eles no sprites.raw, area x512 y640). Sem o sprites.raw volta a ser glifo.

Esqueleto: 8 quadros da imagem 121484.png (prep_esqueleto.py cola no sprites.raw; o atlas agora e 1024x1024, esqueleto em y=768).

Fantasma: 8 quadros da imagem 121481.png (prep_fantasma.py cola no sprites.raw, y=848; rode depois do prep_esqueleto.py).

Vampiro (inimigo comum no lugar do Zumbi): 8 quadros da imagem 121483.png (prep_vampiro.py, y=928; rode depois do prep_esqueleto.py).

Lobisomem (Brutamontes, o inimigo grande): 8 quadros da imagem 121487.png (prep_lobisomem.py, y=1008; o atlas cresce para 1024x1120; rode depois dos outros prep_*.py).

Zumbi (inimigo comum, divide o tipo 0 com o Vampiro): 8 quadros da imagem 121489.png (prep_zumbi.py, y=1088; o atlas agora e 1024x1184; rode depois do prep_lobisomem.py).

Golem de lama (divide o Brutamontes com o Lobisomem): 8 quadros da imagem 121490.png (prep_lama.py, y=1168; o atlas agora e 1024x1280; rode depois do prep_zumbi.py).

Mumia (divide o tipo Esqueleto): 8 quadros da imagem 121491.png (prep_mumia.py, y=1248; o atlas agora e 1024x1344; rode depois do prep_lama.py).

Personagens (12): Vampiro, Arqueiro, Mago, Cavaleiro, Cacadora, Ceifador, Esqueleto, Medico da Peste, Barbaro, Necromante, Bruxa, Anjo.
Na tela JOGAR, a selecao mostra os 12 retratos originais do jogo em uma grade de 6x2. Use esquerda/direita para trocar de heroi e cima/baixo para pular entre as duas linhas; A confirma/entra e START inicia a partida.

Controles: analogico esquerdo/direcional = mover | A = confirmar | START = pausar/comecar | BACK = sair

Coop local (1 a 4 jogadores, um por controle):
- No menu, cada controle aperta A para entrar (B sai da fila, menos o J1). START comeca.
- No meio da partida, quem nao esta jogando aperta A no seu controle para entrar.
- Cada jogador tem seu nivel, armas e passivas; o menu de nivel e do jogador que subiu.
- Se todos morrerem, fim de jogo. Um Frango (+) revive os aliados caidos.

Tela inicial: imagem de fundo (title.raw) com menu JOGAR / CONFIGURACOES / CONQUISTAS / SAIR (direcional + A). Configuracoes e Conquistas ainda mostram 'Em breve'. Sem o title.raw o jogo abre direto na fila de jogadores.

ONLINE (internet):
- O menu ONLINE permite entrar em uma sala por codigo de 6 digitos ou criar uma sala.
- Ao criar, compartilhe o codigo exibido com o outro jogador.
- Para entrar, selecione os seis digitos com esquerda/direita e altere com cima/baixo; A conecta.
- Transporte MQTT: broker.hivemq.com:1883. Nao exige IP ou porta manual.
- Depois de conectar, cada jogador escolhe o heroi (esquerda/direita) e aperta A para ficar PRONTO. Quando os dois estao prontos a partida comeca nos dois consoles. Quem criou a sala e o J1; quem entrou e o J2.
- Como funciona: os dois consoles rodam o mesmo jogo (mesma semente) e trocam so as entradas dos controles, quadro a quadro (lockstep, com atraso de 10 quadros). Se a internet atrasar, o jogo espera e mostra AGUARDANDO O OUTRO JOGADOR. A cada 2 segundos os consoles conferem se o estado e igual; se divergirem aparece um aviso na tela.
- Na partida online o save da campanha nao e usado nem apagado. START pausa para os dois.
- O transporte (perda de pacotes) foi testado no PC; o jogo online completo ainda nao foi testado em dois consoles reais.

Mantichana: 8 quadros de 80x80 da imagem mantichana.png (prep_mantichana.py, y=1344). O atlas passa a 1024x1424; rode prep_mantichana.py depois de prep_mumia.py. A Mantichana entra como uma terceira aparencia do inimigo grande (tipo 4), junto com Lobisomem e Golem de lama.

Venus (planta carnivora gigante): 8 quadros de 80x80 da imagem venus.png (prep_venus.py, y=1424). O atlas passa a 1024x1504; rode prep_venus.py depois de prep_mantichana.py. A Venus entra como quarta aparencia do inimigo grande (tipo 4), junto com Mantichana, Golem de lama e Lobisomem.

Ceifador (Morte Vermelha): 8 quadros de 80x80 da imagem reaper.png (prep_reaper.py, y=1504). O atlas passa a 1024x1584; rode prep_reaper.py depois de prep_venus.py. O Ceifador entra como quinta aparencia do inimigo grande (tipo 4), junto com Venus, Mantichana, Golem de lama e Lobisomem.

Ondas finais da Mad Forest implementadas no codigo:
- 21:00: invasao de plantas e Venus (inimigos grandes usando o conjunto de sprites Venus).
- 22:00: plantas e mumias gigantes.
- 23:00: muitas plantas e mumias gigantes.
- 24:00: plantas, mumias e reforco de elite representando a chefe Venus.
- 25:00: Venus, chefe gigante azul e parede de plantas (onda reforcada de Venus).
- 26:00: Venus e parede de plantas.
- 27:00: mumias, homens de lama e fantasmas; reforco de fantasmas aos 27:30.
- 28:00: morcegos gigantes e comuns (onda de morcegos).
- 29:00: grande enxame de morcegos; reforco aos 29:30.
- 30:00: os inimigos ativos sao removidos e surge o chefe Morte Vermelha.
As ondas finais substituem o spawn aleatorio normal de 21:00 ate 30:00.

Cronograma de ondas da Mad Forest (00:00-21:00): implementado em main.c.
A cada minuto, a tabela mad_forest_waves cria os grupos na ordem zumbi,
morcego, esqueleto, fantasma e inimigo grande/elite. O tipo grande (4) e a
representacao atual do projeto para homens de lama, lobisomens, mumias e chefes;
portanto esses nomes ainda compartilham a mesma classe visual/comportamental.
A parede de plantas e descrita no cronograma original, mas nao possui uma
entidade propria no jogo e nao foi criada como obstaculo separado.
21:00-29:59 seguem as ondas finais roteirizadas; aos 30:00 surge a Morte Vermelha.


MAPA MAD FOREST
- mapa.raw: textura top-down 3344x1882 em ARGB32 (BGRA).
- BACK (botao View/Back do controle): abre/fecha o mapa completo durante a partida.
- A camera acompanha o jogador sobre o mapa ampliado.
- Colisao (colisao.h): paredes, arcos, pilares, arvores secas e fonte bloqueiam jogadores e inimigos de chao (morcego e fantasma voam). A borda da floresta limita o jogador. Os objetos ficam em coordenadas do preview 1100x619 do mapa.


SISTEMA DE EVOLUCOES / FUSOES
Arma no nivel 8 + passivo compativel + baú apos 10 minutos = evolucao.
Elites podem soltar baus; o chefe final tambem solta um.
Receitas implementadas:
Varinha Magica + Tomo Rapido = Varinha Sagrada
Facas + Bracadeira = Mil Facas
Livro Sagrado + Feitico = Vesperas Santas
Alho + Coracao Vital = Devorador de Almas
Relampago + Duplicador = La Borra
Fogo + Espinafre = Bola de Fogo Infernal
Pentagrama + Coroa = Pentavolucao
Chicote + Coracao Vazio = Lagrima Sangrenta
Passivos adicionais: Bracadeira, Feitico, Duplicador e Coroa.
Observacao: sistema adaptado ao Survivors 360; nao foi compilado nem testado
em hardware Xbox 360 nesta geracao.

CORRECOES DE MONSTROS (spawn e visual)
- Cada monstro agora guarda a propria aparencia (campo variant) ao nascer, em vez de usar o numero do slot. Isso evita sprites trocando/aparecendo fora de hora.
- A aparencia respeita o minuto: Mumia so a partir de 17:00; Lobisomem so a partir de 12:00; Venus so a partir de 21:00 (antes disso, tipo grande = Mantichana/Lama).
- Spawn continuo: alem da onda de cada minuto, nasce 1 monstro a cada ~70 frames no inicio, diminuindo para ~28 frames (cerca de 50 a 120 por minuto). Usa somente os tipos do minuto atual. Limite de 170 monstros vivos para o spawn continuo.
- Ondas por minuto ~25% maiores.
- Monstros grandes tambem reaparecem na borda se ficarem a mais de 1500 px; ziguezague leve para nao empilharem no mesmo ponto.
- Anel de sprites da GPU de 4 para 16 blocos (1024 sprites): evita sprites piscando/sumindo quando ha muitos monstros na tela.
- Para ajustar a dificuldade: intervalo em update_play (70 - minute*2, minimo 28) e o limite alive_n < 170.


ICONES DA TELA DE NIVEL
- icones.png: 20 icones (grade 5x4). prep_icones.py cola no sprites.raw em y=1584 (celulas 80x80, 12 por linha); o atlas passa a 1024x1744. Rode depois de prep_reaper.py.
- Ordem: 0-7 armas, 8-18 passivos (mesma ordem do jogo), 19 Frango.

ALHO ANIMADO
- O Alho agora desenha tres aneis dourados concentricos com distorcao animada (cores mudam no nivel 7+ e na evolucao).


GEMAS DE XP
- Verde (comum): 1 XP, 80%. Azul (rara): 2 XP, 17%. Vermelha (lendaria): 5 XP, 3%.
- As chances de azul e vermelha sobem com a dificuldade (+0,6% e +0,3% por minuto de jogo).
- Inimigos grandes e o chefe largam o XP alto deles (gema vermelha).
- Sprites: gema_verde.png, gemas_vermelha_azul.png, frango_moeda.png; prep_gemas.py cola no sprites.raw em y=1744 (atlas 1024x1808). Rode depois de prep_icones.py.
- O Frango (cura) e a Moeda (bau/evolucao) usam os sprites novos no chao.


INVENTARIO (HUD)
- Jogador 1 no canto superior esquerdo; jogador 2 no superior direito (3 e 4 aparecem logo abaixo, esquerda/direita).
- Linha de cima: armas (max. 6). Linha de baixo: passivas (max. 6). Cada item ocupa 1 slot e mostra o nivel (EVO = evoluida).
- Itens no nivel maximo deixam de ser oferecidos; com 6 armas (ou 6 passivas) so as que ja tem continuam aparecendo na subida de nivel.
- Painel da direita: LV, moedas (baus/evolucoes coletados) e abates.
- hud_inventario.png + prep_hud.py colam a moldura no sprites.raw em y=1808 (atlas 1024x1936). Rode depois de prep_gemas.py.


SALVAMENTO AUTOMATICO
- O jogo grava a partida em game:/save.dat (mesma pasta do default.xex): sozinho a cada 20 s de jogo, ao pausar (START) e ao sair com BACK.
- Aparece "Jogo salvo" no canto inferior direito; se a gravacao falhar (pasta sem permissao de escrita), aparece "Falha ao salvar".
- Salva tudo da partida: tempo, abates, jogadores (nivel, XP, vida, armas, passivas, evolucoes, moedas), inimigos, gemas, tiros e a posicao de cada um.
- Para continuar: no menu principal aparece o botao CONTINUAR (so quando existe save); na selecao de heroi, aperte Y.
- O save e apagado ao morrer ou vencer. Iniciar um JOGAR novo nao apaga o save ate o proximo autosave.
- Se o arquivo estiver corrompido ou for de outra versao do jogo, ele e ignorado (cabecalho com versao, tamanhos e checksum).
- Se o save for feito durante a escolha de nivel, ao continuar voltam as opcoes de nivel.
- save.dat nao precisa ser copiado junto com o jogo; ele e criado na primeira gravacao.
- Ainda nao foi compilado nem testado em hardware Xbox 360.


LIVRO SAGRADO (BIBLIA) ANIMADO
- biblia.png (imagem 121919.png): 24 quadros do livro vermelho com cruz dourada (fechado, girando, de lado, abrindo, aberto). prep_biblia.py cola os quadros no sprites.raw em y=1936 (celulas 96x96, 10 por linha); o atlas passa a 1024x2224. Rode depois de prep_hud.py.
- No jogo, os livros que giram ao redor do heroi tocam a animacao fechado -> abre -> fecha em ida e volta, cada livro defasado dos outros. Sem o sprites.raw voltam a ser quadradinhos azuis.
- O icone da arma na tela de nivel e no inventario (icone 2) agora e o livro fechado vermelho.
- O dano e o raio de giro nao mudaram; so o visual.


CORRECAO: MANTICHANA INVISIVEL (ORDEM DE BYTES DO sprites.raw)
- A Mantichana (mantichana.png = imagem 121497.png) aparecia invisivel porque a faixa dela (y=1344..1424) estava gravada com os bytes dos pixels em ordem diferente do resto do atlas (A,R,G,B em vez de B,G,R,A). O jogo lia o canal azul como transparencia e o monstro sumia. O Ceifador (y=1504..1584) e as gemas/frango/moeda (y=1744..1808) tinham o mesmo defeito e tambem foram corrigidos.
- Causa: os scripts prep_*.py gravavam os pixels com a ordem de bytes do computador (little-endian) mas liam como big-endian, entao cada execucao invertia o arquivo inteiro.
- Agora todo o sprites.raw usa a mesma ordem: cada pixel 0xAARRGGBB gravado em little-endian (bytes B,G,R,A). Os scripts prep_mantichana, prep_venus, prep_reaper, prep_icones, prep_gemas, prep_hud e prep_biblia leem e gravam '<u4', entao rodar de novo nao inverte mais o atlas. Os scripts antigos (morcego, esqueleto, fantasma, vampiro, lobisomem, zumbi, lama, mumia) ainda usam '>u4': nao rode esses em cima do atlas atual sem conferir.
- Ainda nao foi compilado nem testado em hardware Xbox 360.

CORRECAO v9 (cores cinza/azul e personagens bugados): sprites.raw e mapa.raw estavam gravados em little-endian (bytes B,G,R,A), mas o Xbox 360 le em big-endian (como o title.raw). Os dois arquivos foram convertidos para big-endian (bytes A,R,G,B) e todos os prep_*.py agora leem/gravam '>u4'. Use sempre '>u4' em qualquer script novo.

CORRECAO v10 (online): ao digitar o codigo, a tela ficava em CONECTADO A SALA sem nunca iniciar. Agora ha escolha de heroi + PRONTO e a partida comeca sincronizada (rede.c ganhou o pacote de entradas em tempo real; main.c ganhou o lobby e o laco online).
