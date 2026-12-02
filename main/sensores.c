#include "sensores.h"

static const char *TAG = "CONTADOR";

// Estado interno de cada sensor ultrassonico
typedef struct {
  bool ocupado;               // feixe confirmado como bloqueado
  bool lendo;                 // distancia abaixo do corte detectada, aguardando confirmacao
  uint32_t inicio_leitura_ms;
  uint32_t ultima_leitura_ms;
  uint32_t ultima_queda_ms;   // instante em que o feixe voltou a ficar livre
} sensor_t;

// Fila de timestamps de disparo de um feixe aguardando o outro
typedef struct {
  uint32_t t[MAX_FILA];
  int n;
} fila_t;

static volatile uint32_t medicoesCount = 0;

// Tempos brutos capturados na interrupcao (ISR) do pino ECHO
static volatile int64_t t_start[2] = {0, 0};
static volatile int32_t duracao_us[2] = {-1, -1};

static sensor_t sensor[2];
static fila_t fila[2];

// ============================================================================
// LEITURA DOS SENSORES ULTRASSONICOS (ISR + CONTINGENCIA MEDIANA 3)
// ============================================================================
static void IRAM_ATTR echo_isr(void *arg) {
  int i = (int)(intptr_t)arg;
  int pin = (i == LADO_A) ? PIN_ECHO_A : PIN_ECHO_B;
  int64_t now = esp_timer_get_time();

  if (gpio_get_level(pin)) {
    t_start[i] = now;                                  // borda de subida: inicio do eco
  } else if (t_start[i] != 0) {                        // borda de descida: fim do eco
    duracao_us[i] = (int32_t)(now - t_start[i]);
    t_start[i] = 0;
  }
}

static float duracaoParaCm(int32_t us) {
  if (us <= 0 || us > TIMEOUT_ECHO_US) return -1.0f;
  float cm = (float)us * 0.0343f / 2.0f;
  if (cm < DISTANCIA_MIN_CM || cm > DISTANCIA_MAX_CM) return -1.0f;
  return cm;
}

// Filtro de mediana de 3 amostras com contingencia para eco perdido
static float filtraMediana3(int lado, float leitura) {
  static float hist[2][3] = {
    {ECHO_SEM_RETORNO_CM, ECHO_SEM_RETORNO_CM, ECHO_SEM_RETORNO_CM},
    {ECHO_SEM_RETORNO_CM, ECHO_SEM_RETORNO_CM, ECHO_SEM_RETORNO_CM}
  };
  static int idx[2] = {0, 0};

  hist[lado][idx[lado]] = (leitura < 0.0f) ? ECHO_SEM_RETORNO_CM : leitura;
  idx[lado] = (idx[lado] + 1) % 3;

  float v[3];
  for (int i = 0; i < 3; i++) v[i] = hist[lado][i];

  // Ordenacao crescente (insertion sort)
  for (int i = 1; i < 3; i++) {
    float chave = v[i];
    int j = i - 1;
    while (j >= 0 && v[j] > chave) {
      v[j + 1] = v[j];
      j--;
    }
    v[j + 1] = chave;
  }

  // Elemento central v[1]: se >= 900, a maioria dos pulsos nao teve eco
  return (v[1] >= 900.0f) ? -1.0f : v[1];
}

// Dispara S1 e S2 alternadamente com pausa de 60 ms para dissipar ecos na sala
static void taskMedicao(void *arg) {
  for (;;) {
    for (int i = 0; i < 2; i++) {
      int trig = (i == LADO_A) ? PIN_TRIG_A : PIN_TRIG_B;
      int echo = (i == LADO_A) ? PIN_ECHO_A : PIN_ECHO_B;

      // Aguarda pino ECHO baixar caso haja eco residual antes de disparar
      int espera = 0;
      while (gpio_get_level(echo) != 0 && espera < 15) {
        vTaskDelay(pdMS_TO_TICKS(1));
        espera++;
      }

      t_start[i] = 0;
      duracao_us[i] = -1;

      gpio_set_level(trig, 0); esp_rom_delay_us(2);
      gpio_set_level(trig, 1); esp_rom_delay_us(10);
      gpio_set_level(trig, 0);

      vTaskDelay(pdMS_TO_TICKS(INTERVALO_PULSO_MS));

      float bruta = duracaoParaCm(duracao_us[i]);
      dist[i] = filtraMediana3(i, bruta);
      medicoesCount++;
    }
  }
}

void iniciaSensores(void) {
  gpio_config_t out = {
    .pin_bit_mask = (1ULL << PIN_TRIG_A) | (1ULL << PIN_TRIG_B),
    .mode = GPIO_MODE_OUTPUT,
  };
  gpio_config(&out);
  gpio_set_level(PIN_TRIG_A, 0);
  gpio_set_level(PIN_TRIG_B, 0);

  gpio_config_t in = {
    .pin_bit_mask = (1ULL << PIN_ECHO_A) | (1ULL << PIN_ECHO_B),
    .mode = GPIO_MODE_INPUT,
    .intr_type = GPIO_INTR_ANYEDGE,
    .pull_up_en = GPIO_PULLUP_DISABLE,
    .pull_down_en = GPIO_PULLDOWN_ENABLE,
  };
  gpio_config(&in);

  ESP_ERROR_CHECK(gpio_install_isr_service(0));
  ESP_ERROR_CHECK(gpio_isr_handler_add(PIN_ECHO_A, echo_isr, (void *)(intptr_t)LADO_A));
  ESP_ERROR_CHECK(gpio_isr_handler_add(PIN_ECHO_B, echo_isr, (void *)(intptr_t)LADO_B));

  xTaskCreatePinnedToCore(taskMedicao, "medicao", 3072, NULL, 5, NULL, 1);
  ESP_LOGI(TAG, "Sensores iniciados (A: TRIG %d / ECHO %d, B: TRIG %d / ECHO %d)",
           PIN_TRIG_A, PIN_ECHO_A, PIN_TRIG_B, PIN_ECHO_B);
}

