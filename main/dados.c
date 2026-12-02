#include "dados.h"

static const char *TAG = "CONTADOR";

// ============================================================================
// ESTADO GLOBAL COMPARTILHADO
// ============================================================================
nvs_handle_t nvs;
Contagem cont = {0, 0, 0};
SemaphoreHandle_t mtx;
SemaphoreHandle_t mtxEnvio;
int envCount = 0;

volatile Tela tela = T_NORMAL;
volatile bool contando = true;

// Distancias de corte e leituras filtradas (cm)
volatile float corte[2] = {CORTE_PADRAO_CM, CORTE_PADRAO_CM};
volatile float dist[2] = {-1.0f, -1.0f};

// Taxa de medicoes por segundo (exibida na tela de teste)
volatile int medicoesPorSeg = 0;

// Verdadeiro so depois que o SNTP sincronizou NESTA inicializacao
volatile bool horaSincronizada = false;

// Estado da conexao Wi-Fi
volatile bool wifiUp = false;
bool wifiTentando = false;
bool wifiErro = false;
bool wifiEstavaUp = false;
bool wifiPausado = false;
uint8_t wifiFalhas = 0;
uint32_t wifiProxima = 0;

// Flags do portal web de configuracao
volatile bool portalAtivo = false;
volatile bool portalSalvo = false;
volatile bool portalCancela = false;

// Mensagens da tela de aviso
char avisoBuf1[24] = "";
char avisoBuf2[24] = "";

// Estado do display e ultima tecla pressionada
bool telaLigada = true;
uint32_t ultimaTecla = 0;

// ============================================================================
// ESTADO PRIVADO DO MODULO
// ============================================================================
// Buffer circular de eventos pendentes de envio MQTT (espelhado na Flash quando offline)
static EventoPassagem filaEnvio[MAX_FILA_ENVIO];
static int envHead = 0;
static int envTail = 0;

// Estado do cliente MQTT
static esp_mqtt_client_handle_t mqttClient = NULL;
static volatile bool mqttUp = false;
static volatile int ultimoPubAckId = -1;

