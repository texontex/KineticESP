/*
 * Configuración de Hardware para Kinetic Lap Timer
 * Optimizado para ESP32 DevKit V1 (30 pines) + SP331RX
 */

// 1. AVISO SONORO Y VISUAL
#define BEEPER 27      // Pin para un zumbador (Buzzer)
#define LEDs 2         // El LED azul que ya trae tu placa integrado

// 2. BUS SPI: Órdenes del ESP32 hacia el SP331RX
#define VRX_SCK 14     // Reloj de comunicación
#define VRX_MOSI 12    // Datos de salida (cambio de canales)

// 3. SELECTORES DE CHIP (CS)
// Como solo usaremos un receptor, solo activamos el CS1
#define CS1 16         
#define CS2 -1
#define CS3 -1
#define CS4 -1
#define CS5 -1
#define CS6 -1

// 4. LECTURA DE SEÑAL (RSSI)
// El SP331RX entrega una señal analógica que el ESP32 traduce a números
#define ADC1 ADC1_CHANNEL_0 // El canal interno del ESP32 para el GPIO 36
#define ADC1_GPIO 36       // Tu pin físico "VP"

// 5. LIMPIEZA DE PANTALLA
#define OLED

// 6. ACTUALIZACIONES POR AIRE (OTA)
// Permite cargar código nuevo por Wi-Fi una vez que el laptimer esté cerrado
#ifndef USE_ARDUINO_OTA
#define USE_ARDUINO_OTA
#endif