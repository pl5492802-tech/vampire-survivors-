// System Link: partidas pela rede local, em UDP. Internet: os mesmos pacotes, repassados por MQTT.
// Um console cria a partida e responde as buscas; o outro procura (broadcast), escolhe e entra.
// Depois so trafegam as jogadas: o jogo e deterministico (mesma semente, mesmas acoes na mesma
// ordem), entao os dois lados chegam sempre ao mesmo estado.
// Uma thread propria fica lendo o socket (recvfrom bloqueante); o laco do jogo nunca espera a rede.
#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

#include "rede.h"

#ifdef REDE_PC
#include <pthread.h>
#include <stdlib.h>
#include <sys/random.h>
#define LOG(t) fprintf(stderr, "%s\n", (t))
#else
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"
#define LOG(t) xsdk_log_write(t)
#endif

enum {
    VERSAO = 1, CAB = 6,                          /* "BKSL", versao, tipo */
    T_BUSCA = 1, T_ANUNCIO, T_ENTRAR, T_ACEITO, T_RECUSA, T_ACAO, T_ACK, T_PING, T_SAIR, T_ENTRADA,
    IN_ANEL = 256, IN_JANELA = 8, HASH_N = 8,
    MAX_PARTIDAS = 8, RX_ANEL = 32, RX_MAX = 64, FILA = 16, MSG_ANEL = 8,
    /* tempos em quadros (60 por segundo) */
    BUSCA_CADA = 60, PARTIDA_VALE = 240, ENTRAR_CADA = 30, ENTRAR_LIMITE = 300,
    REENVIO = 12, PING_CADA = 30, SILENCIO = 300,
    /* pela internet o caminho e mais longo: prazos maiores */
    NET_REENVIO = 120, NET_PING_CADA = 90, NET_SILENCIO = 900, NET_ENTRAR_CADA = 60,
    NET_ENTRAR_LIMITE = 900, NET_PARTIDA_VALE = 600, NET_BUSCA_LIMITE = 1200,
    NET_SAIDA = 32, MQTT_BUF = 512,
};

/* servidor publico de testes: os dois consoles precisam usar o mesmo */
#define SERVIDOR "broker.hivemq.com"
#define SERVIDOR_PORTA "1883"
#define TOPICO "bkroleta-x360/v1/sala/"

typedef struct { uint8_t b[RX_MAX]; int n; uint32_t ip; uint16_t porta; } Pacote;
typedef struct { uint16_t seq; uint8_t tipo, acao, slot; uint32_t seed; } Envio;
typedef struct { RedePartida p; uint32_t visto; } Achada;

static Pacote anel[RX_ANEL];                      /* escrito pela thread, lido pelo jogo */
static volatile uint32_t escrita, leitura;
static volatile int rx_morto;

static int sock = -1, thread_ativa;
static char falha_txt[64] = "Não foi possível abrir a rede.";
static uint16_t minha_porta;
static int estado = R_FECHADO, erro;
static uint32_t agora, sala_id, seed_jogo;
static uint32_t peer_ip, peer_sala;
static uint16_t peer_porta;
static uint32_t t_busca, t_entrar, t_ping, ultimo_rx;
static uint32_t alvo_ip = 0xFFFFFFFFu;            /* para onde vai a busca: broadcast, em geral */
static uint16_t alvo_porta = REDE_PORTA;

static Achada achadas[MAX_PARTIDAS];
static int n_achadas;

static Envio fila[FILA];                          /* jogadas ainda nao confirmadas */
static int fila_ini, fila_n, fila_t;
static uint16_t tx_seq, rx_esperado;
static RedeMsg msgs[MSG_ANEL];                    /* jogadas recebidas, em ordem */
static int msg_ini, msg_n;

/* ---- partida em tempo real: os dois consoles trocam as entradas dos controles, quadro a quadro ---- */
static int sou_host;
static int in_ativo;
static RedeEntrada in_loc[IN_ANEL], in_par[IN_ANEL];
static uint32_t in_loc_n;                         /* quadros locais ja gerados */
static uint32_t in_par_n;                         /* quadros do outro ja recebidos, sem falhas */
static uint32_t in_par_ack;                       /* quantos quadros nossos o outro ja tem */
typedef struct { uint32_t q, h; int ok; } HashQ;
static HashQ hash_loc[HASH_N], hash_par[HASH_N];
static uint32_t hash_ultimo_q, hash_ultimo_h;
static int hash_tem, desync;

#ifdef REDE_PC
static int perda_pct;
static uint32_t xs = 2463534242u;
static uint32_t xorshift(void) { xs ^= xs << 13; xs ^= xs >> 17; xs ^= xs << 5; return xs; }
void rede_teste_perda(int p) { perda_pct = p; }
#endif

