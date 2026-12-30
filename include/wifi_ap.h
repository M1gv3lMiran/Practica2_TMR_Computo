#ifndef __WIFI_AP_H__
#define __WIFI_AP_H__

#define WIFI_AP_SSID     "STF-ESP32"     // nombre de la red
#define WIFI_AP_PASS     "practica2stf"  // minimo 8 caracteres
#define WIFI_AP_MAX_CONN 4               // dispositivos a la vez

// Esta es la funcion que se encarga de encender el wifi en el esp32
//--------------------------------------------------------------------------------------------------------------------
void wifi_ap_start(void);
//--------------------------------------------------------------------------------------------------------------------

#endif