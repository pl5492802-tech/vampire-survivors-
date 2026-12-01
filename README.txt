SURVIVORS 360 - estilo Vampire Survivors para Xbox 360 (xsdk)

Subir no GitHub: main.c, sprite_shaders.h, sprite.vert, sprite.frag, sprites.raw, title.raw, CMakeLists.txt, music.mp3 e .github/workflows/build.yml.
O Actions gera default.xex, music.raw (a musica convertida do music.mp3) e sprites.raw.
Copie os TRES arquivos para a MESMA pasta no console (lidos de game:/music.raw e game:/sprites.raw e game:/title.raw).
Sem o music.raw o jogo roda sem musica; sem o sprites.raw os herois voltam a ser glifos.

Personagens (12): Vampiro, Arqueiro, Mago, Cavaleiro, Cacadora, Ceifador, Esqueleto, Medico da Peste, Barbaro, Necromante, Bruxa, Anjo.
No menu, esquerda/direita troca o personagem de cada controle.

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
- Esta integracao conecta os consoles na sala. A sincronizacao de todas as acoes durante a partida ainda precisa ser ligada ao loop de jogo; multiplayer completo ainda nao foi validado.