/* ---- internet: o jogo e a thread da internet conversam por dois aneis ---- */
typedef struct { uint8_t b[RX_MAX]; int n; uint32_t destino, geracao; } Saida;
static Pacote net_in[RX_ANEL];                    /* escrito pela thread, lido pelo jogo */
static volatile uint32_t ni_escrita, ni_leitura;
static Saida net_out[NET_SAIDA];                  /* escrito pelo jogo, lido pela thread */
static volatile uint32_t no_escrita, no_leitura;
static volatile uint32_t net_sala, net_geracao;   /* sala pedida (0 = nenhuma) */
static volatile uint32_t net_pronta, net_caiu;    /* geracao que conectou / que falhou */
static int online, net_thread_ativa;
static uint32_t meu_id, t_procura;
static const char *servidor = SERVIDOR, *servidor_porta = SERVIDOR_PORTA;
#ifdef REDE_PC
void rede_teste_servidor(const char *n, const char *p) { servidor = n; servidor_porta = p; }
#endif

/* host <-> rede; o console e big-endian, o PC dos testes nao */
static uint16_t h16(uint16_t v)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return (uint16_t)(v << 8 | v >> 8);
#else
    return v;
#endif
}

static uint32_t h32(uint32_t v)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return v >> 24 | (v >> 8 & 0xFF00u) | (v << 8 & 0xFF0000u) | v << 24;
#else
    return v;
#endif
}

/* dentro dos pacotes: sempre big-endian, byte a byte */
static void p16(uint8_t *b, uint16_t v) { b[0] = (uint8_t)(v >> 8); b[1] = (uint8_t)v; }
static void p32(uint8_t *b, uint32_t v) { p16(b, (uint16_t)(v >> 16)); p16(b + 2, (uint16_t)v); }
static uint16_t g16(const uint8_t *b) { return (uint16_t)(b[0] << 8 | b[1]); }
static uint32_t g32(const uint8_t *b) { return (uint32_t)g16(b) << 16 | g16(b + 2); }

static int cabecalho(uint8_t *b, int tipo)
{
    b[0] = 'B'; b[1] = 'K'; b[2] = 'S'; b[3] = 'L'; b[4] = VERSAO; b[5] = (uint8_t)tipo;
    return CAB;
}

static void enviar_para(uint32_t ip, uint16_t porta, const uint8_t *b, int n)
{
    if (!online && sock < 0) return;
#ifdef REDE_PC
    if (perda_pct && (int)(xorshift() % 100) < perda_pct) return;
#endif
    if (online) {                                 /* pela internet, "ip" e o id do outro console */
        uint32_t prox = (no_escrita + 1) % NET_SAIDA;
        if (prox == no_leitura || n > RX_MAX) return;     /* cheio: o reenvio cobre */
        Saida *s = &net_out[no_escrita];
        memcpy(s->b, b, (size_t)n);
        s->n = n; s->destino = ip; s->geracao = net_geracao;
        __sync_synchronize();
        no_escrita = prox;
        return;
    }
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = h16(porta);
    a.sin_addr.s_addr = h32(ip);
    (void)sendto(sock, b, (size_t)n, 0, (struct sockaddr *)&a, sizeof a);
}

static void enviar_par(const uint8_t *b, int n) { enviar_para(peer_ip, peer_porta, b, n); }

/* ---- thread de leitura ---- */

static uint32_t receptor(void *contexto)
{
    (void)contexto;
    int falhas = 0;
    for (;;) {
        uint8_t b[RX_MAX];
        struct sockaddr_in de;
        socklen_t tam = sizeof de;
        int r = (int)recvfrom(sock, b, sizeof b, 0, (struct sockaddr *)&de, &tam);
        if (r < CAB) {
            if (r < 0 && ++falhas > 200) { rx_morto = 1; return 0; }
            continue;
        }
        falhas = 0;
#ifdef REDE_PC
        if (perda_pct && (int)(xorshift() % 100) < perda_pct) continue;
#endif
        if (b[0] != 'B' || b[1] != 'K' || b[2] != 'S' || b[3] != 'L' || b[4] != VERSAO) continue;
        uint32_t prox = (escrita + 1) % RX_ANEL;
        if (prox == leitura) continue;                    /* anel cheio: descarta */
        Pacote *p = &anel[escrita];
        memcpy(p->b, b, (size_t)r);
        p->n = r;
        p->ip = h32(de.sin_addr.s_addr);
        p->porta = h16(de.sin_port);
        __sync_synchronize();
        escrita = prox;
    }
}

