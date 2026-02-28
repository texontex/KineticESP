#include "TimerWebServer.h"

// --- LIBRERÍAS DE CONFIGURACIÓN Y HARDWARE ---
#include "settings_eeprom.h"
#include "ADC.h"
#include "RX5808.h"
#include "Calibration.h"
#include "Output.h"
#include "CrashDetection.h"

// --- LIBRERÍAS NATIVAS Y DE RED ---
#include <esp_wifi.h>
#include <FS.h>
#include <WebServer.h>
#include "SPIFFS.h" 
#include <Update.h>
#include <ESPAsyncWebServer.h>

// --- CONFIGURACIÓN DE WEBSOCKETS ---
#define WEBSOCKET_BUF_SIZE 1500
static uint8_t websocket_buffer[WEBSOCKET_BUF_SIZE];
static int websocket_buffer_pos = 0;
SemaphoreHandle_t websocket_lock; // Semáforo para control de acceso a datos

// Instancias del servidor y el socket
AsyncWebServer webServer(80);
AsyncWebSocket ws("/ws");

// Mensaje de error si falla la memoria interna (SPIFFS)
static const char NOSPIFFS[] PROGMEM = "<h1>ERROR: No se pudo leer la particion SPIFFS</h1>";

static bool HasSPIFFsBegun = false;
static bool isHTTPUpdating = false;

// --- FUNCIONES DE UTILIDAD (Mover arriba para que InitWebServer las vea) ---

// [ADD] Obtiene la dirección MAC para identificar el laptimer
String getMacAddress() {
  byte mac[6];
  WiFi.macAddress(mac);
  String cMac = "";
  for (int i = 0; i < 6; ++i) {
    cMac += String(mac[i], HEX);
    if (i < 5) cMac += "-";
  }
  cMac.toUpperCase();
  return cMac;
}

// [ADD] Detecta el tipo de archivo para el navegador
String getContentType(String filename) {
  if (filename.endsWith(".html")) return "text/html";
  else if (filename.endsWith(".css")) return "text/css";
  else if (filename.endsWith(".js")) return "application/javascript";
  else if (filename.endsWith(".png")) return "image/png";
  return "text/plain";
}

// [ADD] Envía el archivo solicitado si existe en la memoria
bool handleFileRead(AsyncWebServerRequest* req, String path) {
  String contentType = getContentType(path);
  if (SPIFFS.exists(path)) {
    req->send(SPIFFS, path, contentType);
    return true;
  }
  return false;
}

// [ADD] Cambia banda y canal del receptor
void updateRx (int band, int channel, int rx) {
  rx = rx - 1;
  setModuleChannelBand(channel, band, rx);
  EepromSettings.RXBand[rx] = band;
  EepromSettings.RXChannel[rx] = channel;
  uint16_t index = getRXChannel(rx) + (8 * getRXBand(rx));
  EepromSettings.RXfrequencies[rx] = channelFreqTable[index];
}

// [ADD] Envía datos en tiempo real (voltaje) a la App/Web
void SendStatusVars(AsyncWebServerRequest* req) {
  // Convertimos el float a String explícitamente para evitar errores de compilación
  String vbat = String(getVbatFloat(), 2);
  req->send(200, "application/json", "{\"Var_VBAT\": " + vbat + ", \"Var_WifiClients\": 1, \"Var_CurrMode\": \"IDLE\"}");
}