// ============================================================================
// UTILITARIOS (TEMPO, STRINGS E NVS)
// ============================================================================
uint32_t agoraMs(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

uint32_t decorrido(uint32_t inicio, uint32_t agora) {
  return (agora >= inicio) ? (agora - inicio) : 0;
}

bool horaValida(void) { return time(NULL) > (time_t)EPOCH_MIN_VALIDO; }

// Formata um timestamp Unix (segundos) em "HH:MM:SS" no fuso horario local
static void formataHorario(uint32_t ts, bool valido, char *out, size_t n) {
  if (!valido) {
    snprintf(out, n, "--:--:--");
    return;
  }
  time_t t = (time_t)ts;
  struct tm tm;
  localtime_r(&t, &tm);
  strftime(out, n, "%H:%M:%S", &tm);
}

// Formata um timestamp Unix em "DD/MM/AAAA" no fuso horario local
static void formataData(uint32_t ts, bool valido, char *out, size_t n) {
  if (!valido) {
    snprintf(out, n, "--/--/----");
    return;
  }
  time_t t = (time_t)ts;
  struct tm tm;
  localtime_r(&t, &tm);
  strftime(out, n, "%d/%m/%Y", &tm);
}

void copiaStr(char *dst, const char *src, size_t n) {
  strncpy(dst, src, n - 1);
  dst[n - 1] = 0;
}

uint32_t nvsU32(const char *k) {
  uint32_t v = 0;
  nvs_get_u32(nvs, k, &v);
  return v;
}

void nvsGetStr(const char *k, char *buf, size_t n) {
  size_t l = n;
  buf[0] = 0;
  if (nvs_get_str(nvs, k, buf, &l) != ESP_OK) {
    buf[0] = 0;
  }
}

void setTela(Tela t) {
  tela = t;
  contando = (t == T_NORMAL);
}

void aviso(const char *l1, const char *l2) {
  copiaStr(avisoBuf1, l1, sizeof avisoBuf1);
  copiaStr(avisoBuf2, l2, sizeof avisoBuf2);
  setTela(T_AVISO);
}

// ============================================================================
// FILA CIRCULAR PERSISTENTE (RAM + NVS) E ENVIO MQTT (EMQX CLOUD, TLS)
// ============================================================================
static EventoPassagem itensTmp[MAX_FILA_ENVIO]; // vetor auxiliar para linearizar a fila antes de gravar
static int acksSemSalvar = 0;

// Grava apenas os eventos pendentes direto na Flash (chamada com mtxEnvio travado)
static void salvaFilaNvsLocked(void) {
  acksSemSalvar = 0;
  if (envCount <= 0) {
    nvs_erase_key(nvs, NVS_CHAVE_FILA);
    nvs_commit(nvs);
    return;
  }

  // Organiza os eventos pendentes em ordem cronologica
  for (int i = 0; i < envCount; i++) {
    int idx = (envHead + i) % MAX_FILA_ENVIO;
    itensTmp[i] = filaEnvio[idx];
  }

  // Grava direto na Flash: quantidade * 12 bytes
  size_t bytes = (size_t)envCount * sizeof(EventoPassagem);
  if (nvs_set_blob(nvs, NVS_CHAVE_FILA, itensTmp, bytes) == ESP_OK) {
    nvs_commit(nvs);
    ESP_LOGI(TAG, "Flash NVS: salvo(s) %d evento(s) (%u bytes)", envCount, (unsigned int)bytes);
  } else {
    ESP_LOGE(TAG, "falha ao gravar fila offline na Flash");
  }
}

// Restaura no boot os eventos que ficaram pendentes antes de uma queda de energia
void carregaFilaNvs(void) {
  size_t bytes = sizeof(filaEnvio);
  esp_err_t err = nvs_get_blob(nvs, NVS_CHAVE_FILA, filaEnvio, &bytes);

  // Confere se leu com sucesso e se o tamanho e multiplo exato de 12 bytes
  if (err != ESP_OK || bytes == 0 || (bytes % sizeof(EventoPassagem)) != 0) {
    envHead = 0;
    envTail = 0;
    envCount = 0;
    return;
  }

  int n = (int)(bytes / sizeof(EventoPassagem));
  if (n > MAX_FILA_ENVIO) {
    envHead = 0;
    envTail = 0;
    envCount = 0;
    return;
  }

  envHead = 0;
  envTail = n % MAX_FILA_ENVIO;
  envCount = n;
  ESP_LOGW(TAG, "%d evento(s) offline recuperado(s) da Flash", envCount);
}

static void enfileiraEvento(EventoPassagem ev) {
  xSemaphoreTake(mtxEnvio, portMAX_DELAY);
  if (envCount == MAX_FILA_ENVIO) {
    // Se atingir 256 eventos sem internet, descarta o mais antigo para abrir espaco
    envHead = (envHead + 1) % MAX_FILA_ENVIO;
    envCount--;
    ESP_LOGW(TAG, "fila cheia (%d), descartando evento mais antigo", MAX_FILA_ENVIO);
  }
  filaEnvio[envTail] = ev;
  envTail = (envTail + 1) % MAX_FILA_ENVIO;
  envCount++;

  // Com internet ativa e fila vazia, nao gasta escrita na Flash; offline, protege imediatamente
  if (!wifiUp || !mqttUp || envCount > 1) {
    salvaFilaNvsLocked();
  }
  xSemaphoreGive(mtxEnvio);
}

static bool espiarEvento(EventoPassagem *out) {
  bool tem = false;
  xSemaphoreTake(mtxEnvio, portMAX_DELAY);
  if (envCount > 0) {
    *out = filaEnvio[envHead];
    tem = true;
  }
  xSemaphoreGive(mtxEnvio);
  return tem;
}

static void confirmaEnvioEvento(void) {
  xSemaphoreTake(mtxEnvio, portMAX_DELAY);
  if (envCount > 0) {
    envHead = (envHead + 1) % MAX_FILA_ENVIO;
    envCount--;
    acksSemSalvar++;

    // Atualiza a Flash quando a fila zerar por completo ou a cada 5 envios confirmados
    if (envCount == 0 || acksSemSalvar >= 5) {
      salvaFilaNvsLocked();
    }
  }
  xSemaphoreGive(mtxEnvio);
}

static void mqttEvento(void *arg, esp_event_base_t base, int32_t id, void *data) {
  esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
      mqttUp = true;
      ESP_LOGI(TAG, "MQTT conectado ao broker EMQX");
      break;
    case MQTT_EVENT_DISCONNECTED:
      mqttUp = false;
      ESP_LOGW(TAG, "MQTT desconectado");
      break;
    case MQTT_EVENT_PUBLISHED:
      ultimoPubAckId = ev->msg_id;
      break;
    case MQTT_EVENT_ERROR:
      ESP_LOGW(TAG, "MQTT erro de comunicacao");
      break;
    default:
      break;
  }
}

