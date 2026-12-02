#include "interface.h"
#include "rede.h"
#include "sensores.h"

static const char *TAG = "CONTADOR";

// ============================================================================
// FONTE GRAFICA 5x7 (ASCII 32..95 PARA O DISPLAY OLED)
// ============================================================================
static const uint8_t FONTE[64][5] = {
  {0x00,0x00,0x00,0x00,0x00}, // (espaco)
  {0x00,0x00,0x5F,0x00,0x00}, // !
  {0x00,0x07,0x00,0x07,0x00}, // "
  {0x14,0x7F,0x14,0x7F,0x14}, // #
  {0x24,0x2A,0x7F,0x2A,0x12}, // $
  {0x23,0x13,0x08,0x64,0x62}, // %
  {0x36,0x49,0x55,0x22,0x50}, // &
  {0x00,0x05,0x03,0x00,0x00}, // '
  {0x00,0x1C,0x22,0x41,0x00}, // (
  {0x00,0x41,0x22,0x1C,0x00}, // )
  {0x08,0x2A,0x1C,0x2A,0x08}, // *
  {0x08,0x08,0x3E,0x08,0x08}, // +
  {0x00,0x50,0x30,0x00,0x00}, // ,
  {0x08,0x08,0x08,0x08,0x08}, // -
  {0x00,0x60,0x60,0x00,0x00}, // .
  {0x20,0x10,0x08,0x04,0x02}, // /
  {0x3E,0x51,0x49,0x45,0x3E}, // 0
  {0x00,0x42,0x7F,0x40,0x00}, // 1
  {0x42,0x61,0x51,0x49,0x46}, // 2
  {0x21,0x41,0x45,0x4B,0x31}, // 3
  {0x18,0x14,0x12,0x7F,0x10}, // 4
  {0x27,0x45,0x45,0x45,0x39}, // 5
  {0x3C,0x4A,0x49,0x49,0x30}, // 6
  {0x01,0x71,0x09,0x05,0x03}, // 7
  {0x36,0x49,0x49,0x49,0x36}, // 8
  {0x06,0x49,0x49,0x29,0x1E}, // 9
  {0x00,0x36,0x36,0x00,0x00}, // :
  {0x00,0x56,0x36,0x00,0x00}, // ;
  {0x08,0x14,0x22,0x41,0x00}, // <
  {0x14,0x14,0x14,0x14,0x14}, // =
  {0x00,0x41,0x22,0x14,0x08}, // >
  {0x02,0x01,0x51,0x09,0x06}, // ?
  {0x32,0x49,0x79,0x41,0x3E}, // @
  {0x7E,0x11,0x11,0x11,0x7E}, // A
  {0x7F,0x49,0x49,0x49,0x36}, // B
  {0x3E,0x41,0x41,0x41,0x22}, // C
  {0x7F,0x41,0x41,0x22,0x1C}, // D
  {0x7F,0x49,0x49,0x49,0x41}, // E
  {0x7F,0x09,0x09,0x09,0x01}, // F
  {0x3E,0x41,0x49,0x49,0x7A}, // G
  {0x7F,0x08,0x08,0x08,0x7F}, // H
  {0x00,0x41,0x7F,0x41,0x00}, // I
  {0x20,0x40,0x41,0x3F,0x01}, // J
  {0x7F,0x08,0x14,0x22,0x41}, // K
  {0x7F,0x40,0x40,0x40,0x40}, // L
  {0x7F,0x02,0x0C,0x02,0x7F}, // M
  {0x7F,0x04,0x08,0x10,0x7F}, // N
  {0x3E,0x41,0x41,0x41,0x3E}, // O
  {0x7F,0x09,0x09,0x09,0x06}, // P
  {0x3E,0x41,0x51,0x21,0x5E}, // Q
  {0x7F,0x09,0x19,0x29,0x46}, // R
  {0x46,0x49,0x49,0x49,0x31}, // S
  {0x01,0x01,0x7F,0x01,0x01}, // T
  {0x3F,0x40,0x40,0x40,0x3F}, // U
  {0x1F,0x20,0x40,0x20,0x1F}, // V
  {0x3F,0x40,0x38,0x40,0x3F}, // W
  {0x63,0x14,0x08,0x14,0x63}, // X
  {0x07,0x08,0x70,0x08,0x07}, // Y
  {0x61,0x51,0x49,0x45,0x43}, // Z
  {0x00,0x00,0x00,0x00,0x00}, // [
  {0x00,0x00,0x00,0x00,0x00}, // \ barra
  {0x00,0x00,0x00,0x00,0x00}, // ]
  {0x00,0x00,0x00,0x00,0x00}, // ^
  {0x80,0x80,0x80,0x80,0x80}, // _
};

