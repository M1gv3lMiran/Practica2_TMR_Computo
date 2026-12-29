#ifndef __CHANNEL_H__
#define __CHANNEL_H__

#include "config.h"
#include <stdint.h>
#include <stdbool.h>
#include "esp_rom_crc.h"

// ! que es esto
// ! tengo preguntarle en general porque decalra unit64 y int64 porque no me queda del todo claro
//--------------------------------------------------------------------------------------------------------------------
typedef struct {
    uint32_t seq; // 1,2,3 ... detecta pérdidas, repeticiones y desorden
    int64_t t_us; // permite detectar los retrasos     
    uint8_t src_core; // nos indica que nucleo es el que esta enviando los mensajes
    float temp;
    float raw[N_SENSORS]; 
    uint8_t sensor_status; // nos da la sistuacion en la que sencuentrar los datos de los sensores del paso 3
    bool valid; 
} payload_t;
//--------------------------------------------------------------------------------------------------------------------

// ! que es esto
// ! mejorar todas las explicaciones mas
//-------------------------------------------------------------------------------------------------------------------
typedef struct {
    payload_t p;
    uint32_t crc; //CRC32 de p 
    uint8_t mac[8]; //HMAC de p (paso 6), truncado a 8 byte
} frame_t;
//--------------------------------------------------------------------------------------------------------------------

// ! que es esto
// ! mejorar las expicaciones mas faciles
//--------------------------------------------------------------------------------------------------------------------
typedef enum {
    CH_OK,
    CH_BAD_CRC, // el contenido no cuadra con su CRC
    CH_BAD_MAC, // la firma no cuadra por lo que puede ser una falsificacion
    CH_REPLAY, // trama repetida o vieja
    CH_GAP, // se han perdido tramas
    CH_STALE // Error cuando la trama llega tarde.
} ch_result_t;
//--------------------------------------------------------------------------------------------------------------------

// ! falta la explicacion para que ver que hace
//--------------------------------------------------------------------------------------------------------------------
void channel_seal(frame_t *f);
//--------------------------------------------------------------------------------------------------------------------

// ! falta la explicacion para que ver que hace
//--------------------------------------------------------------------------------------------------------------------
ch_result_t channel_check(const frame_t *f, uint32_t *last_seq);
//--------------------------------------------------------------------------------------------------------------------

#endif