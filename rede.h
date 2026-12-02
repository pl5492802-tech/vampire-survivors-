#ifndef REDE_H
#define REDE_H
#include <stddef.h>
#include <stdint.h>

/* System Link: duas partidas no mesmo jogo, em consoles na mesma rede local (UDP). */
enum { REDE_PORTA = 37400 };                      /* porta livre: a 3074 pode estar reservada pelo console */
enum { R_FECHADO, R_OCIOSO, R_ESPERANDO, R_BUSCANDO, R_ENTRANDO, R_JOGANDO, R_ERRO };
enum { ERRO_NENHUM, ERRO_TEMPO, ERRO_SAIU, ERRO_CHEIA, ERRO_SOCKET, ERRO_SERVIDOR, ERRO_SEM_SALA };
enum { MSG_ACAO = 1, MSG_NOVA = 2 };              /* jogada, ou nova partida (revanche) */

typedef struct {
    uint32_t ip, sala;                            /* ip em ordem normal: a.b.c.d = a<<24 | ... */
    uint16_t porta;
    char nome[16];
} RedePartida;

typedef struct { int tipo, acao, slot; uint32_t seed; } RedeMsg;
/* uma entrada de controle de um quadro: botoes, e o analogico esquerdo em 8 bits (-128..127) */
typedef struct { uint16_t botoes; int8_t lx, ly; } RedeEntrada;

int  rede_iniciar(uint16_t porta);                /* abre o socket; 1 se deu certo */
const char *rede_falha(void);                     /* texto do ultimo erro de rede_iniciar */
void rede_hospedar(uint32_t semente);             /* cria a partida e espera o outro console */
void rede_buscar(void);                           /* procura partidas na rede (broadcast) */
void rede_buscar_em(uint32_t ip, uint16_t porta); /* o mesmo, para um endereco so (testes) */
int  rede_partidas(RedePartida *v, int max);      /* partidas achadas ate agora */
void rede_entrar(int indice);
void rede_cancelar(void);                         /* sai da partida/da busca e volta ao inicio */
void rede_atualizar(void);                        /* chamar uma vez por quadro */
/* Internet: os dois consoles saem para um servidor MQTT publico, que so repassa os pacotes.
   A sala e um codigo de 6 digitos. Nao precisa de rede_iniciar, de IP nem de porta aberta. */
int  rede_sala_criar(uint32_t codigo);            /* 1 se comecou; o estado vira R_ESPERANDO */
int  rede_sala_entrar(uint32_t codigo);           /* procura a sala e entra sozinho */
uint32_t rede_codigo_novo(void);                  /* sorteia um codigo de 100000 a 999999 */
int  rede_servidor_ok(void);                      /* 1 depois que o servidor aceitou a conexao */
int  rede_estado(void);
int  rede_erro(void);
uint32_t rede_seed(void);                         /* a semente da partida, igual nos dois lados */
int  rede_enviar(int tipo, int acao, int slot, uint32_t seed);   /* entrega garantida e em ordem */
int  rede_receber(RedeMsg *m);                    /* proxima jogada recebida; 0 se nao ha */
/* Partida em tempo real (os dois consoles rodam o mesmo jogo, trocando so as entradas dos controles) */
int  rede_sou_host(void);                         /* 1 = quem criou a sala (J1); 0 = quem entrou (J2) */
void rede_entrada_iniciar(void);                  /* zera e liga a troca de entradas (estado precisa ser R_JOGANDO) */
void rede_entrada_parar(void);
uint32_t rede_entrada_geradas(void);              /* quantos quadros locais ja foram gerados */
void rede_entrada_gerar(uint16_t botoes, int lx, int ly);   /* gera a entrada do proximo quadro local */
int  rede_entrada_local(uint32_t quadro, RedeEntrada *e);   /* 1 se esse quadro local ja existe */
int  rede_entrada_par(uint32_t quadro, RedeEntrada *e);     /* 1 se a entrada do outro para o quadro chegou */
void rede_entrada_hash(uint32_t quadro, uint32_t h);        /* confere o estado do jogo com o outro lado */
int  rede_entrada_desync(void);                   /* 1 se os dois jogos divergiram */
void rede_ip_texto(uint32_t ip, char *saida, size_t n);
#ifdef REDE_PC
void rede_teste_perda(int porcento);              /* descarta pacotes de proposito */
void rede_teste_servidor(const char *nome, const char *porta);
#endif
#endif