static const char *ITENS[N_ITENS] = {
  "1 TESTAR SENSORES", "2 CALIBRAR CORTE", "3 CONFIGURAR WIFI",
  "4 ZERAR CONTAGEM",  "5 DESLIGAR TELA",  "6 PAUSAR WIFI",
  "7 SAIR DO MENU"
};
static const int BTN_PINOS[3] = {BTN_CIMA, BTN_BAIXO, BTN_OK};

// Handles e framebuffer do display OLED SH1106
static i2c_master_bus_handle_t i2cBus = NULL;
static esp_lcd_panel_io_handle_t oledIo = NULL;
static esp_lcd_panel_handle_t oledPanel = NULL;
static uint8_t fb[OLED_W * OLED_H / 8];
static int itemMenu = 0;
static int opcaoZerar = 1;
static char avisoBufTmp[1] = "";  // reservado (nao usado)

// Variaveis temporarias da tela de calibracao
static int calValor[2] = {CORTE_PADRAO_CM, CORTE_PADRAO_CM};
static int calCampo = 0;

// Senha digitada para entrar no menu (5 digitos + terminador) e posicao do cursor
static char senhaDig[6] = "00000";
static int senhaPos = 0;
static int opcaoSenhaErro = 0;   // 0 = tentar novamente, 1 = sair

// ============================================================================
// DRIVER GRAFICO DO DISPLAY OLED SH1106 (I2C)
// ============================================================================
esp_err_t oledInit(void) {
  i2c_master_bus_config_t bus_cfg = {
    .i2c_port = I2C_NUM_0,
    .sda_io_num = I2C_SDA,
    .scl_io_num = I2C_SCL,
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
  };
  esp_err_t err = i2c_new_master_bus(&bus_cfg, &i2cBus);
  if (err != ESP_OK) return err;

  esp_lcd_panel_io_i2c_config_t io_cfg = {
    .dev_addr = OLED_ADDR,
    .scl_speed_hz = 400000,
    .control_phase_bytes = 1,
    .dc_bit_offset = 6,
    .lcd_cmd_bits = 8,
    .lcd_param_bits = 8,
  };
  err = esp_lcd_new_panel_io_i2c(i2cBus, &io_cfg, &oledIo);
  if (err != ESP_OK) return err;

  esp_lcd_panel_sh1106_config_t sh_cfg = {
    .height = OLED_H,
  };
  esp_lcd_panel_dev_config_t pcfg = {
    .reset_gpio_num = -1,
    .bits_per_pixel = 1,
    .vendor_config = &sh_cfg,
  };
  err = esp_lcd_new_panel_sh1106(oledIo, &pcfg, &oledPanel);
  if (err != ESP_OK) return err;

  err = esp_lcd_panel_reset(oledPanel);
  if (err != ESP_OK) return err;
  err = esp_lcd_panel_init(oledPanel);
  if (err != ESP_OK) return err;

  return esp_lcd_panel_disp_on_off(oledPanel, true);
}

static esp_err_t enviaFb(void) {
  if (!oledPanel) return ESP_ERR_INVALID_STATE;
  for (int y = 0; y < OLED_H; y += 8) {
    esp_err_t err = esp_lcd_panel_draw_bitmap(oledPanel, 0, y, OLED_W, y + 8,
                                              fb + (y / 8) * OLED_W);
    if (err != ESP_OK) return err;
  }
  return ESP_OK;
}

static void limpaFb(void) { memset(fb, 0, sizeof fb); }