// [ADD] Envía la configuración estática (pines, nombres, etc)
void SendStaticVars(AsyncWebServerRequest* req) {
  String sendSTR = "{\"displayTimeout\": " + String(getDisplayTimeout()) + ", \"NumRXs\": " + String(getNumReceivers() - 1) + ", \"ADCVBATmode\": " + String(getADCVBATmode()) + ", \"RXFilter\": " + String(getRXADCfilter()) + ", \"ADCcalibValue\": " + String(getVBATcalibration(), 3) + ", \"RSSIthreshold\": " + String(getRSSIThreshold(0)) + ", \"WiFiChannel\": " + String(getWiFiChannel()) + ", \"WiFiProtocol\": " + String(getWiFiProtocol());
  
  sendSTR += ",\"Band\":{";
  for (int i = 0; i < getNumReceivers(); i++) {
    sendSTR += "\"" + String(i) + "\":" + String(EepromSettings.RXBand[i]);
    if (getNumReceivers() > 1 && getNumReceivers() - i > 1) sendSTR += ",";
  }
  sendSTR += "},\"Channel\":{";
  for (int i = 0; i < getNumReceivers(); i++) {
    sendSTR += "\"" + String(i) + "\":" + String(EepromSettings.RXChannel[i]);
    if (getNumReceivers() > 1 && getNumReceivers() - i > 1) sendSTR += ",";
  }
  sendSTR += "}}";
  req->send(200, "application/json", sendSTR);
}

// [ADD] Mover aquí para que InitWebServer no de error de "not declared"
void ProcessWifiSettings(AsyncWebServerRequest* req) {
  EepromSettings.WiFiProtocol = req->arg("WiFiProtocol").toInt();
  EepromSettings.WiFiChannel = req->arg("WiFiChannel").toInt();
  req->redirect("/redirect.html");
  setSaveRequired();
  airplaneModeOn();
  airplaneModeOff();
}

// [ADD] Mover aquí también
void ProcessDisplaySettingsUpdate(AsyncWebServerRequest* req) {
  EepromSettings.display_timeout_ms = req->arg("displayTimeout").toInt() * 1000;
  req->redirect("/redirect.html");
  setSaveRequired();
}

// --- PROCESAMIENTO DE ACTUALIZACIONES Y EVENTOS ---

void ProcessGeneralSettingsUpdate(AsyncWebServerRequest* req) {
  EepromSettings.NumReceivers = (byte)req->arg("NumRXs").toInt();
  updateRx(req->arg("band1").toInt(), req->arg("channel1").toInt(), 1);

  // Solo procesamos más si el hardware lo permite
  #if MAX_NUM_RECEIVERS > 1
    if (getNumReceivers() > 1) updateRx(req->arg("band2").toInt(), req->arg("channel2").toInt(), 2);
  #endif

  int rssiValue = req->arg("RSSIthreshold").toInt() * 12;
  for (int i = 0 ; i < MAX_NUM_RECEIVERS; i++) {
    EepromSettings.RSSIthresholds[i] = rssiValue;
    setRSSIThreshold(i, rssiValue);
  }
  req->redirect("/redirect.html");
  setSaveRequired();
}

void calibrateRSSI(AsyncWebServerRequest* req) {
  rssiCalibration();
  req->redirect("/redirect.html");
}

void eepromReset(AsyncWebServerRequest* req){
  EepromSettings.defaults();
  req->redirect("/redirect.html");
}

void ProcessVBATModeUpdate(AsyncWebServerRequest* req) {
  setADCVBATmode((ADCVBATmode_)(byte)req->arg("ADCVBATmode").toInt());
  setVBATcalibration(req->arg("ADCcalibValue").toFloat());
  setSaveRequired();
  req->redirect("/redirect.html");
}

void ProcessADCRXFilterUpdate(AsyncWebServerRequest* req) {
  setRXADCfilter((RXADCfilter_)(byte)req->arg("RXFilter").toInt());
  EepromSettings.RXADCfilter = getRXADCfilter();
  req->redirect("/redirect.html");
  setSaveRequired();
}

// --- MANEJO DE WEBSOCKETS (COMUNICACIÓN TIEMPO REAL) ---

