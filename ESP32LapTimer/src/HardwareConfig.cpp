// Incluimos la configuración maestra donde definimos que usamos la BOARD_KINETIC
#include "HardwareConfig.h"

// Incluimos la librería base de Arduino para poder usar funciones como pinMode y digitalWrite
#include <Arduino.h>

// Definimos un arreglo (lista) que contiene los pines de Selección de Chip (Chip Select).
// En Kinetic, como ajustamos MAX_NUM_RECEIVERS a 1, solo incluirá el pin CS1 (GPIO 16).
uint8_t CS_PINS[MAX_NUM_RECEIVERS] = {CS1};

// Función principal de configuración de hardware
void InitHardwarePins() {

  // Configuramos los pines del bus SPI como salidas (OUTPUT)
  // SCK es el reloj (Pin 14) y MOSI son los datos (Pin 12)
  pinMode(SCK, OUTPUT);
  pinMode(MOSI, OUTPUT);

  // Recorremos todos los receptores disponibles (en este caso, solo 1)
  for(int i = 0; i < MAX_NUM_RECEIVERS; i++) {
    // Configuramos el pin CS del receptor actual como salida
    pinMode(CS_PINS[i], OUTPUT);
    
    // Ponemos el pin en estado ALTO (HIGH). En el protocolo SPI, 
    // HIGH significa que el dispositivo está "en espera" o deseleccionado.
    digitalWrite(CS_PINS[i], HIGH);
  }

  // El pin MISO (entrada de datos) está comentado porque el SP331RX 
  // no le envía datos digitales de vuelta al ESP32 por SPI.
  // pinMode(MISO, INPUT);

  // Configuramos el pin del Zumbador (Beeper) como salida (Pin 27)
  pinMode(BEEPER, OUTPUT);
  
  // Nos aseguramos de que el zumbador empiece apagado (LOW)
  digitalWrite(BEEPER, LOW);
}