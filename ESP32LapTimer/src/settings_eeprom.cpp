/*
 * Este archivo maneja la memoria permanente (EEPROM) del laptimer.
 * Aquí se guardan los canales, calibraciones y configuraciones para que no se borren al apagarlo.
 */
#include <EEPROM.h>
#include "settings_eeprom.h"
#include "Comms.h"
#include "RX5808.h"
#include "crc.h"

// Estructura global que contiene todos los ajustes
struct EepromSettingsStruct EepromSettings;

// Bandera para saber si hubo cambios y necesitamos guardar en el chip
static bool eepromSaveRequired = false;

// Inicializa la memoria EEPROM (reserva 512 bytes)
void EepromSettingsStruct::setup() {
  EEPROM.begin(512);
  this->load(); // Al arrancar, intenta cargar lo que ya esté guardado
}

// Carga los datos de la memoria al procesador
void EepromSettingsStruct::load() {
  EEPROM.get(0, *this);
  Serial.println("EEPROM LOADED");

  Serial.println(EepromSettings.NumReceivers);
  Serial.println(NumReceivers);

  // Si la versión de la memoria no coincide (primera vez), carga los valores por defecto
  if (this->eepromVersionNumber != EEPROM_VERSION_NUMBER) {
    this->defaults();
    Serial.println("EEPROM DEFAULTS LOADED");
  }
}

// Verifica que los datos en la memoria tengan sentido (que no estén corruptos)
bool EepromSettingsStruct::SanityCheck() {

  bool IsGoodEEPROM = true;

  // Revisa que el número de receptores no sea imposible
  if (EepromSettings.NumReceivers > MAX_NUM_RECEIVERS) {
    IsGoodEEPROM = false;
    Serial.print("Error: Corrupted EEPROM value NumRecievers: ");
    Serial.println(EepromSettings.NumReceivers);
    return IsGoodEEPROM;
  }

  // Revisa que el filtro seleccionado sea válido
  if (EepromSettings.RXADCfilter > MaxADCFilter) {
    IsGoodEEPROM = false;
    Serial.print("Error: Corrupted EEPROM value RXADCfilter: ");
    Serial.println(EepromSettings.RXADCfilter);
    return IsGoodEEPROM;
  }

  // Revisa el modo de lectura de batería
  if (EepromSettings.ADCVBATmode > MaxVbatMode) {
    IsGoodEEPROM = false;
    Serial.print("Error: Corrupted EEPROM value ADCVBATmode: ");
    Serial.println(EepromSettings.ADCVBATmode);
    return IsGoodEEPROM;
  }

  // Revisa la calibración de voltaje
  if (EepromSettings.VBATcalibration > MaxVBATCalibration) {
    IsGoodEEPROM = false;
    Serial.print("Error: Corrupted EEPROM value VBATcalibration: ");
    Serial.println(EepromSettings.VBATcalibration);
    return IsGoodEEPROM;
  }

  // Revisa que las bandas de cada receptor sean correctas (0 a 4 o 5)
  for (int i = 0; i < EepromSettings.NumReceivers; i++) {
    if (EepromSettings.RXBand[i] > MaxBand) {
      IsGoodEEPROM = false;
      Serial.print("Error: Corrupted EEPROM NODE: ");
      Serial.print(i);
      Serial.print(" value MaxBand: ");
      Serial.println(EepromSettings.RXBand[i]);
      return IsGoodEEPROM;
    }
  }

  // Revisa que los canales sean válidos (0 a 7)
  for (int i = 0; i < EepromSettings.NumReceivers; i++) {
    if (EepromSettings.RXChannel[i] > MaxChannel) {
      IsGoodEEPROM = false;
      Serial.print("Error: Corrupted EEPROM NODE: ");
      Serial.print(i);
      Serial.print(" value RXChannel: ");
      Serial.println(EepromSettings.RXChannel[i]);
      return IsGoodEEPROM;
    }
  }

  // Revisa que las frecuencias estén en el rango de 5.8GHz
  for (int i = 0; i < EepromSettings.NumReceivers; i++) {
    if ((EepromSettings.RXfrequencies[i] > MaxFreq) or (EepromSettings.RXfrequencies[i] < MinFreq)) {
      IsGoodEEPROM = false;
      Serial.print("Error: Corrupted EEPROM NODE: ");
      Serial.print(i);
      Serial.print(" value RXfrequencies: ");
      Serial.println(EepromSettings.RXfrequencies[i]);
      return IsGoodEEPROM;
    }
  }

  // Revisa que el umbral de detección (threshold) sea válido
  for (int i = 0; i < EepromSettings.NumReceivers; i++) {
    if (EepromSettings.RSSIthresholds[i] > MaxThreshold) {
      IsGoodEEPROM = false;
      Serial.print("Error: Corrupted EEPROM NODE: ");
      Serial.print(i);
      Serial.print(" value RSSIthresholds: ");
      Serial.println(EepromSettings.RSSIthresholds[i]);
      return IsGoodEEPROM;
    }
  }
  // Validación final mediante CRC (código de error cíclico)
  return IsGoodEEPROM && this->validateCRC();
}