static void pixel(int x, int y) {
  if (x < 0 || x >= OLED_W || y < 0 || y >= OLED_H) return;
  fb[x + (y / 8) * OLED_W] |= (1 << (y & 7));
}

static void desenhaChar(int x, int y, char c, int esc) {
  c = (char)toupper((unsigned char)c);
  if (c < 32 || c > 95) c = 32;
  const uint8_t *g = FONTE[c - 32];
  for (int cx = 0; cx < 5; cx++) {
    for (int cy = 0; cy < 7; cy++) {
      if ((g[cx] >> cy) & 1) {
        for (int dx = 0; dx < esc; dx++) {
          for (int dy = 0; dy < esc; dy++) {
            pixel(x + cx * esc + dx, y + cy * esc + dy);
          }
        }
      }
    }
  }
}

static void escreve(int x, int y, const char *s, int esc) {
  for (; *s; s++) {
    desenhaChar(x, y, *s, esc);
    x += 6 * esc;
  }
}

static int larg(const char *s, int esc) {
  int n = (int)strlen(s);
  return n ? n * 6 * esc - esc : 0;
}

static void linhaH(int y) {
  for (int x = 0; x < OLED_W; x++) pixel(x, y);
}

void mostraLinhas(const char *a, const char *b, const char *c) {
  limpaFb();
  escreve(0, 8, a, 1);
  escreve(0, 28, b, 1);
  escreve(0, 48, c, 1);
  (void)enviaFb();
}

static void telaLiga(void) {
  ultimaTecla = agoraMs();
  if (!telaLigada && oledPanel) {
    esp_err_t e = esp_lcd_panel_disp_on_off(oledPanel, true);
    telaLigada = true;
    (void)enviaFb();
    ESP_LOGI(TAG, "tela acesa, erro = %s", esp_err_to_name(e));
  }
}

void telaDesliga(void) {
  if (!oledPanel) return;
  esp_err_t e = esp_lcd_panel_disp_on_off(oledPanel, false);
  telaLigada = false;
  ESP_LOGI(TAG, "tela apagada, erro = %s", esp_err_to_name(e));
}

// ============================================================================
// TELAS DO MENU
// ============================================================================
static void desenhaNormal(void) {
  char hora[8] = "--:--";
  if (horaValida()) {
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(hora, sizeof hora, "%H:%M", &tm);
    if (!horaSincronizada) strcat(hora, "?");
  }

  escreve(0, 0, textoWifi(), 1);
  escreve(OLED_W - larg(hora, 1), 0, hora, 1);
  linhaH(11);

  if (!horaValida()) {
    escreve((OLED_W - larg("SEM HORA", 1)) / 2, 30, "SEM HORA", 1);
    escreve((OLED_W - larg("CONECTE NO WIFI", 1)) / 2, 44, "CONECTE NO WIFI", 1);
    return;
  }

  Contagem c = lerContagem();
  uint32_t visitantes = (c.ent > c.sai) ? c.ent : c.sai;

  escreve((OLED_W - larg("VISITANTES", 1)) / 2, 14, "VISITANTES", 1);
  if (c.sai > c.ent) {
    escreve(0, 14, "!", 1);
  }

  char num[12];
  snprintf(num, sizeof num, "%lu", (unsigned long)visitantes);
  int esc = strlen(num) <= 4 ? 4 : 3;
  escreve((OLED_W - larg(num, esc)) / 2, 24, num, esc);

  char rod[32];
  snprintf(rod, sizeof rod, "ENT %lu  SAI %lu",
           (unsigned long)c.ent, (unsigned long)c.sai);
  escreve((OLED_W - larg(rod, 1)) / 2, 56, rod, 1);
}

static void desenhaMenu(void) {
  escreve(0, 0, "MENU", 1);
  linhaH(11);
  int ini = itemMenu >= 4 ? itemMenu - 3 : 0;
  for (int i = 0; i < 4; i++) {
    int idx = ini + i;
    int y = 18 + i * 11;
    if (idx == itemMenu) escreve(0, y, ">", 1);
    escreve(10, y, ITENS[idx], 1);
  }
}

