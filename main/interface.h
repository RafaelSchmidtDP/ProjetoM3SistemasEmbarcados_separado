#ifndef CONTADOR_INTERFACE_H
#define CONTADOR_INTERFACE_H

#include "dados.h"

esp_err_t oledInit(void);
void mostraLinhas(const char *a, const char *b, const char *c);
void telaDesliga(void);
void taskUI(void *arg);

#endif