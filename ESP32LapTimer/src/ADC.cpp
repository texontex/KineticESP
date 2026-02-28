//// Funciones para leer el RSSI desde los ADCs (Convertidores Analógicos Digitales) //////

// Librerías nativas de ESP32 para manejar el hardware del ADC y Timers de alta precisión
#include <driver/adc.h>
#include <driver/timer.h>
#include <esp_adc_cal.h>

// Librerías para sensores externos y comunicación I2C
#include <Wire.h>
#include <Adafruit_INA219.h>

// Librerías propias del proyecto Kinetic
#include "HardwareConfig.h"
#include "Comms.h"
#include "settings_eeprom.h"
#include "ADC.h"
#include "Timer.h"
#include "Output.h"
#include "Calibration.h"
#include "Laptime.h"
#include "Utils.h"

static Adafruit_INA219 ina219; // Sensor opcional para medir voltaje y corriente de la batería

static uint32_t LastADCcall; // Guarda el tiempo de la última lectura para cálculos de frecuencia

static esp_adc_cal_characteristics_t adc_chars; // Estructura para calibrar el ADC interno del ESP32

// Variables de estado para los receptores
static int RSSIthresholds[MAX_NUM_RECEIVERS];    // Umbrales para detectar el paso del drone
static uint16_t ADCReadingsRAW[MAX_NUM_RECEIVERS]; // Lectura directa del pin (sin procesar)
static unsigned int VbatReadingSmooth;             // Lectura de batería suavizada
static int ADCvalues[MAX_NUM_RECEIVERS];           // Valores finales después del filtrado
static uint16_t adcLoopCounter = 0;                // Contador de cuántas lecturas hacemos por segundo

// Filtros de paso bajo (Low Pass Filters): Limpian el ruido eléctrico de la señal RSSI
// Se crean arreglos de filtros para diferentes frecuencias (10Hz a 100Hz)
static FilterBeLp2_10HZ Filter_10HZ[6] = {FilterBeLp2_10HZ(), FilterBeLp2_10HZ(), FilterBeLp2_10HZ(), FilterBeLp2_10HZ(), FilterBeLp2_10HZ(), FilterBeLp2_10HZ()};
static FilterBeLp2_20HZ Filter_20HZ[6] = {FilterBeLp2_20HZ(), FilterBeLp2_20HZ(), FilterBeLp2_20HZ(), FilterBeLp2_20HZ(), FilterBeLp2_20HZ(), FilterBeLp2_20HZ()};
static FilterBeLp2_50HZ Filter_50HZ[6] = {FilterBeLp2_50HZ(), FilterBeLp2_50HZ(), FilterBeLp2_50HZ(), FilterBeLp2_50HZ(), FilterBeLp2_50HZ(), FilterBeLp2_50HZ()};
static FilterBeLp2_100HZ Filter_100HZ[6] = {FilterBeLp2_100HZ(), FilterBeLp2_100HZ(), FilterBeLp2_100HZ(), FilterBeLp2_100HZ(), FilterBeLp2_100HZ(), FilterBeLp2_100HZ()};

static float VBATcalibration; // Factor de corrección para la lectura de batería
static float mAReadingFloat;  // Lectura de corriente en miliamperios
static float VbatReadingFloat; // Lectura de voltaje de batería final

// Definición del pin de entrada. ADC1 se saca de tu configuración (Pin 36)
static adc1_channel_t ADC_PINS[MAX_NUM_RECEIVERS] = {ADC1};

// Función de "Multimuestreo": Lee el ADC varias veces y saca el promedio para quitar ruido
static uint16_t multisample_adc1(adc1_channel_t channel, uint8_t samples) {
  uint32_t val = 0;
  for(uint8_t i = 0; i < samples; ++i) {
    val += adc1_get_raw(channel);
  }
  return val/samples;
}

// Configuración inicial del ADC
void ConfigureADC() {
  // Configuramos el ADC a 12 bits (rango de 0 a 4095)
  adc1_config_width(ADC_WIDTH_BIT_12);

  // Configuramos la atenuación (determina el rango de voltaje de entrada, 6db aprox hasta 2.2V)
  for(int i = 0; i < MAX_NUM_RECEIVERS; i++) {
    adc1_config_channel_atten(ADC_PINS[i], ADC_ATTEN_6db);
  }

  // Caracterización: Corrige errores de fabricación del ADC usando el voltaje de referencia interno
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_6db, ADC_WIDTH_BIT_12, 1100, &adc_chars);

  ina219.begin(); // Inicializa el sensor de voltaje externo
  ReadVBAT_INA219();
}