// ============================================================================
// LOGICA DE DETECCAO DE PASSAGEM (S1 <-> S2)
// ============================================================================
static void resetDeteccao(void) {
  for (int i = 0; i < 2; i++) {
    sensor[i].ocupado = false;
    sensor[i].lendo = false;
    fila[i].n = 0;
  }
}

// Retorna +1 quando o feixe ocupa, -1 quando libera, 0 quando mantem estado
static int atualizaSensor(sensor_t *s, float d, float c, uint32_t agora) {
  bool dentro = (d > DISTANCIA_MIN_CM && d < c);

  if (dentro) {
    if (!s->lendo) {
      s->lendo = true;
      s->inicio_leitura_ms = agora;
    }
    s->ultima_leitura_ms = agora;

    if (!s->ocupado && decorrido(s->inicio_leitura_ms, agora) >= CONFIRMA_OCUPADO_MS) {
      s->ocupado = true;
      return 1;
    }
  } else {
    s->lendo = false;
    if (s->ocupado && decorrido(s->ultima_leitura_ms, agora) >= SOLTA_OCUPADO_MS) {
      s->ocupado = false;
      s->ultima_queda_ms = agora;
      return -1;
    }
  }
  return 0;
}

static void removeFrente(int lado) {
  fila[lado].n--;
  for (int i = 0; i < fila[lado].n; i++) {
    fila[lado].t[i] = fila[lado].t[i + 1];
  }
}

// Descarta disparos antigos que nao cruzaram o segundo sensor dentro da janela
static void expiraFilas(uint32_t agora) {
  for (int lado = 0; lado < 2; lado++) {
    int k = 0;
    for (int i = 0; i < fila[lado].n; i++) {
      if (decorrido(fila[lado].t[i], agora) <= JANELA_CRUZAMENTO_MS) {
        fila[lado].t[k++] = fila[lado].t[i];
      }
    }
    fila[lado].n = k;
  }
}

static void eventoSubida(int lado, uint32_t agora) {
  int outro = 1 - lado;

  // 1) O outro sensor disparou antes dentro da janela: passagem completa
  if (fila[outro].n > 0) {
    removeFrente(outro);
    registraPassagem(outro == LADO_A);
    return;
  }

  // 2) Mesmo sensor reativou logo apos liberar: mesma pessoa
  if (fila[lado].n > 0 && decorrido(sensor[lado].ultima_queda_ms, agora) < REENTRADA_MS) {
    return;
  }

  // 3) Inicio de passagem: aguarda o segundo sensor
  if (fila[lado].n < MAX_FILA) {
    fila[lado].t[fila[lado].n++] = agora;
  }
}

void taskContagem(void *arg) {
  uint32_t tLog = 0;
  for (;;) {
    uint32_t agora = agoraMs();

    // So conta quando existe alguma hora (SNTP ou restaurada da flash)
    if (!contando || !horaValida()) {
      resetDeteccao();
    } else {
      int ev0 = atualizaSensor(&sensor[LADO_A], dist[LADO_A], corte[LADO_A], agora);
      int ev1 = atualizaSensor(&sensor[LADO_B], dist[LADO_B], corte[LADO_B], agora);

#if DEBUG_EVENTOS
      if (ev0 == 1)  ESP_LOGI(TAG, "S1 OCUPOU (%.0f cm, corte %.0f)", dist[LADO_A], corte[LADO_A]);
      if (ev0 == -1) ESP_LOGI(TAG, "S1 LIBEROU");
      if (ev1 == 1)  ESP_LOGI(TAG, "S2 OCUPOU (%.0f cm, corte %.0f)", dist[LADO_B], corte[LADO_B]);
      if (ev1 == -1) ESP_LOGI(TAG, "S2 LIBEROU");
#endif

      expiraFilas(agora);
      if (ev0 == 1) eventoSubida(LADO_A, agora);
      if (ev1 == 1) eventoSubida(LADO_B, agora);
    }

#if DEBUG_EVENTOS
    if (agora - tLog >= 1000) {
      tLog = agora;
      ESP_LOGI(TAG, "S1 d=%.0f (corte %.0f) | S2 d=%.0f (corte %.0f)",
               dist[LADO_A], corte[LADO_A], dist[LADO_B], corte[LADO_B]);
    }
#else
    (void)tLog;
#endif

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void atualizaTaxa(uint32_t agora) {
  static uint32_t tTaxa = 0;
  static uint32_t cntTaxa = 0;
  if (agora - tTaxa >= 1000) {
    uint32_t c = medicoesCount;
    medicoesPorSeg = (int)(c - cntTaxa);
    cntTaxa = c;
    tTaxa = agora;
  }
}