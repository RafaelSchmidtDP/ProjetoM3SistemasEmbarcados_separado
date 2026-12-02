#ifndef CONTADOR_DADOS_H
#define CONTADOR_DADOS_H

#include "config.h"

// ============================================================================
// TIPOS DE DADOS
// ============================================================================
typedef struct { uint32_t ent, sai, seq; } Contagem;

typedef enum {
  T_NORMAL, T_MENU, T_TESTE, T_CALIB, T_ZERAR, T_AVISO, T_PORTAL,
  T_SENHA, T_SENHA_ERRO
} Tela;

// Struct comum com alinhamento natural de 32 bits (12 bytes por evento)
typedef struct {
  uint32_t seq;        // numero sequencial do evento
  uint32_t ts;         // timestamp Unix (data e horario juntos em segundos)
  uint8_t  entrou;     // 1 = "entrada", 0 = "saida"
  uint8_t  ts_valido;  // 1 = hora valida, 0 = relogio ainda sem hora
  uint8_t  sync;       // 1 = hora confirmada pelo SNTP neste boot, 0 = estimada da flash
} EventoPassagem;

// ============================================================================
// ESTADO GLOBAL COMPARTILHADO (definido em dados.c)
// ============================================================================
extern nvs_handle_t nvs;
extern Contagem cont;
extern SemaphoreHandle_t mtx;               // protege os contadores totais (ent, sai, seq)
extern SemaphoreHandle_t mtxEnvio;          // protege a fila circular e a gravacao na NVS
extern int envCount;

extern volatile Tela tela;
extern volatile bool contando;
extern volatile float corte[2];
extern volatile float dist[2];
extern volatile int medicoesPorSeg;

extern volatile bool horaSincronizada;

extern volatile bool wifiUp;
extern bool wifiTentando;
extern bool wifiErro;
extern bool wifiEstavaUp;
extern bool wifiPausado;
extern uint8_t wifiFalhas;
extern uint32_t wifiProxima;

extern volatile bool portalAtivo;
extern volatile bool portalSalvo;
extern volatile bool portalCancela;

extern char avisoBuf1[24];
extern char avisoBuf2[24];

extern bool telaLigada;
extern uint32_t ultimaTecla;

// ============================================================================
// FUNCOES DE DADOS (definidas em dados.c)
// ============================================================================
uint32_t agoraMs(void);
uint32_t decorrido(uint32_t inicio, uint32_t agora);
bool horaValida(void);
void copiaStr(char *dst, const char *src, size_t n);
uint32_t nvsU32(const char *k);
void nvsGetStr(const char *k, char *buf, size_t n);
void setTela(Tela t);
void aviso(const char *l1, const char *l2);

Contagem lerContagem(void);
void gravaContagem(uint32_t e, uint32_t s, uint32_t n);
void registraPassagem(bool entrou);

void carregaCorte(void);
void salvaCorte(int c1, int c2);

void carregaFilaNvs(void);
void taskEnvio(void *arg);

#endif