#include "rede.h"

static const char *TAG = "CONTADOR";

// Credenciais Wi-Fi ativas e candidatas
static char ssidRam[33];
static char senhaRam[65];
static bool candidatoAtivo = false;
static uint8_t candFalhas = 0;

// Controle interno do Wi-Fi e SNTP
static uint32_t wifiT0 = 0;
static bool sntpOn = false;

// ============================================================================
// HORA (SNTP + HORA SALVA NA FLASH)
// ============================================================================

// Guarda na flash a ultima hora conhecida (so se a hora for valida)
void salvaHoraNvs(void) {
  if (!horaValida()) return;
  nvs_set_u32(nvs, NVS_CHAVE_EPOCH, (uint32_t)time(NULL));
  nvs_commit(nvs);
}

// No boot, ajusta o relogio com a ultima hora salva (estimativa ate o SNTP responder)
void restauraHoraNvs(void) {
  uint32_t ult = nvsU32(NVS_CHAVE_EPOCH);
  if (ult > EPOCH_MIN_VALIDO) {
    struct timeval tv = { .tv_sec = (time_t)ult, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    ESP_LOGI(TAG, "hora restaurada da flash (estimada ate sincronizar)");
  }
}

// Chamado pelo SNTP quando a hora e sincronizada pela internet
static void onSntpSync(struct timeval *tv) {
  horaSincronizada = true;
  salvaHoraNvs();
  ESP_LOGI(TAG, "hora sincronizada pela internet");
}

static void iniciaSntp(void) {
  esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, "pool.ntp.org");
  esp_sntp_setservername(1, "a.st1.ntp.br");
  esp_sntp_set_time_sync_notification_cb(onSntpSync);
  esp_sntp_init();
  ESP_LOGI(TAG, "SNTP iniciado");
}

// ============================================================================
// CREDENCIAIS WI-FI NA FLASH (NVS)
// ============================================================================
void carregaCredenciais(void) {
  char nova[33] = {0}, novaSenha[65] = {0};
  nvsGetStr("nova_ssid", nova, sizeof nova);
  if (nova[0] != 0) {
    nvsGetStr("nova_senha", novaSenha, sizeof novaSenha);
    copiaStr(ssidRam, nova, sizeof ssidRam);
    copiaStr(senhaRam, novaSenha, sizeof senhaRam);
    candidatoAtivo = true;
    return;
  }

  char s[33] = {0}, p[65] = {0};
  nvsGetStr("wifi_ssid", s, sizeof s);
  nvsGetStr("wifi_senha", p, sizeof p);
  if (s[0] == 0) {
    copiaStr(s, WIFI_SSID, sizeof s);
    copiaStr(p, WIFI_SENHA, sizeof p);
  }
  copiaStr(ssidRam, s, sizeof ssidRam);
  copiaStr(senhaRam, p, sizeof senhaRam);
  candidatoAtivo = false;
}

static void promoveCandidato(void) {
  nvs_set_str(nvs, "wifi_ssid", ssidRam);
  nvs_set_str(nvs, "wifi_senha", senhaRam);
  nvs_erase_key(nvs, "nova_ssid");
  nvs_erase_key(nvs, "nova_senha");
  nvs_commit(nvs);
  candidatoAtivo = false;
  candFalhas = 0;
  ESP_LOGI(TAG, "rede nova validada e salva");
}

static void descartaCandidato(void) {
  nvs_erase_key(nvs, "nova_ssid");
  nvs_erase_key(nvs, "nova_senha");
  nvs_commit(nvs);
  candFalhas = 0;
  ESP_LOGW(TAG, "rede nova nao conectou, voltando para a principal");
  carregaCredenciais();
}