/* ---- thread da internet: MQTT 3.1.1 sobre TCP, so com QoS 0 ---- */

static void dormir(int ms)
{
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&t, 0);
}

static uint32_t segundos(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)t.tv_sec;
}

static int mandar_tudo(int s, const uint8_t *b, int n)
{
    while (n > 0) {
#ifdef REDE_PC
        int r = (int)send(s, b, (size_t)n, MSG_NOSIGNAL);
#else
        int r = (int)send(s, b, (size_t)n, 0);
#endif
        if (r <= 0) return 0;
        b += r; n -= r;
    }
    return 1;
}

/* pacote MQTT curto: tipo, tamanho (1 ou 2 bytes), corpo */
static int mqtt_mandar(int s, int tipo, const uint8_t *corpo, int n)
{
    uint8_t b[160];
    int i = 0;
    if (n > (int)sizeof b - 3) return 0;
    b[i++] = (uint8_t)tipo;
    if (n >= 128) { b[i++] = (uint8_t)(n % 128 | 128); b[i++] = (uint8_t)(n / 128); }
    else b[i++] = (uint8_t)n;
    if (n) memcpy(b + i, corpo, (size_t)n);
    return mandar_tudo(s, b, i + n);
}

static int por_texto(uint8_t *b, const char *t)
{
    int n = (int)strlen(t);
    p16(b, (uint16_t)n);
    memcpy(b + 2, t, (size_t)n);
    return n + 2;
}

static void net_falhou(uint32_t ger, const char *etapa)
{
    if (ger != net_geracao) return;
    snprintf(falha_txt, sizeof falha_txt, "Internet: %s (erro %d)", etapa, errno);
    LOG(falha_txt);
    __sync_synchronize();
    net_caiu = ger;
}

/* mensagem da sala: [de 4][para 4][pacote do jogo] */
static void net_chegou(const uint8_t *d, int n, uint32_t ger)
{
    if (n < 8 + CAB || n > 8 + RX_MAX || ger != net_geracao) return;
    uint32_t de = g32(d), para = g32(d + 4);
    if (de == meu_id || (para != meu_id && para != 0xFFFFFFFFu)) return;
    d += 8; n -= 8;
    if (d[0] != 'B' || d[1] != 'K' || d[2] != 'S' || d[3] != 'L' || d[4] != VERSAO) return;
#ifdef REDE_PC
    if (perda_pct && (int)(xorshift() % 100) < perda_pct) return;
#endif
    uint32_t prox = (ni_escrita + 1) % RX_ANEL;
    if (prox == ni_leitura) return;
    Pacote *p = &net_in[ni_escrita];
    memcpy(p->b, d, (size_t)n);
    p->n = n; p->ip = de; p->porta = 0;
    __sync_synchronize();
    ni_escrita = prox;
}

