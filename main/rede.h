#ifndef CONTADOR_REDE_H
#define CONTADOR_REDE_H

#include "dados.h"

void wifiEvento(void *arg, esp_event_base_t base, int32_t id, void *data);
void ipEvento(void *arg, esp_event_base_t base, int32_t id, void *data);

void salvaHoraNvs(void);
void restauraHoraNvs(void);

void carregaCredenciais(void);
void wifiGerencia(void);
const char *textoWifi(void);

void iniciaPortal(void);

#endif