// ============================================================================
// PORTAL WEB DE CONFIGURACAO WI-FI (MODO AP + CAPTIVE PORTAL)
// ============================================================================
static void formValor(const char *body, const char *chave, char *out, size_t n) {
  out[0] = 0;
  char pat[24];
  snprintf(pat, sizeof pat, "%s=", chave);
  const char *p = strstr(body, pat);
  if (!p) return;
  p += strlen(pat);
  size_t j = 0;
  while (*p && *p != '&' && j < n - 1) {
    if (*p == '+') {
      out[j++] = ' ';
      p++;
    } else if (*p == '%' && p[1] && p[2]) {
      char h[3] = {p[1], p[2], 0};
      out[j++] = (char)strtol(h, NULL, 16);
      p += 3;
    } else {
      out[j++] = *p++;
    }
  }
  out[j] = 0;
}

static esp_err_t paginaGet(httpd_req_t *req) {
  static char html[3072];
  static wifi_ap_record_t recs[15];
  uint16_t n = 15;

  esp_wifi_scan_start(NULL, true);
  if (esp_wifi_scan_get_ap_records(&n, recs) != ESP_OK) {
    n = 0;
  }

  int p = snprintf(html, sizeof html,
    "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Contador</title></head><body style='font-family:sans-serif'>"
    "<h2>Configurar Wi-Fi</h2>"
    "<form method='POST' action='/salvar'>"
    "Rede encontrada: <select name='ssid'>");
  for (int i = 0; i < n && p < (int)sizeof html - 400; i++) {
    p += snprintf(html + p, sizeof html - p, "<option value='%s'>%s (%d dBm)</option>",
                  (char *)recs[i].ssid, (char *)recs[i].ssid, recs[i].rssi);
  }
  p += snprintf(html + p, sizeof html - p,
    "</select><br><br>"
    "Ou digite o nome da rede: <input type='text' name='manual'><br><br>"
    "Senha: <input type='password' name='senha'><br><br>"
    "<input type='submit' value='Salvar'></form></body></html>");

  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, html, p);
}

static esp_err_t salvarPost(httpd_req_t *req) {
  char body[320] = {0};
  char ssid[33] = {0}, manual[33] = {0}, senha[65] = {0};

  int r = httpd_req_recv(req, body, sizeof body - 1);
  if (r <= 0) {
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "corpo vazio");
    return ESP_FAIL;
  }

  formValor(body, "manual", manual, sizeof manual);
  formValor(body, "ssid", ssid, sizeof ssid);
  formValor(body, "senha", senha, sizeof senha);

  if (manual[0] != 0) {
    copiaStr(ssid, manual, sizeof ssid);
  }
  if (ssid[0] == 0) {
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "informe a rede");
    return ESP_FAIL;
  }

  nvs_set_str(nvs, "nova_ssid", ssid);
  nvs_set_str(nvs, "nova_senha", senha);
  nvs_commit(nvs);

  httpd_resp_send(req, "<h2>Recebido. Conectando...</h2>", HTTPD_RESP_USE_STRLEN);
  portalSalvo = true;
  return ESP_OK;
}

static void portalTask(void *arg) {
  portalSalvo = false;
  portalCancela = false;

  esp_wifi_disconnect();

  // Sobe o servidor HTTP com 16 slots de rotas para comportar todas as rotas do captive portal
  httpd_handle_t srv = NULL;
  httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
  hc.max_uri_handlers = 16;
  hc.uri_match_fn = httpd_uri_match_wildcard;

  if (httpd_start(&srv, &hc) == ESP_OK) {
    httpd_uri_t g = {.uri = "/", .method = HTTP_GET, .handler = paginaGet};
    httpd_uri_t p = {.uri = "/salvar", .method = HTTP_POST, .handler = salvarPost};
    httpd_register_uri_handler(srv, &g);
    httpd_register_uri_handler(srv, &p);
    captive_portal_register(srv, NULL);
  }

  esp_wifi_set_mode(WIFI_MODE_APSTA);

  wifi_config_t ap;
  memset(&ap, 0, sizeof ap);
  strncpy((char *)ap.ap.ssid, AP_SSID, sizeof ap.ap.ssid - 1);
  ap.ap.ssid_len = strlen(AP_SSID);
  ap.ap.authmode = WIFI_AUTH_OPEN;
  ap.ap.max_connection = 4;
  esp_wifi_set_config(WIFI_IF_AP, &ap);

  ESP_LOGI(TAG, "portal aberto: rede %s (captive portal ativo)", AP_SSID);

  uint32_t t0 = agoraMs();
  while (!portalSalvo && !portalCancela && agoraMs() - t0 < PORTAL_TIMEOUT_MS) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  if (portalSalvo) {
    vTaskDelay(pdMS_TO_TICKS(800));
  }

  esp_wifi_set_mode(WIFI_MODE_STA);
  if (srv) httpd_stop(srv);
  ESP_LOGI(TAG, "portal fechado, salvo=%d", (int)portalSalvo);

  portalAtivo = false;
  vTaskDelete(NULL);
}