/* uma conexao inteira, do comeco ate a sala mudar ou algo falhar */
static void net_sessao(uint32_t sala, uint32_t ger)
{
    struct addrinfo dica, *achou = 0;
    memset(&dica, 0, sizeof dica);
    dica.ai_family = AF_INET;
    dica.ai_socktype = SOCK_STREAM;
    errno = 0;
    if (getaddrinfo(servidor, servidor_porta, &dica, &achou) != 0 || !achou) {
        net_falhou(ger, "servidor nao encontrado");
        return;
    }
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { net_falhou(ger, "socket falhou"); freeaddrinfo(achou); return; }
    struct timeval prazo = { 8, 0 };
    (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &prazo, sizeof prazo);
    int r = connect(s, achou->ai_addr, achou->ai_addrlen);
    freeaddrinfo(achou);
    if (r < 0) { net_falhou(ger, "sem conexao"); close(s); return; }

    char topico[48], id[24];
    snprintf(topico, sizeof topico, TOPICO "%06u", (unsigned)sala);
    snprintf(id, sizeof id, "bk%08X", (unsigned)meu_id);

    uint8_t c[128];
    int n = por_texto(c, "MQTT");
    c[n++] = 4; c[n++] = 2;                       /* versao 3.1.1, sessao limpa */
    p16(c + n, 60); n += 2;                       /* keep-alive */
    n += por_texto(c + n, id);
    if (!mqtt_mandar(s, 0x10, c, n)) { net_falhou(ger, "envio falhou"); close(s); return; }

    uint8_t rx[MQTT_BUF];
    int tem = 0, pular = 0, pronta = 0;
    uint32_t inicio = segundos(), ultimo_rx = inicio, ultimo_ping = inicio;

    for (;;) {
        int saindo = ger != net_geracao;
        while (no_leitura != no_escrita) {        /* o que o jogo pediu para enviar */
            __sync_synchronize();
            Saida *q = &net_out[no_leitura];
            if ((int32_t)(q->geracao - ger) > 0) break;   /* ja e da proxima sala */
            if (q->geracao == ger && !pronta) break;
            if (q->geracao == ger) {
                int m = por_texto(c, topico);
                p32(c + m, meu_id); p32(c + m + 4, q->destino);
                memcpy(c + m + 8, q->b, (size_t)q->n);
                if (!mqtt_mandar(s, 0x30, c, m + 8 + q->n)) {
                    net_falhou(ger, "envio falhou"); close(s); return;
                }
            }
            __sync_synchronize();
            no_leitura = (no_leitura + 1) % NET_SAIDA;
        }
        if (saindo) break;

        uint32_t t = segundos();
        if (!pronta && t - inicio > 15) { net_falhou(ger, "servidor nao respondeu"); break; }
        if (pronta && t - ultimo_rx > 50) { net_falhou(ger, "servidor parou"); break; }
        if (pronta && t - ultimo_ping >= 20) { (void)mqtt_mandar(s, 0xC0, 0, 0); ultimo_ping = t; }

        struct pollfd pf = { s, POLLIN, 0 };
        if (poll(&pf, 1, 10) <= 0) continue;
        r = (int)recv(s, rx + tem, (size_t)(MQTT_BUF - tem), 0);
        if (r <= 0) { net_falhou(ger, "conexao fechada"); break; }
        tem += r;
        ultimo_rx = t;

        for (;;) {                                /* separa os pacotes MQTT do fluxo */
            if (pular) {
                int k = pular < tem ? pular : tem;
                memmove(rx, rx + k, (size_t)(tem - k));
                tem -= k; pular -= k;
                if (pular) break;
            }
            int cab = 1, tam = 0, mult = 1, completo = 0;
            while (cab < tem && cab <= 4) {
                uint8_t x = rx[cab++];
                tam += (x & 127) * mult;
                mult *= 128;
                if (!(x & 128)) { completo = 1; break; }
            }
            if (!completo) break;
            if (cab + tam > MQTT_BUF) { pular = cab + tam; continue; }   /* grande demais: nao e nosso */
            if (tem < cab + tam) break;
            const uint8_t *d = rx + cab;
            int tipo = rx[0] >> 4;
            if (tipo == 2) {                      /* CONNACK */
                if (tam < 2 || d[1] != 0) { net_falhou(ger, "servidor recusou"); close(s); return; }
                p16(c, 1);
                int m = 2 + por_texto(c + 2, topico);
                c[m++] = 0;
                (void)mqtt_mandar(s, 0x82, c, m);
            } else if (tipo == 9) {               /* SUBACK */
                if (tam < 3 || d[2] == 0x80) { net_falhou(ger, "sala recusada"); close(s); return; }
                pronta = 1;
                net_pronta = ger;
            } else if (tipo == 3 && !(rx[0] & 6) && tam >= 2) {   /* PUBLISH */
                int lt = g16(d);
                if (2 + lt <= tam) net_chegou(d + 2 + lt, tam - 2 - lt, ger);
            }
            memmove(rx, rx + cab + tam, (size_t)(tem - cab - tam));
            tem -= cab + tam;
        }
    }
    (void)mqtt_mandar(s, 0xE0, 0, 0);             /* DISCONNECT */
    close(s);
}

static uint32_t internet(void *contexto)
{
    (void)contexto;
    uint32_t feita = 0;
    for (;;) {
        uint32_t ger = net_geracao;
        __sync_synchronize();
        uint32_t sala = net_sala;
        if (ger != feita && sala) {
            feita = ger;
            net_sessao(sala, ger);
        } else dormir(20);
    }
    return 0;
}

#ifdef REDE_PC
static pthread_t th;
static void *receptor_pc(void *c) { receptor(c); return 0; }
static int abrir_thread(void) { return pthread_create(&th, 0, receptor_pc, 0) == 0; }
static pthread_t th_net;
static void *internet_pc(void *c) { internet(c); return 0; }
static int abrir_internet(void) { return pthread_create(&th_net, 0, internet_pc, 0) == 0; }
#else
static HANDLE th;
static int abrir_thread(void) { return NT_SUCCESS(xsdk_thread_create_on(&th, 64 * 1024, receptor, 0, 5)); }
static HANDLE th_net;
static int abrir_internet(void) { return NT_SUCCESS(xsdk_thread_create_on(&th_net, 64 * 1024, internet, 0, 5)); }
#endif