// TLS com bundle de CAs publicas (DigiCert Global Root G2 ja incluido)
static void iniciaMqtt(void) {
  if (mqttClient != NULL) return;
  esp_mqtt_client_config_t cfg = {
    .broker.address.uri = MQTT_BROKER_URI,
    .broker.verification.crt_bundle_attach = esp_crt_bundle_attach,
    .credentials.username = AIO_USERNAME,
    .credentials.authentication.password = AIO_KEY,
  };
  mqttClient = esp_mqtt_client_init(&cfg);
  esp_mqtt_client_register_event(mqttClient, ESP_EVENT_ANY_ID, mqttEvento, NULL);
  esp_mqtt_client_start(mqttClient);
}

// Converte o timestamp salvo para texto ("DD/MM/AAAA" e "HH:MM:SS") e publica o JSON via MQTT
static bool publicaEventoMqtt(const EventoPassagem *ev) {
  if (!mqttClient || !mqttUp) return false;

  const char *topico = MQTT_TOPICO;

  char dataStr[16];
  char horaStr[12];
  formataData(ev->ts, ev->ts_valido != 0, dataStr, sizeof dataStr);
  formataHorario(ev->ts, ev->ts_valido != 0, horaStr, sizeof horaStr);

  char payload[224];
  snprintf(payload, sizeof payload,
           "{\"dispositivo\":\"%s\",\"seq\":%lu,\"tipo\":\"%s\",\"data\":\"%s\",\"horario\":\"%s\",\"sync\":%s}",
           DISPOSITIVO_ID,
           (unsigned long)ev->seq,
           ev->entrou ? "entrada" : "saida",
           dataStr,
           horaStr,
           ev->sync ? "true" : "false");

  ultimoPubAckId = -1;
  int msgId = esp_mqtt_client_publish(mqttClient, topico, payload, 0, 1, 0);
  if (msgId < 0) {
    ESP_LOGW(TAG, "MQTT falha ao enfileirar seq=%lu", (unsigned long)ev->seq);
    return false;
  }

  uint32_t t0 = agoraMs();
  while (mqttUp && ultimoPubAckId != msgId && decorrido(t0, agoraMs()) < 20000) {
    vTaskDelay(pdMS_TO_TICKS(50));
  }

  if (ultimoPubAckId == msgId) {
    ESP_LOGI(TAG, "MQTT OK [%s] -> %s", topico, payload);
    return true;
  }

  ESP_LOGW(TAG, "MQTT sem PUBACK para seq=%lu (vai tentar novamente)", (unsigned long)ev->seq);
  return false;
}