void iniciaPortal(void) {
  if (!WIFI_HABILITADO) {
    aviso("WIFI DESLIGADO", "WIFI_HABILITADO=0");
    return;
  }
  if (portalAtivo) return;
  wifiPausado = false;
  portalAtivo = true;
  setTela(T_PORTAL);
  xTaskCreatePinnedToCore(portalTask, "portal", 6144, NULL, 2, NULL, 0);
}

// ============================================================================
// GERENCIAMENTO WI-FI
// ============================================================================
void wifiEvento(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    wifiUp = false;
  }
}

void ipEvento(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    wifiUp = true;
    ESP_LOGI(TAG, "Wi-Fi conectado");
  }
}

// Intervalo entre tentativas de Wi-Fi: 5s -> 10s -> 20s -> 40s -> 60s (fixo em 60s)
static uint32_t intervaloWifi(uint8_t falhas) {
  uint8_t k = falhas > 0 ? falhas - 1 : 0;
  if (k > 4) k = 4;
  uint32_t b = 5000UL << k;
  return b > 60000UL ? 60000UL : b;
}

static void wifiConecta(void) {
  wifi_config_t cfg;
  memset(&cfg, 0, sizeof cfg);
  strncpy((char *)cfg.sta.ssid, ssidRam, sizeof cfg.sta.ssid - 1);
  strncpy((char *)cfg.sta.password, senhaRam, sizeof cfg.sta.password - 1);

  esp_wifi_disconnect();
  esp_wifi_set_config(WIFI_IF_STA, &cfg);
  esp_wifi_connect();
  wifiTentando = true;
  wifiT0 = agoraMs();
  ESP_LOGI(TAG, "conectando em %s%s", ssidRam, candidatoAtivo ? " (candidata)" : "");
}

void wifiGerencia(void) {
  uint32_t agora = agoraMs();

  if (!WIFI_HABILITADO || wifiPausado) return;
  if (portalAtivo) return;

  if (wifiUp) {
    if (candidatoAtivo) {
      promoveCandidato();
    }
    wifiTentando = false;
    wifiErro = false;
    wifiFalhas = 0;
    wifiEstavaUp = true;
    if (!sntpOn) {
      iniciaSntp();
      sntpOn = true;
    }
    return;
  }

  if (wifiEstavaUp) {
    wifiEstavaUp = false;
    wifiProxima = agora + 5000;
  }

  if (wifiTentando) {
    if (agora - wifiT0 > WIFI_TIMEOUT_MS) {
      esp_wifi_disconnect();
      wifiTentando = false;
      wifiErro = true;
      wifiFalhas++;
      if (candidatoAtivo && ++candFalhas >= 3) {
        descartaCandidato();
      }
      wifiProxima = agora + intervaloWifi(wifiFalhas);
      ESP_LOGW(TAG, "Wi-Fi falhou, nova tentativa em %lu s",
               (unsigned long)(intervaloWifi(wifiFalhas) / 1000));
    }
    return;
  }

  if (agora >= wifiProxima && ssidRam[0] != 0) {
    wifiConecta();
  }
}

const char *textoWifi(void) {
  if (!WIFI_HABILITADO || wifiPausado) return "WIFI OFF";
  if (wifiUp)   return "WIFI OK";
  if (wifiErro) return "WIFI FALHOU";
  return "WIFI --";
}