static int ler_pacote(Pacote *p)
{
    if (online) {
        if (ni_leitura == ni_escrita) return 0;
        __sync_synchronize();
        *p = net_in[ni_leitura];
        __sync_synchronize();
        ni_leitura = (ni_leitura + 1) % RX_ANEL;
        return 1;
    }
    if (leitura == escrita) return 0;
    __sync_synchronize();
    *p = anel[leitura];
    __sync_synchronize();
    leitura = (leitura + 1) % RX_ANEL;
    return 1;
}

const char *rede_falha(void) { return falha_txt; }

static void falhou(const char *etapa)
{
    snprintf(falha_txt, sizeof falha_txt, "Rede: %s (erro %d)", etapa, errno);
    LOG(falha_txt);
}

int rede_iniciar(uint16_t porta)
{
    if (sock < 0) {
        errno = 0;
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s < 0) { falhou("socket falhou"); return 0; }
        int sim = 1;
        (void)setsockopt(s, SOL_SOCKET, SO_BROADCAST, &sim, sizeof sim);
        struct sockaddr_in a;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = h16(porta);
        a.sin_addr.s_addr = 0;
        errno = 0;
        if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { falhou("bind falhou"); return 0; }
        sock = s;
        minha_porta = porta;
    }
    if (!thread_ativa) {
        errno = 0;
        if (!abrir_thread()) { falhou("thread falhou"); return 0; }
        thread_ativa = 1;
    }
    if (estado == R_FECHADO) estado = R_OCIOSO;
    return 1;
}

/* ---- sessao ---- */

static void sair_da_internet(void)
{
    if (!online) return;
    net_sala = 0;
    __sync_synchronize();
    net_geracao++;                                /* a thread envia o que falta e desconecta */
    online = 0;
}

static void zerar(void)
{
    n_achadas = 0;
    fila_ini = fila_n = msg_ini = msg_n = 0;
    tx_seq = rx_esperado = 0;
    peer_ip = peer_sala = 0;
    peer_porta = 0;
    erro = ERRO_NENHUM;
    in_ativo = 0;
    leitura = escrita;                                /* joga fora o que sobrou */
    ni_leitura = ni_escrita;
}

void rede_cancelar(void)
{
    if (estado == R_JOGANDO) {
        uint8_t b[CAB];
        int n = cabecalho(b, T_SAIR);
        for (int i = 0; i < 3; i++) enviar_par(b, n);
    }
    sair_da_internet();
    zerar();
    estado = sock >= 0 ? R_OCIOSO : R_FECHADO;
}

void rede_hospedar(uint32_t semente)
{
    if (!online && sock < 0) return;
    zerar();
    sala_id = semente * 2654435761u ^ 0x5BD1E995u;
    if (!sala_id) sala_id = 1;
    estado = R_ESPERANDO;
}

void rede_buscar_em(uint32_t ip, uint16_t porta)
{
    if (!online && sock < 0) return;
    zerar();
    alvo_ip = ip;
    alvo_porta = porta;
    estado = R_BUSCANDO;
    t_busca = agora - BUSCA_CADA;                     /* manda a primeira ja */
}

void rede_buscar(void) { rede_buscar_em(0xFFFFFFFFu, REDE_PORTA); }

static uint32_t sortear(void)
{
    uint32_t v = 0;
    if (getentropy(&v, sizeof v) != 0) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        v = (uint32_t)t.tv_nsec * 2654435761u ^ (uint32_t)t.tv_sec;
    }
    return v;
}

uint32_t rede_codigo_novo(void) { return 100000u + sortear() % 900000u; }

static int abrir_sala(uint32_t codigo)
{
    rede_cancelar();
    if (!net_thread_ativa) {
        errno = 0;
        if (!abrir_internet()) { falhou("thread falhou"); return 0; }
        net_thread_ativa = 1;
    }
    do meu_id = sortear(); while (meu_id == 0 || meu_id == 0xFFFFFFFFu);
    online = 1;
    net_sala = codigo;
    __sync_synchronize();
    net_geracao++;
    return 1;
}

int rede_sala_criar(uint32_t codigo)
{
    if (!abrir_sala(codigo)) return 0;
    rede_hospedar(sortear());
    return 1;
}

int rede_sala_entrar(uint32_t codigo)
{
    if (!abrir_sala(codigo)) return 0;
    rede_buscar_em(0xFFFFFFFFu, 0);
    t_procura = agora;
    return 1;
}

int rede_servidor_ok(void) { return online && net_pronta == net_geracao; }

int rede_partidas(RedePartida *v, int max)
{
    int n = n_achadas < max ? n_achadas : max;
    for (int i = 0; i < n; i++) v[i] = achadas[i].p;
    return n;
}