void onWebsocketEvent(AsyncWebSocket * server, AsyncWebSocketClient * client, AwsEventType type, void * arg, uint8_t *data, size_t len){
  if(isHTTPUpdating) return; 
  if(xSemaphoreTake(websocket_lock, portMAX_DELAY)){
    if(type == WS_EVT_DATA){
      AwsFrameInfo * info = (AwsFrameInfo*)arg;
      if(info->final && info->index == 0 && info->len == len){
        if(websocket_buffer_pos + len < WEBSOCKET_BUF_SIZE) {
          memcpy(websocket_buffer + websocket_buffer_pos, data, len);
          websocket_buffer_pos += len;
        }
      }
    }
    xSemaphoreGive(websocket_lock);
  }
}

void read_websocket(void* output) {
  if(xSemaphoreTake(websocket_lock, 1)){
    if(websocket_buffer_pos > 0) {
      output_t* out = (output_t*)output;
      out->handle_input_callback(websocket_buffer, websocket_buffer_pos);
      websocket_buffer_pos = 0;
    }
    xSemaphoreGive(websocket_lock);
  }
}

void send_websocket(void* output, uint8_t* data, size_t len) {
  ws.textAll(data, len);
}

// --- INICIALIZACIÓN DEL SERVIDOR KINETIC ---

void InitWebServer() {
  HasSPIFFsBegun = SPIFFS.begin();
  ws.onEvent(onWebsocketEvent);
  webServer.addHandler(&ws);
  websocket_lock = xSemaphoreCreateMutex();

  // Rutas de archivos y recuperación
  webServer.on("/recovery.html", HTTP_GET, [](AsyncWebServerRequest* req) {
      req->send(200, "text/html", NOSPIFFS);
    });

  // --- Busca esta parte en tu InitWebServer() ---

  if (!SPIFFS.exists("/index.html")) {
    Serial.println("SPIFFS filesystem was not found");
    webServer.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
      req->redirect("/recovery.html");
    });
  } else {
    // [ADD] Ajuste Kinetic: Forzamos que entre al index directamente 
    // y creamos una ruta /config para ir a la otra página si hace falta
    webServer.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
      req->send(SPIFFS, "/index.html"); 
    });
    
    // [ADD] Creamos un acceso directo a la configuración por si acaso
    webServer.on("/config", HTTP_GET, [](AsyncWebServerRequest* req) {
      req->send(SPIFFS, "/menu.html"); // Verifica si tu archivo de config se llama menu.html o settings.html
    });
  }

  // Registro de rutas API (Ahora todas las funciones están declaradas arriba)
  webServer.on("/StatusVars", SendStatusVars);
  webServer.on("/StaticVars", SendStaticVars);
  webServer.on("/updateGeneral", ProcessGeneralSettingsUpdate);
  webServer.on("/updateFilters", ProcessADCRXFilterUpdate);
  webServer.on("/ADCVBATsettings", ProcessVBATModeUpdate);
  webServer.on("/displaySettings", ProcessDisplaySettingsUpdate);
  webServer.on("/calibrateRSSI", calibrateRSSI);
  webServer.on("/eepromReset", eepromReset);
  webServer.on("/WiFisettings", ProcessWifiSettings);

  // [REPARADO] Manejo de actualización OTA con conversión de String explícita
  webServer.on("/update", HTTP_POST, [](AsyncWebServerRequest* req) {
    AsyncWebServerResponse *response = req->beginResponse((Update.hasError()) ? 400 : 200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
    response->addHeader("Connection", "close");
    req->send(response);
    restart_esp();
  }, [](AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
    isHTTPUpdating = true;
    if(!index) {
      int partition = data[0] == 0xE9 ? U_FLASH : U_SPIFFS;
      Update.begin(UPDATE_SIZE_UNKNOWN, partition);
    }
    if(!Update.hasError()) Update.write(data, len);
    if(final) {
      Update.end(true);
      isHTTPUpdating = false;
    }
  });

  webServer.begin();
  Serial.println("Servidor KINETIC listo.");
}

bool isUpdating() {
  return isHTTPUpdating;
}