/*
 * Kinetic Lap Timer - Edición Personalizada
 * ESP32LapTimer
 */

// 1. EL SELECTOR DE TARJETAS: Aquí el código decide qué configuración cargar
#if BOARD==BOARD_KINETIC        // <--- NUEVO: Si elegimos Kinetic...
  #include "config_kinetic.h"   // ...carga tus pines personalizados (12, 14, 16, 36)
#elif BOARD==BOARD_DEFAULT
  #include "config_default.h"
#elif BOARD==BOARD_OLD
  #include "config_old.h"
#elif BOARD==BOARD_TTGO_LORA
  #include "config_ttgo_lora_v1.h"
#elif BOARD==BOARD_WROOM
  #include "config_wroom.h"
#else
  #error "Unknown board! - Tarjeta desconocida"
#endif

// 2. DETECCIÓN DE BOTONES: Si en tu config_kinetic definiste botones, el sistema los activa
#if defined(BUTTON1) && defined(BUTTON2)
#define USE_BUTTONS
#endif

// 3. PROTECCIÓN DE PINES SPI: Si algún pin no se definió arriba, se pone en -1 (desactivado)
// Esto evita que el código "truene" si falta alguna definición
#ifndef VRX_SCK
#define VRX_SCK -1
#endif

#ifndef VRX_MOSI
#define VRX_MOSI -1
#endif

#ifndef VRX_MISO
#define VRX_MISO -1 // En Kinetic no usamos MISO, así que se quedará en -1
#endif

// 4. CONTROL DE WIFI: Seguridad para asegurar que el laptimer sea visible
#if !defined(WIFI_MODE_CLIENT) && !defined(WIFI_MODE_ACCESSPOINT)
  #error "No WIFI_MODE selected - Debes elegir modo AP o Cliente"
#endif