// Task no Core 0 responsavel por esvaziar a fila de eventos via MQTT
void taskEnvio(void *arg) {
  EventoPassagem ev;
  for (;;) {
    if (wifiUp && mqttClient == NULL) {
      iniciaMqtt();
    }

    if (wifiUp && mqttUp && espiarEvento(&ev)) {
      if (publicaEventoMqtt(&ev)) {
        confirmaEnvioEvento();
        vTaskDelay(pdMS_TO_TICKS(2100)); // espacamento entre publicacoes
        continue;
      }

      // Se falhar no meio de um envio online, garante persistencia imediata na Flash
      xSemaphoreTake(mtxEnvio, portMAX_DELAY);
      salvaFilaNvsLocked();
      xSemaphoreGive(mtxEnvio);
      vTaskDelay(pdMS_TO_TICKS(2000));
    } else {
      vTaskDelay(pdMS_TO_TICKS(150));
    }
  }
}

// ============================================================================
// CALIBRACAO E PERSISTENCIA DA CONTAGEM NA FLASH (NVS)
// ============================================================================
void carregaCorte(void) {
  uint16_t a = 0, b = 0;
  nvs_get_u16(nvs, "corte1", &a);
  nvs_get_u16(nvs, "corte2", &b);
  corte[LADO_A] = (a >= CORTE_MIN_CM && a <= CORTE_MAX_CM) ? (float)a : CORTE_PADRAO_CM;
  corte[LADO_B] = (b >= CORTE_MIN_CM && b <= CORTE_MAX_CM) ? (float)b : CORTE_PADRAO_CM;
}

void salvaCorte(int c1, int c2) {
  nvs_set_u16(nvs, "corte1", (uint16_t)c1);
  nvs_set_u16(nvs, "corte2", (uint16_t)c2);
  nvs_commit(nvs);
  corte[LADO_A] = (float)c1;
  corte[LADO_B] = (float)c2;
  ESP_LOGI(TAG, "corte salvo: S1=%d cm, S2=%d cm", c1, c2);
}

Contagem lerContagem(void) {
  Contagem c;
  xSemaphoreTake(mtx, portMAX_DELAY);
  c = cont;
  xSemaphoreGive(mtx);
  return c;
}

void gravaContagem(uint32_t e, uint32_t s, uint32_t n) {
  nvs_set_u32(nvs, "ent", e);
  nvs_set_u32(nvs, "sai", s);
  nvs_set_u32(nvs, "seq", n);
  nvs_commit(nvs);
}

// Registra a passagem: captura hora e flag de confirmacao NO MOMENTO da passagem
void registraPassagem(bool entrou) {
  uint32_t e, s, n;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (entrou) {
    cont.ent++;
  } else {
    cont.sai++;
  }
  cont.seq++;
  e = cont.ent;
  s = cont.sai;
  n = cont.seq;
  xSemaphoreGive(mtx);

  gravaContagem(e, s, n);

  bool valido = horaValida();
  uint32_t ts = (uint32_t)time(NULL);
  bool confirmada = horaSincronizada;

  EventoPassagem ev = {
    .seq = n,
    .ts = ts,
    .entrou = entrou ? 1 : 0,
    .ts_valido = valido ? 1 : 0,
    .sync = confirmada ? 1 : 0,
  };
  enfileiraEvento(ev);

  char dataStr[16];
  char horaStr[12];
  formataData(ts, valido, dataStr, sizeof dataStr);
  formataHorario(ts, valido, horaStr, sizeof horaStr);

  ESP_LOGI(TAG, "EVT {\"dispositivo\":\"%s\",\"seq\":%lu,\"tipo\":\"%s\",\"data\":\"%s\",\"horario\":\"%s\",\"sync\":%s}",
           DISPOSITIVO_ID, (unsigned long)n, entrou ? "entrada" : "saida",
           dataStr, horaStr, confirmada ? "true" : "false");

  if (s > e) {
    ESP_LOGW(TAG, "saida sem entrada correspondente (enviada normalmente como evento)");
  }
}