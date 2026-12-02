#ifndef CONTADOR_CONFIG_H
#define CONTADOR_CONFIG_H

// ============================================================================
// SECAO 1: BIBLIOTECAS E CONFIGURACOES GERAIS
// ============================================================================
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "captive_portal.h"
#include "mqtt_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_sh1106.h"

// Identificador desta unidade (vai no campo "dispositivo" do JSON)
#define DISPOSITIVO_ID  "UC-01"

// Broker EMQX Cloud com TLS (porta 8883)
#define MQTT_BROKER_URI "mqtts://g1199241.ala.us-east-1.emqxsl.com:8883"
#define AIO_USERNAME    "uc01"                        // usuario criado no EMQX
#define AIO_KEY         "uc0123"                      // senha desse usuario
#define MQTT_TOPICO     "contador/uc01/eventos"       // a regra do EMQX escuta este topico

// Rede Wi-Fi padrao (usada apenas se a flash ainda nao tiver rede salva)
#define WIFI_SSID       "SUA_REDE"
#define WIFI_SENHA      "SUA_SENHA"
#define AP_SSID         "Contador_UC"

// 0 = nao liga Wi-Fi nem MQTT (teste de consumo/offline). 1 = funcionamento normal
#define WIFI_HABILITADO 1

// Senha de 5 digitos para entrar no menu (padrao de fabrica)
#define SENHA_FABRICA   "00000"

#define WIFI_TIMEOUT_MS         20000
#define PORTAL_TIMEOUT_MS       (180 * 1000)
#define EPOCH_MIN_VALIDO        1700000000UL   // timestamps abaixo disso = relogio sem hora
#define NVS_CHAVE_EPOCH         "ult_epoch"    // ultima hora conhecida, guardada na flash
#define NVS_CHAVE_FILA          "fila_ev"      // chave NVS para fila de eventos offline
#define INTERVALO_SALVA_HORA_MS 600000UL       // salva a hora na flash a cada 10 min

// Pinos dos sensores ultrassonicos HC-SR04
#define PIN_TRIG_A  22                 // Sensor 1 (S1)
#define PIN_ECHO_A  26
#define PIN_TRIG_B  14                 // Sensor 2 (S2)
#define PIN_ECHO_B  13

// Limites de calibracao da distancia de corte (cm)
#define CORTE_PADRAO_CM   100
#define CORTE_MIN_CM      40
#define CORTE_MAX_CM      200
#define PASSO_CM          1              // incremento com 1 toque
#define PASSO_RAPIDO_CM   5              // incremento segurando o botao

// Parametros fisicos e de contingencia dos sensores
#define DISTANCIA_MIN_CM     4.0f        // abaixo disso = ruido/anelamento do transdutor
#define DISTANCIA_MAX_CM     380.0f      // acima disso = eco tardio descartado
#define ECHO_SEM_RETORNO_CM  999.0f      // valor substituto na mediana quando eco nao volta (-1)
#define TIMEOUT_ECHO_US      24000       // limite de espera do pulso ECHO (~4 m)
#define INTERVALO_PULSO_MS   60          // intervalo entre S1 e S2 para evitar interferencia cruzada

// Parametros da maquina de deteccao de passagem
#define CONFIRMA_OCUPADO_MS  100         // leitura abaixo do corte confirmada apos 100 ms
#define SOLTA_OCUPADO_MS     200         // tempo sem leitura abaixo do corte para liberar o feixe
#define JANELA_CRUZAMENTO_MS 1500        // tempo maximo entre S1 e S2 para validar passagem
#define REENTRADA_MS         300         // bloqueia duplo disparo se a mesma pessoa oscilar no feixe
#define MAX_FILA             6           // fila simultanea de pessoas cruzando o mesmo feixe
#define MAX_FILA_ENVIO       256         // capacidade da fila de eventos (RAM + Flash NVS offline)
#define DEBUG_EVENTOS        1           // 1 = imprime logs detalhados no monitor serial

#define LADO_A 0                         // indice do Sensor 1
#define LADO_B 1                         // indice do Sensor 2

// Pinos dos botoes e do barramento I2C do OLED
#define BTN_CIMA  27
#define BTN_BAIXO 23
#define BTN_OK    5 //5
#define I2C_SDA   33   //21
#define I2C_SCL   32 // 22
#define OLED_ADDR 0x3C
#define OLED_W    128
#define OLED_H    64

// Temporizadores da interface
#define TIMEOUT_MENU_MS   30000          // volta para tela principal apos 30 s no menu/senha
#define TELA_INICIA_ACESA 1              // 1 = liga OLED no boot, 0 = inicia apagado

#define N_ITENS 7

#endif