// Guarda físicamente los datos en el chip si es necesario
void EepromSettingsStruct::save() {
  if (eepromSaveRequired) {
    this->updateCRC();
    EEPROM.put(0, *this);
    EEPROM.commit(); // Muy importante para ESP32: guarda los cambios de verdad
    eepromSaveRequired = false;
    Serial.println("EEPROM SAVED");
  }
}

// --- VALORES POR DEFECTO (Aquí está lo que buscabas) ---
void EepromSettingsStruct::defaults() {
  EepromSettingsStruct settings;
  // Limpia la memoria temporal
  memset(&settings, 0, sizeof(EepromSettingsStruct));
  
  for(uint8_t i = 0; i < MAX_NUM_RECEIVERS; ++i){
    // [COMENTARIO] Estos son los rangos de señal RSSI que el sistema usará si no calibras
    settings.RxCalibrationMax[i] = RSSI_ADC_READING_MAX;
    settings.RxCalibrationMin[i] = RSSI_ADC_READING_MIN;
    
    // [COMENTARIO] Umbral inicial. 2048 es la mitad del rango (0-4095)
    settings.RSSIthresholds[i] = 2048; 
    
    // [ADD] Ajuste para Kinetic: Arrancamos en Banda 4 (Raceband) y Canal 0 (Canal 1: 5658MHz)
    // Antes esto dependía de 'i % 8', ahora lo fijamos a algo común.
    settings.RXBand[i] = 3; // Banda Raceband
    settings.RXChannel[i] = 1; // Canal 1 de esa banda
    settings.RXfrequencies[i] = getFrequencyFromBandChannel(settings.RXBand[i], settings.RXChannel[i]);
  }

  settings.eepromVersionNumber = EEPROM_VERSION_NUMBER;
  settings.ADCVBATmode = INA219; // Por defecto busca el sensor INA219 que tienes
  settings.RXADCfilter = LPF_20Hz; // Filtro de 20Hz para suavizar la señal
  settings.VBATcalibration = 1;
  
  // [ADD] Ajuste Kinetic: Cambiamos 6 receptores por solo 1 para evitar errores de pantalla
  settings.NumReceivers = 1; 
  
  settings.WiFiProtocol = 1; // 1 = Modo Access Point (El laptimer crea su propia red)
  settings.WiFiChannel = 1;

  settings.updateCRC();

  *this = settings;

  EEPROM.put(0, *this);
  EEPROM.commit();
}

// Funciones técnicas para calcular el CRC (protección contra datos corruptos)
crc_t EepromSettingsStruct::calcCRC() {
  crc_t crc = crc_init();
  crc = crc_update(crc, this, sizeof(*this) - sizeof(this->crc));
  crc = crc_finalize(crc);
  return crc;
}

void EepromSettingsStruct::updateCRC() {
  this->crc = this->calcCRC();
}

bool EepromSettingsStruct::validateCRC(){
  return this->crc == this->calcCRC();
}

// Funciones "Getter" y "Setter" para que otros archivos lean estos datos
RXADCfilter_ getRXADCfilter() {
  return EepromSettings.RXADCfilter;
}

ADCVBATmode_ getADCVBATmode() {
  return EepromSettings.ADCVBATmode;
}

void setRXADCfilter(RXADCfilter_ filter) {
  EepromSettings.RXADCfilter = filter;
}

void setADCVBATmode(ADCVBATmode_ mode) {
  EepromSettings.ADCVBATmode = mode;
}

void setSaveRequired() {
  eepromSaveRequired = true;
}

int getWiFiChannel(){
  return EepromSettings.WiFiChannel;
}
int getWiFiProtocol(){
  return EepromSettings.WiFiProtocol;
}

uint8_t getNumReceivers() {
  return EepromSettings.NumReceivers;
}

uint32_t getDisplayTimeout() {
  return EepromSettings.display_timeout_ms;
}