static void enviar_entrar(void)
{
    uint8_t b[CAB + 4];
    int n = cabecalho(b, T_ENTRAR);
    p32(b + n, peer_sala);
    enviar_par(b, n + 4);
}

void rede_entrar(int i)
{
    if (estado != R_BUSCANDO || i < 0 || i >= n_achadas) return;
    peer_ip = achadas[i].p.ip;
    peer_porta = achadas[i].p.porta;
    peer_sala = achadas[i].p.sala;
    estado = R_ENTRANDO;
    t_entrar = agora;
    enviar_entrar();
}

int rede_estado(void) { return estado; }
int rede_erro(void) { return erro; }
uint32_t rede_seed(void) { return seed_jogo; }

void rede_ip_texto(uint32_t ip, char *saida, size_t n)
{
    snprintf(saida, n, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255),
             (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255));
}

/* ---- jogadas: entrega garantida (para-e-espera, com reenvio) ---- */

static void enviar_cabeca(void)
{
    const Envio *e = &fila[fila_ini];
    uint8_t b[CAB + 9];
    int n = cabecalho(b, T_ACAO);
    p16(b + n, e->seq); n += 2;
    b[n++] = e->tipo; b[n++] = e->acao; b[n++] = e->slot;
    p32(b + n, e->seed); n += 4;
    enviar_par(b, n);
    fila_t = (int)agora;
}

int rede_enviar(int tipo, int acao, int slot, uint32_t seed)
{
    if (estado != R_JOGANDO || fila_n == FILA) return 0;
    Envio *e = &fila[(fila_ini + fila_n) % FILA];
    e->seq = tx_seq++;
    e->tipo = (uint8_t)tipo; e->acao = (uint8_t)acao; e->slot = (uint8_t)slot; e->seed = seed;
    if (++fila_n == 1) enviar_cabeca();
    return 1;
}

int rede_receber(RedeMsg *m)
{
    if (!msg_n) return 0;
    *m = msgs[msg_ini];
    msg_ini = (msg_ini + 1) % MSG_ANEL;
    msg_n--;
    return 1;
}

/* ---- pacotes recebidos ---- */

static int do_par(const Pacote *p) { return p->ip == peer_ip && p->porta == peer_porta; }

static void anotar(const Pacote *p)
{
    if (p->n < CAB + 20) return;
    int i;
    for (i = 0; i < n_achadas; i++)
        if (achadas[i].p.ip == p->ip && achadas[i].p.porta == p->porta) break;
    if (i == n_achadas) {
        if (n_achadas == MAX_PARTIDAS) return;
        n_achadas++;
    }
    achadas[i].p.ip = p->ip;
    achadas[i].p.porta = p->porta;
    achadas[i].p.sala = g32(p->b + CAB);
    memcpy(achadas[i].p.nome, p->b + CAB + 4, 15);
    achadas[i].p.nome[15] = 0;
    achadas[i].visto = agora;
}

static void enviar_aceito(void)
{
    uint8_t b[CAB + 8];
    int n = cabecalho(b, T_ACEITO);
    p32(b + n, sala_id); p32(b + n + 4, seed_jogo);
    enviar_par(b, n + 8);
}

static void falhar(int e) { erro = e; estado = R_ERRO; }

