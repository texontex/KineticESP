#include "Laptime.h"

#include <stdint.h>
#include <Arduino.h>

#include "HardwareConfig.h"
#include "settings_eeprom.h"
#include "Comms.h"

// MATRIZ DE TIEMPOS: Guarda cada vuelta de cada receptor. 
// [MAX_NUM_RECEIVERS] es el número de drones y [MAX_LAPS_NUM] el máximo de vueltas (ej. 100).
static volatile uint32_t LapTimes[MAX_NUM_RECEIVERS][MAX_LAPS_NUM];

// Contador de vueltas actual para cada receptor (empieza en 0)
static volatile int lap_counter[MAX_NUM_RECEIVERS] = {0}; 

// Rastreador de vueltas enviadas para no repetir datos a la App o al monitor serial
static int last_lap_sent[MAX_NUM_RECEIVERS];

// Tiempo mínimo de vuelta (5000ms = 5 seg). 
// Sirve para ignorar "rebotes" de señal si el drone pasa muy lento o se queda junto a la meta.
static uint32_t MinLapTime = 5000; 
static uint32_t start_time = 0; // Marca de tiempo de cuando inicia la carrera

// Limpia todos los contadores al empezar una sesión nueva
void resetLaptimes() {
  for (int i = 0; i < getNumReceivers(); ++i) {
    lap_counter[i] = 0;
    last_lap_sent[i] = 0;
  }
}

// Revisa si hay vueltas nuevas que no se han enviado a la App de Flutter o al PC
void sendNewLaps() {
  for (int i = 0; i < getNumReceivers(); ++i) {
    // Calculamos cuántas vueltas nuevas hay desde la última vez que enviamos datos
    int laps_to_send = lap_counter[i] - last_lap_sent[i];
    if(laps_to_send > 0) {
      for(int j = 0; j < laps_to_send; ++j) {
        // Envía la información de la vuelta por el protocolo de comunicación
        sendLap(lap_counter[i] - j, i);
      }
      // Actualizamos el registro de lo enviado
      last_lap_sent[i] += laps_to_send;
    }
  }
}

// Obtiene el tiempo absoluto (milisegundos desde que prendiste el ESP32) de una vuelta específica
uint32_t getLaptime(uint8_t receiver, uint8_t lap) {
  return LapTimes[receiver][lap];
}

// Obtiene el tiempo absoluto de la última vuelta detectada
uint32_t getLaptime(uint8_t receiver) {
  return getLaptime(receiver, lap_counter[receiver]);
}

// CALCULO RELATIVO: Aquí es donde se saca el tiempo de "X.XX segundos" que ves en pantalla
uint32_t getLaptimeRel(uint8_t receiver, uint8_t lap) {
  if(lap == 1) {
    // Si es la primera vuelta, se resta el tiempo de inicio de carrera
    return getLaptime(receiver, lap) - start_time;
  } else if(lap == 0) {
    return 0;
  }
  // Si no, se resta el tiempo de la vuelta actual menos el tiempo de la anterior
  return getLaptime(receiver, lap) - getLaptime(receiver, lap - 1);
}

// Obtiene cuánto tiempo ha pasado desde el inicio de la carrera hasta esa vuelta
uint32_t getLaptimeRelToStart(uint8_t receiver, uint8_t lap) {
  return getLaptime(receiver, lap) - start_time;
}

// Versión simplificada para obtener el tiempo relativo de la última vuelta
uint32_t getLaptimeRel(uint8_t receiver) {
  return getLaptimeRel(receiver, lap_counter[receiver]);
}

// FUNCIÓN CLAVE: Añade una vuelta al historial cuando el drone cruza la meta
uint8_t addLap(uint8_t receiver, uint32_t time) {
  lap_counter[receiver] = lap_counter[receiver] + 1; // Incrementa el contador
  LapTimes[receiver][lap_counter[receiver]] = time;  // Guarda el tiempo exacto
  return lap_counter[receiver];
}

// Funciones para configurar y leer el tiempo de protección (MinLapTime)
uint32_t getMinLapTime() {
  return MinLapTime;
}

void setMinLapTime(uint32_t time) {
  MinLapTime = time;
}

// Devuelve en qué vuelta va el piloto actual
uint8_t getCurrentLap(uint8_t receiver) {
  return lap_counter[receiver];
}

// Inicia formalmente el cronómetro de la carrera
void startRaceLap() {
  resetLaptimes();
  start_time = millis(); // Guarda el milisegundo exacto de la salida
}