static void desenhaTeste(void) {
  char b[24];
  escreve(0, 0, "TESTE SENSORES", 1);
  linhaH(11);

  if (dist[LADO_A] < 0) snprintf(b, sizeof b, "S1: SEM ECO  LIM %d", (int)corte[LADO_A]);
  else                  snprintf(b, sizeof b, "S1: %3d  LIM %3d",
                                 (int)(dist[LADO_A] + 0.5f), (int)corte[LADO_A]);
  escreve(0, 18, b, 1);

  if (dist[LADO_B] < 0) snprintf(b, sizeof b, "S2: SEM ECO  LIM %d", (int)corte[LADO_B]);
  else                  snprintf(b, sizeof b, "S2: %3d  LIM %3d",
                                 (int)(dist[LADO_B] + 0.5f), (int)corte[LADO_B]);
  escreve(0, 30, b, 1);

  snprintf(b, sizeof b, "MEDICOES/S: %d", medicoesPorSeg);
  escreve(0, 44, b, 1);
  escreve(0, 56, "OK = VOLTAR", 1);
}

static void desenhaCalib(void) {
  char l1[24], l2[24];
  snprintf(l1, sizeof l1, "S1 CORTE %3d CM", calValor[LADO_A]);
  snprintf(l2, sizeof l2, "S2 CORTE %3d CM", calValor[LADO_B]);

  escreve(0, 0, "CALIBRAR CORTE", 1);
  linhaH(11);
  escreve(0, 22, calCampo == 0 ? ">" : " ", 1);
  escreve(8, 22, l1, 1);
  escreve(0, 36, calCampo == 1 ? ">" : " ", 1);
  escreve(8, 36, l2, 1);
  escreve(0, 52, calCampo == 0 ? "CIMA/BAIXO  OK=PROX" : "CIMA/BAIXO  OK=SALVA", 1);
}

static void desenhaAviso(void) {
  escreve(0, 0, "AVISO", 1);
  linhaH(11);
  escreve(0, 22, avisoBuf1, 1);
  escreve(0, 36, avisoBuf2, 1);
  escreve(0, 52, "OK = VOLTAR", 1);
}

static void desenhaPortal(void) {
  escreve(0, 0, "CONFIG WIFI", 1);
  linhaH(11);
  escreve(0, 20, "REDE: CONTADOR UC", 1);
  escreve(0, 34, "ACESSE 192.168.4.1", 1);
  escreve(0, 52, "OK = CANCELAR", 1);
}

static void desenhaZerar(void) {
  escreve(0, 0, "ZERAR CONTAGEM?", 1);
  escreve(0, 20, "ZERA ENT E SAI", 1);
  escreve(opcaoZerar == 0 ? 10 : 70, 50, ">", 1);
  escreve(20, 50, "SIM", 1);
  escreve(80, 50, "NAO", 1);
}

// Tela de digitacao da senha: 5 digitos, CIMA/BAIXO muda o digito, OK avanca
static void desenhaSenha(void) {
  escreve(0, 0, "DIGITE A SENHA", 1);
  linhaH(11);
  for (int i = 0; i < 5; i++) {
    char d[2] = {senhaDig[i], 0};
    int x = 19 + i * 20;
    escreve(x, 22, d, 2);
    if (i == senhaPos) {
      for (int dx = 0; dx < 10; dx++) pixel(x + dx, 40);
    }
  }
  escreve(0, 52, senhaPos < 4 ? "CIMA/BAIXO  OK=PROX" : "CIMA/BAIXO  OK=ENTRA", 1);
}

static void desenhaSenhaErro(void) {
  escreve(0, 0, "SENHA ERRADA", 1);
  linhaH(11);
  escreve(0, 24, opcaoSenhaErro == 0 ? ">" : " ", 1);
  escreve(10, 24, "TENTAR NOVAMENTE", 1);
  escreve(0, 38, opcaoSenhaErro == 1 ? ">" : " ", 1);
  escreve(10, 38, "SAIR", 1);
  escreve(0, 52, "OK = CONFIRMAR", 1);
}