// Función crítica (IRAM_ATTR): Se ejecuta desde la memoria RAM para máxima velocidad
// Esta es la función que lee el RSSI constantemente
void IRAM_ATTR nbADCread( void * pvParameters ) {
  static uint8_t current_adc = 0;
  if(current_adc == 0) ++adcLoopCounter; // Cuenta ciclos para medir el rendimiento

  uint32_t now = micros();
  LastADCcall = now;
  adc1_channel_t channel = ADC_PINS[MIN(current_adc, MAX_NUM_RECEIVERS - 1)];

  // Si estamos en carrera, lee rápido. Si no, promedia para ser más preciso
  if(LIKELY(isInRaceMode())) {
    ADCReadingsRAW[current_adc] = adc1_get_raw(channel);
  } else {
    ADCReadingsRAW[current_adc] = multisample_adc1(channel, 10);
  }

  // Si no estamos calibrando, aplicamos los valores Min/Max guardados en memoria (EEPROM)
  // Esto mapea el voltaje de tu receptor al rango estándar del laptimer
  if (LIKELY(!isCalibrating())) {
    uint16_t rawRSSI = constrain(ADCReadingsRAW[current_adc], EepromSettings.RxCalibrationMin[current_adc], EepromSettings.RxCalibrationMax[current_adc]);
    ADCReadingsRAW[current_adc] = map(rawRSSI, EepromSettings.RxCalibrationMin[current_adc], EepromSettings.RxCalibrationMax[current_adc], RSSI_ADC_READING_MIN, RSSI_ADC_READING_MAX);
  }

  // Selector de filtros: Aplica el filtro elegido por el usuario (por defecto 20Hz o 50Hz)
  switch (getRXADCfilter()) {
    case LPF_10Hz:
      ADCvalues[current_adc] = Filter_10HZ[current_adc].step(ADCReadingsRAW[current_adc]);
      break;
    case LPF_20Hz:
      ADCvalues[current_adc] = Filter_20HZ[current_adc].step(ADCReadingsRAW[current_adc]);
      break;
    case LPF_50Hz:
      ADCvalues[current_adc] = Filter_50HZ[current_adc].step(ADCReadingsRAW[current_adc]);
      break;
    case LPF_100Hz:
      ADCvalues[current_adc] = Filter_100HZ[current_adc].step(ADCReadingsRAW[current_adc]);
      break;
  }

  // Si el drone pasa el umbral de señal, disparamos la lógica de vuelta
  if (LIKELY(isInRaceMode() > 0)) {
    CheckRSSIthresholdExceeded(current_adc);
  }
  current_adc = (current_adc + 1) % MAX_NUM_RECEIVERS; // Pasa al siguiente receptor (si hubiera)
}

// Lee los datos del sensor INA219 (Voltaje y Corriente)
void ReadVBAT_INA219() {
  setVbatFloat(ina219.getBusVoltage_V() + (ina219.getShuntVoltage_mV() / 1000));
  mAReadingFloat = ina219.getCurrent_mA();
}

// Lógica de detección de vuelta: Compara señal contra umbral y tiempo mínimo
void IRAM_ATTR CheckRSSIthresholdExceeded(uint8_t node) {
  uint32_t CurrTime = millis();
  // ¿La señal actual es mayor que el umbral configurado?
  if ( ADCvalues[node] > RSSIthresholds[node]) {
    // ¿Ha pasado suficiente tiempo desde la vuelta anterior? (Evita contar dos veces el mismo paso)
    if (CurrTime > (getMinLapTime() + getLaptime(node))) {
      addLap(node, CurrTime); // ¡Vuelta válida! Añadir a la lista
    }
  }
}

// Funciones "Getter" y "Setter" para interactuar con otras partes del código
uint16_t getRSSI(uint8_t index) {
  if(index < MAX_NUM_RECEIVERS) {
    return ADCvalues[index];
  }
  return 0;
}

void setRSSIThreshold(uint8_t node, uint16_t threshold) {
  if(node < MAX_NUM_RECEIVERS) {
    RSSIthresholds[node] = threshold;
  }
}

uint16_t getRSSIThreshold(uint8_t node){
  return RSSIthresholds[node];
}

uint16_t getADCLoopCount() {
  return adcLoopCounter;
}

void setADCLoopCount(uint16_t count) {
  adcLoopCounter = count;
}

void setVbatCal(float calibration) {
  VBATcalibration = calibration;
}

float getMaFloat() {
  return mAReadingFloat;
}

// Obtiene el voltaje de la batería, ya sea por pines analógicos o por el sensor INA219
// Obtiene el voltaje de la batería
float getVbatFloat(bool force_read){
  static uint32_t last_voltage_update = 0;
  
  if((millis() - last_voltage_update) > VOLTAGE_UPDATE_INTERVAL_MS || force_read) {
    switch (getADCVBATmode()) {
      // Comentamos estos casos porque Kinetic no usa ADC5 ni ADC6 para batería por ahora
      /* case ADC_CH5:
        // VbatReadingSmooth = esp_adc_cal_raw_to_voltage(adc1_get_raw(ADC5), &adc_chars);
        // setVbatFloat(VbatReadingSmooth / 1000.0 * VBATcalibration);
        break;
      case ADC_CH6:
        // VbatReadingSmooth = esp_adc_cal_raw_to_voltage(adc1_get_raw(ADC6), &adc_chars);
        // setVbatFloat(VbatReadingSmooth / 1000.0 * VBATcalibration);
        break;
      */
      case INA219:
        ReadVBAT_INA219();
        break;
      default:
        break;
    }
    last_voltage_update = millis();
  }
  return VbatReadingFloat;
}
void setVbatFloat(float val){
  VbatReadingFloat = val;
}

void setVBATcalibration(float val) {
  VBATcalibration = val;
}

float getVBATcalibration() {
  return VBATcalibration;
}