static void tratar(const Pacote *p)
{
    int tipo = p->b[5];
    const uint8_t *d = p->b + CAB;
    int dn = p->n - CAB;

    if (estado == R_JOGANDO && do_par(p)) ultimo_rx = agora;

    if (tipo == T_BUSCA) {
        if (estado != R_ESPERANDO) return;
        uint8_t b[CAB + 20];
        int n = cabecalho(b, T_ANUNCIO);
        p32(b + n, sala_id);
        memset(b + n + 4, 0, 16);
        snprintf((char *)b + n + 4, 16, "Console %04X", (unsigned)(sala_id & 0xFFFF));
        enviar_para(p->ip, p->porta, b, n + 20);
    } else if (tipo == T_ANUNCIO) {
        if (estado == R_BUSCANDO) anotar(p);
    } else if (tipo == T_ENTRAR) {
        if (dn < 4 || g32(d) != sala_id) return;
        if (estado == R_ESPERANDO) {
            peer_ip = p->ip; peer_porta = p->porta;
            seed_jogo = sala_id * 1664525u + 1013904223u + agora;
            sou_host = 1; in_ativo = 0;
            fila_ini = fila_n = msg_ini = msg_n = 0;
            tx_seq = rx_esperado = 0;
            estado = R_JOGANDO;
            ultimo_rx = t_ping = agora;
            enviar_aceito();
        } else if (estado == R_JOGANDO) {
            if (do_par(p)) enviar_aceito();           /* o ACEITO se perdeu */
            else {
                uint8_t b[CAB + 4];
                int n = cabecalho(b, T_RECUSA);
                p32(b + n, sala_id);
                enviar_para(p->ip, p->porta, b, n + 4);
            }
        }
    } else if (tipo == T_ACEITO) {
        if (estado == R_ENTRANDO && do_par(p) && dn >= 8 && g32(d) == peer_sala) {
            seed_jogo = g32(d + 4);
            sou_host = 0; in_ativo = 0;
            fila_ini = fila_n = msg_ini = msg_n = 0;
            tx_seq = rx_esperado = 0;
            estado = R_JOGANDO;
            ultimo_rx = t_ping = agora;
        }
    } else if (tipo == T_RECUSA) {
        if (estado == R_ENTRANDO && do_par(p)) falhar(ERRO_CHEIA);
    } else if (tipo == T_ACAO) {
        if (estado != R_JOGANDO || !do_par(p) || dn < 9) return;
        uint16_t seq = g16(d);
        int16_t dif = (int16_t)(seq - rx_esperado);
        if (dif == 0) {
            if (msg_n == MSG_ANEL) return;            /* cheio: sem ACK, o outro lado reenvia */
            RedeMsg *m = &msgs[(msg_ini + msg_n++) % MSG_ANEL];
            m->tipo = d[2]; m->acao = d[3]; m->slot = d[4]; m->seed = g32(d + 5);
            rx_esperado++;
        } else if (dif > 0) {
            return;                                   /* pulou uma: espera o reenvio da certa */
        }
        uint8_t b[CAB + 2];
        int n = cabecalho(b, T_ACK);
        p16(b + n, seq);
        enviar_par(b, n + 2);
    } else if (tipo == T_ACK) {
        if (estado == R_JOGANDO && do_par(p) && dn >= 2 && fila_n && g16(d) == fila[fila_ini].seq) {
            fila_ini = (fila_ini + 1) % FILA;
            if (--fila_n) enviar_cabeca();
        }
    } else if (tipo == T_ENTRADA) {
        if (estado != R_JOGANDO || !in_ativo || !do_par(p) || dn < 17) return;
        uint32_t ack = g32(d), ini = g32(d + 4);
        int n = d[8];
        uint32_t hq = g32(d + 9), hh = g32(d + 13);
        if (n > IN_JANELA || dn < 17 + n * 4) return;
        if ((int32_t)(ack - in_par_ack) > 0 && (int32_t)(ack - in_loc_n) <= 0) in_par_ack = ack;
        for (int i = 0; i < n; i++) {
            uint32_t q = ini + (uint32_t)i;
            if (q != in_par_n) continue;              /* so aceita o proximo da fila; repetidos e adiantados saem */
            const uint8_t *e = d + 17 + i * 4;
            RedeEntrada *r = &in_par[q % IN_ANEL];
            r->botoes = g16(e); r->lx = (int8_t)e[2]; r->ly = (int8_t)e[3];
            in_par_n++;
        }
        if (hq) {
            HashQ *h = &hash_par[(hq / 120) % HASH_N];
            h->q = hq; h->h = hh; h->ok = 1;
            const HashQ *l = &hash_loc[(hq / 120) % HASH_N];
            if (l->ok && l->q == hq && l->h != hh) desync = 1;
        }
    } else if (tipo == T_SAIR) {
        if (estado == R_JOGANDO && do_par(p)) falhar(ERRO_SAIU);
    }
    /* T_PING: so serve para ultimo_rx, la em cima */
}

/* ---- entradas em tempo real (sem espera: cada pacote repete as entradas que o outro ainda nao confirmou) ---- */

static void enviar_entradas(void)
{
    uint8_t b[CAB + 17 + IN_JANELA * 4];
    int n = cabecalho(b, T_ENTRADA);
    uint32_t ini = in_par_ack;
    if (in_loc_n - ini > IN_ANEL - 8) ini = in_loc_n - (IN_ANEL - 8);
    int cont = (int)(in_loc_n - ini);
    if (cont > IN_JANELA) cont = IN_JANELA;
    if (cont < 0) cont = 0;
    p32(b + n, in_par_n); n += 4;                 /* o que ja temos do outro: ele recomeca dali */
    p32(b + n, ini); n += 4;
    b[n++] = (uint8_t)cont;
    p32(b + n, hash_tem ? hash_ultimo_q : 0); n += 4;
    p32(b + n, hash_tem ? hash_ultimo_h : 0); n += 4;
    for (int i = 0; i < cont; i++) {
        const RedeEntrada *e = &in_loc[(ini + (uint32_t)i) % IN_ANEL];
        p16(b + n, e->botoes); n += 2;
        b[n++] = (uint8_t)e->lx; b[n++] = (uint8_t)e->ly;
    }
    enviar_par(b, n);
}