// --- Leitura dos 3 botoes com debounce e repeticao continua ---
static bool pressionou(int i) {
  static bool ant[3] = {true, true, true};
  static uint32_t ult[3] = {0, 0, 0};
  bool nivel = gpio_get_level(BTN_PINOS[i]);
  bool borda = !nivel && ant[i];
  ant[i] = nivel;
  uint32_t ag = agoraMs();
  if (borda && ag - ult[i] > 200) {
    ult[i] = ag;
    return true;
  }
  return false;
}

static bool repeteBotao(int i, uint32_t agora) {
  static uint32_t desde[2] = {0, 0};
  static uint32_t ult[2] = {0, 0};
  if (gpio_get_level(BTN_PINOS[i]) != 0) {
    desde[i] = 0;
    return false;
  }
  if (desde[i] == 0) {
    desde[i] = agora;
    ult[i] = agora;
    return false;
  }
  if (agora - desde[i] < 800) return false;
  if (agora - ult[i] >= 100) {
    ult[i] = agora;
    return true;
  }
  return false;
}

static void limpaSenha(void) {
  strcpy(senhaDig, "00000");
  senhaPos = 0;
}

static void executaItem(void) {
  switch (itemMenu) {
    case 0:
      setTela(T_TESTE);
      break;
    case 1:
      calValor[LADO_A] = (int)corte[LADO_A];
      calValor[LADO_B] = (int)corte[LADO_B];
      calCampo = 0;
      setTela(T_CALIB);
      break;
    case 2:
      iniciaPortal();
      break;
    case 3:
      opcaoZerar = 1;
      setTela(T_ZERAR);
      break;
    case 4:
      setTela(T_NORMAL);
      telaDesliga();
      break;
    case 5:
      wifiPausado = !wifiPausado;
      if (wifiPausado) {
        esp_wifi_disconnect();
        wifiUp = false;
        wifiTentando = false;
        aviso("WIFI PAUSADO", "MODO OFFLINE ATIVO");
      } else {
        wifiFalhas = 0;
        wifiProxima = 0;
        aviso("WIFI ATIVADO", "RECONECTANDO...");
      }
      break;
    case 6:
      setTela(T_NORMAL);
      break;
  }
  ultimaTecla = agoraMs();
}

static void trataTeclas(bool cima, bool baixo, bool ok, int passo) {
  ultimaTecla = agoraMs();
  switch (tela) {
    case T_NORMAL:
      // OK na tela principal pede a senha antes de abrir o menu
      if (ok) {
        limpaSenha();
        setTela(T_SENHA);
      }
      break;

    case T_SENHA:
      if (cima)  senhaDig[senhaPos] = (char)('0' + (senhaDig[senhaPos] - '0' + 1) % 10);
      if (baixo) senhaDig[senhaPos] = (char)('0' + (senhaDig[senhaPos] - '0' + 9) % 10);
      if (ok) {
        if (senhaPos < 4) {
          senhaPos++;
        } else if (strcmp(senhaDig, SENHA_FABRICA) == 0) {
          limpaSenha();
          itemMenu = 0;
          setTela(T_MENU);
        } else {
          opcaoSenhaErro = 0;
          setTela(T_SENHA_ERRO);
        }
      }
      break;

    case T_SENHA_ERRO:
      if (cima || baixo) opcaoSenhaErro = 1 - opcaoSenhaErro;
      if (ok) {
        limpaSenha();
        if (opcaoSenhaErro == 0) {
          setTela(T_SENHA);
        } else {
          setTela(T_NORMAL);
        }
      }
      break;

    case T_MENU:
      if (cima)  itemMenu = (itemMenu + N_ITENS - 1) % N_ITENS;
      if (baixo) itemMenu = (itemMenu + 1) % N_ITENS;
      if (ok)    executaItem();
      break;

    case T_TESTE:
      if (ok) setTela(T_MENU);
      break;

    case T_CALIB:
      if (cima) {
        calValor[calCampo] += passo;
        if (calValor[calCampo] > CORTE_MAX_CM) calValor[calCampo] = CORTE_MAX_CM;
      }
      if (baixo) {
        calValor[calCampo] -= passo;
        if (calValor[calCampo] < CORTE_MIN_CM) calValor[calCampo] = CORTE_MIN_CM;
      }
      if (ok) {
        if (calCampo == 0) {
          calCampo = 1;
        } else {
          salvaCorte(calValor[LADO_A], calValor[LADO_B]);
          char l2[24];
          snprintf(l2, sizeof l2, "S1 %d  S2 %d CM", calValor[LADO_A], calValor[LADO_B]);
          aviso("CORTE SALVO", l2);
        }
      }
      break;

    case T_PORTAL:
      if (ok) portalCancela = true;
      break;

    case T_ZERAR:
      if (cima || baixo) opcaoZerar = 1 - opcaoZerar;
      if (ok) {
        if (opcaoZerar == 0) {
          uint32_t n;
          xSemaphoreTake(mtx, portMAX_DELAY);
          cont.ent = 0;
          cont.sai = 0;
          n = cont.seq;
          xSemaphoreGive(mtx);
          gravaContagem(0, 0, n);
          ESP_LOGI(TAG, "contagem local zerada (seq continua em %lu)", (unsigned long)n);
        }
        setTela(T_MENU);
      }
      break;

    case T_AVISO:
      if (ok) setTela(T_MENU);
      break;

    default:
      break;
  }
}

