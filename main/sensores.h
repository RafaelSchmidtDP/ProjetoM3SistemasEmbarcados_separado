#ifndef CONTADOR_SENSORES_H
#define CONTADOR_SENSORES_H

#include "dados.h"

void iniciaSensores(void);
void taskContagem(void *arg);
void atualizaTaxa(uint32_t agora);

#endif