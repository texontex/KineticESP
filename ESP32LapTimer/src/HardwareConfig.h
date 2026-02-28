#pragma once

#include <stdint.h>

/// --- LISTA DE TARJETAS DISPONIBLES ---
#define BOARD_DEFAULT 1
#define BOARD_OLD 2
#define BOARD_TTGO_LORA 3
#define BOARD_WROOM 4
#define BOARD_KINETIC 5  // [ADD] Definimos Kinetic como una nueva opción

/// --- SELECCIÓN DE TARJETA ---
/// Aquí forzamos al sistema a usar tu configuración personalizada.
#ifndef BOARD
#define BOARD BOARD_KINETIC // [MOD] Cambiado de DEFAULT a KINETIC para activar tus pines
#endif

/// Si no tienes una pantalla física conectada, comenta la siguiente línea con //
/// Por ahora la dejamos activa por si decides agregarla después.
#define OLED

// --- CONFIGURACIÓN DE RED ---
#define WIFI_MODE_ACCESSPOINT
// [MOD] Nombre personalizado para tu red WiFi
#define WIFI_AP_NAME "Kinetic_LapTimer" 

// Datos para modo cliente (si decides conectar el laptimer al WiFi de tu casa)
//#define WIFI_MODE_CLIENT
#define WIFI_SSID "testnetwork"
#define WIFI_PASSWORD "testpassword"

/// Soporte para Bluetooth (Consume mucha memoria, desactivado por ahora)
//#define USE_BLUETOOTH
#define BLUETOOTH_NAME WIFI_AP_NAME

/// Envía datos por el cable USB. Útil para ver tiempos en la PC (LiveTime).
#define USE_SERIAL_OUTPUT

// Soporte para protocolo TCP (Para versiones específicas de la App)
//#define USE_TCP

// Permite actualizar el código del ESP32 sin cables, a través de WiFi.
#define USE_ARDUINO_OTA

// --- AJUSTES AVANZADOS (SOLO PARA EXPERTOS) ---

#define EEPROM_VERSION_NUMBER 9 

// [MOD] Como solo usas un SP331RX, limitamos esto a 1 para ahorrar procesador.
#define MAX_NUM_RECEIVERS 6 

#define VOLTAGE_UPDATE_INTERVAL_MS 1000 
#define MIN_TUNE_TIME 30000 
#define MAX_UDP_CLIENTS 5
#define MAX_TCP_CLIENTS 5
#define MAX_LAPS_NUM 100 

// [AJUSTE KINETIC] Valores de calibración RSSI. 
// El ESP32 lee de 0 a 4095. Estos valores definen el rango "útil".
#define RSSI_ADC_READING_MAX 3000
#define RSSI_ADC_READING_MIN 500

#define CRASH_COUNT_RESET_TIME_MS 300000

// --- INYECCIÓN DE PINES KINETIC ---
// Si el sistema detecta que elegimos BOARD_KINETIC, aplicamos tus pines 
// antes de que cargue cualquier otro archivo.
#if BOARD == BOARD_KINETIC
    #define VRX_SCK 14
    #define VRX_MOSI 12
    #define CS1 16
    #define ADC1_GPIO 36
    #define BEEPER 27
    #define LEDs 2
    // [ADD] Pines para tu pantalla OLED (I2C estándar en DevKit V1)
    #define I2C_SDA 21
    #define I2C_SCL 22
#endif

#include "targets/target.h" // El cargador de archivos (Debe ir siempre al final)

void InitHardwarePins();
extern uint8_t CS_PINS[MAX_NUM_RECEIVERS];