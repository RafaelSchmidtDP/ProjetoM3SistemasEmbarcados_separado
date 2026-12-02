/*
 * CONTADOR BIDIRECIONAL DE VISITANTES - ESP-IDF 6.1
 * Hardware: ESP32 + OLED SH1106 1.3" (I2C 0x3C) + 3 botoes + 2x HC-SR04
 * Logica: S1 -> S2 = entrada | S2 -> S1 = saida
 * Telemetria: envia eventos individuais via MQTT (EMQX Cloud, TLS)
 * Persistencia offline: fila circular de ate 256 eventos salva na Flash (NVS)
 * Menu protegido por senha de 5 digitos (padrao de fabrica: 00000)
 */
#include "config.h"
#include "dados.h"
#include "rede.h"
#include "sensores.h"
#include "interface.h"

static const char *TAG = "CONTADOR";

// Ponto de entrada principal do firmware
void app_main(void) {
  // 1. Inicializa memoria flash (NVS) e carrega contadores, cortes, Wi-Fi, hora e fila offline
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  ESP_ERROR_CHECK(nvs_open("contador", NVS_READWRITE, &nvs));

  // Imprime os MACs da placa no monitor serial (STA e AP)
  uint8_t mac_sta[6], mac_ap[6];
  esp_read_mac(mac_sta, ESP_MAC_WIFI_STA);
  esp_read_mac(mac_ap, ESP_MAC_WIFI_SOFTAP);
  ESP_LOGI(TAG, "MAC STA: %02X:%02X:%02X:%02X:%02X:%02X",
           mac_sta[0], mac_sta[1], mac_sta[2], mac_sta[3], mac_sta[4], mac_sta[5]);
  ESP_LOGI(TAG, "MAC AP:  %02X:%02X:%02X:%02X:%02X:%02X",
           mac_ap[0], mac_ap[1], mac_ap[2], mac_ap[3], mac_ap[4], mac_ap[5]);

  cont.ent = nvsU32("ent");
  cont.sai = nvsU32("sai");
  cont.seq = nvsU32("seq");
  carregaCorte();
  carregaCredenciais();
  restauraHoraNvs();
  carregaFilaNvs();

  // 2. Configura fuso horario (Brasilia UTC-3) e semaforos
  setenv("TZ", "<-03>3", 1);
  tzset();
  mtx = xSemaphoreCreateMutex();
  mtxEnvio = xSemaphoreCreateMutex();

  // 3. Configura botoes, sensores ultrassonicos e display OLED
  gpio_config_t btn = {
    .pin_bit_mask = (1ULL << BTN_CIMA) | (1ULL << BTN_BAIXO) | (1ULL << BTN_OK),
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
  };
  gpio_config(&btn);

  iniciaSensores();

  if (oledInit() != ESP_OK) {
    ESP_LOGE(TAG, "OLED nao iniciou: verifique SDA/SCL, 3V3 e GND");
  }
  mostraLinhas("INICIANDO...", "", "");
  telaLigada = true;
  ultimaTecla = agoraMs();
  if (!TELA_INICIA_ACESA) {
    telaDesliga();
  }

  // 4. Inicializa pilha de rede Wi-Fi (STA + AP para portal)
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifiEvento, NULL, NULL));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ipEvento, NULL, NULL));

  // So liga o radio Wi-Fi se WIFI_HABILITADO for 1
  if (WIFI_HABILITADO) {
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
  } else {
    ESP_LOGW(TAG, "Wi-Fi DESABILITADO (modo teste de consumo)");
  }

  // 5. Inicia as tasks paralelas (Core 1: tempo real | Core 0: rede/MQTT)
  xTaskCreatePinnedToCore(taskContagem, "contagem", 4096, NULL, 4, NULL, 1);
  xTaskCreatePinnedToCore(taskUI,       "ui",       4096, NULL, 3, NULL, 1);
  xTaskCreatePinnedToCore(taskEnvio,    "envio",    8192, NULL, 2, NULL, 0);

  ESP_LOGI(TAG, "Contador %s iniciado. Corte S1=%.0f cm, S2=%.0f cm, seq=%lu, pendentes=%d",
           DISPOSITIVO_ID, corte[LADO_A], corte[LADO_B], (unsigned long)cont.seq, envCount);
}