int rede_sou_host(void) { return sou_host; }

void rede_entrada_iniciar(void)
{
    in_loc_n = in_par_n = in_par_ack = 0;
    memset(in_loc, 0, sizeof in_loc);
    memset(in_par, 0, sizeof in_par);
    memset(hash_loc, 0, sizeof hash_loc);
    memset(hash_par, 0, sizeof hash_par);
    hash_tem = 0; hash_ultimo_q = hash_ultimo_h = 0;
    desync = 0;
    in_ativo = estado == R_JOGANDO;
}

void rede_entrada_parar(void) { in_ativo = 0; }

uint32_t rede_entrada_geradas(void) { return in_loc_n; }

void rede_entrada_gerar(uint16_t botoes, int lx, int ly)
{
    if (!in_ativo) return;
    RedeEntrada *e = &in_loc[in_loc_n % IN_ANEL];
    e->botoes = botoes; e->lx = (int8_t)lx; e->ly = (int8_t)ly;
    in_loc_n++;
}

int rede_entrada_local(uint32_t quadro, RedeEntrada *e)
{
    if (!in_ativo || (int32_t)(quadro - in_loc_n) >= 0) return 0;
    *e = in_loc[quadro % IN_ANEL];
    return 1;
}

int rede_entrada_par(uint32_t quadro, RedeEntrada *e)
{
    if (!in_ativo || (int32_t)(quadro - in_par_n) >= 0) return 0;
    *e = in_par[quadro % IN_ANEL];
    return 1;
}

void rede_entrada_hash(uint32_t quadro, uint32_t h)
{
    HashQ *l = &hash_loc[(quadro / 120) % HASH_N];
    l->q = quadro; l->h = h; l->ok = 1;
    hash_ultimo_q = quadro; hash_ultimo_h = h; hash_tem = 1;
    const HashQ *p = &hash_par[(quadro / 120) % HASH_N];
    if (p->ok && p->q == quadro && p->h != h) desync = 1;
}

int rede_entrada_desync(void) { return desync; }

void rede_atualizar(void)
{
    agora++;
    if (!online && rx_morto && estado != R_FECHADO && estado != R_ERRO) falhar(ERRO_SOCKET);
    if (online && net_caiu == net_geracao && estado != R_ERRO) falhar(ERRO_SERVIDOR);
    Pacote p;
    while (ler_pacote(&p)) tratar(&p);

    uint32_t vale = online ? NET_PARTIDA_VALE : PARTIDA_VALE;
    uint32_t entrar_cada = online ? NET_ENTRAR_CADA : ENTRAR_CADA;
    uint32_t entrar_limite = online ? NET_ENTRAR_LIMITE : ENTRAR_LIMITE;
    uint32_t silencio = online ? NET_SILENCIO : SILENCIO;
    uint32_t ping_cada = online ? NET_PING_CADA : PING_CADA;
    int reenvio = online ? NET_REENVIO : REENVIO;

    if (online && estado == R_BUSCANDO) {
        if (!rede_servidor_ok()) { t_procura = agora; return; }
        if (n_achadas) { rede_entrar(0); return; }    /* o codigo ja escolheu a sala */
        if (agora - t_procura > NET_BUSCA_LIMITE) { falhar(ERRO_SEM_SALA); return; }
    }
    if (estado == R_BUSCANDO) {
        if (agora - t_busca >= BUSCA_CADA) {
            uint8_t b[CAB];
            int n = cabecalho(b, T_BUSCA);
            enviar_para(alvo_ip, alvo_porta, b, n);
            t_busca = agora;
        }
        for (int i = 0; i < n_achadas;)               /* esquece quem parou de anunciar */
            if (agora - achadas[i].visto > vale) achadas[i] = achadas[--n_achadas];
            else i++;
    } else if (estado == R_ENTRANDO) {
        if (agora - t_entrar > entrar_limite) falhar(ERRO_TEMPO);
        else if ((agora - t_entrar) % entrar_cada == 0) enviar_entrar();
    } else if (estado == R_JOGANDO) {
        if (agora - ultimo_rx > silencio) { falhar(ERRO_TEMPO); return; }
        if (fila_n && (int)agora - fila_t >= reenvio) enviar_cabeca();
        if (agora - t_ping >= ping_cada) {
            uint8_t b[CAB];
            int n = cabecalho(b, T_PING);
            enviar_par(b, n);
            t_ping = agora;
        }
        if (in_ativo && (agora & 1) == 0) enviar_entradas();
    }
}