// Task no Core 1 responsavel pela interface OLED, botoes, supervisao do Wi-Fi e salvamento da hora
void taskUI(void *arg) {
  uint32_t tDesenho = 0;
  uint32_t tSalvaHora = 0;
  ultimaTecla = agoraMs();
  for (;;) {
    uint32_t agora = agoraMs();

    // Salva a hora na flash periodicamente (estimativa para uma proxima religada)
    if (agora - tSalvaHora >= INTERVALO_SALVA_HORA_MS) {
      tSalvaHora = agora;
      salvaHoraNvs();
    }

    atualizaTaxa(agora);
    wifiGerencia();

    if (tela == T_PORTAL && !portalAtivo) {
      carregaCredenciais();
      wifiTentando = false;
      wifiErro = false;
      wifiFalhas = 0;
      wifiEstavaUp = false;
      wifiProxima = 0;
      ultimaTecla = agora;
      if (portalSalvo) {
        aviso("WIFI SALVO", "CONECTANDO...");
      } else {
        aviso("PORTAL FECHADO", "MANTIDA A REDE ANTIGA");
      }
    }

    bool r0 = repeteBotao(0, agora);
    bool r1 = repeteBotao(1, agora);
    bool cima  = pressionou(0) || r0;
    bool baixo = pressionou(1) || r1;
    bool ok    = pressionou(2);
    int passo  = (r0 || r1) ? PASSO_RAPIDO_CM : PASSO_CM;

    if (cima || baixo || ok) {
      if (!telaLigada) {
        telaLiga();
      } else if (decorrido(ultimaTecla, agora) >= 300) {
        trataTeclas(cima, baixo, ok, passo);
      }
    }

    // Volta para a tela principal se ficar parado no menu, na senha ou no erro
    if (tela != T_NORMAL && tela != T_PORTAL && tela != T_TESTE &&
        decorrido(ultimaTecla, agora) > TIMEOUT_MENU_MS) {
      setTela(T_NORMAL);
    }
    if (telaLigada && agora - tDesenho >= 150) {
      tDesenho = agora;
      limpaFb();
      switch (tela) {
        case T_NORMAL:     desenhaNormal();    break;
        case T_MENU:       desenhaMenu();      break;
        case T_TESTE:      desenhaTeste();     break;
        case T_CALIB:      desenhaCalib();     break;
        case T_ZERAR:      desenhaZerar();     break;
        case T_AVISO:      desenhaAviso();     break;
        case T_PORTAL:     desenhaPortal();    break;
        case T_SENHA:      desenhaSenha();     break;
        case T_SENHA_ERRO: desenhaSenhaErro(); break;
        default: break;
      }

      (void)enviaFb();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}