#ifndef __SUPERVISOR_H__
#define __SUPERVISOR_H__

#include <stdint.h>
#include "config.h"


// El supervisor es el proceso que lo sabe todo; temperatura, perdidas de tramas, etc..
// y lo que hacemos aqui es un struct que actua como una ficha donde el supervisor guarda parametros importantes
// por si hay otras partes que los necesitan como el monitor o la web
//--------------------------------------------------------------------------------------------------------------------
typedef struct {
    uint8_t state; // guarda el estado en el que se encuetra el sistema actualmente
    float temp; // ultima temperatura fiable leida por el sistema. Si fallan los sensores se conserva el ultimo valor bueno
    float raw[N_SENSORS]; // da los valores raw de cada termistor para tener una idea de cual falla
    uint8_t sensor_status; //diagnostico de los sensores que hace el checker, en el caso de que fuera 0  estan bien. Otro valor que algo falla
    uint8_t src_core; //esto indica quien ha hecho la ultima medida, 0 en el caso de sea el core0 y 1 en el caso de que sea el relevo
    int64_t last_valid_us; //momento en el que llega el ultimo dato valido en us
    // ! no he entendido del todo bien esto lo del n_gap
    uint32_t n_ok, n_gap; // n_ok tramas que llegan perfectas (se usa el dato) y n_gap llega la trama bien pero se perdio alguna antes (se usa el dato)
    uint32_t n_bad_crc, n_bad_mac, n_replay, n_stale; 
    // n_bad_crc -> trama esta dañada (no se usa el dato)
    // n_bad_mac -> la firma no cuadra (no se usa el dato)
    // n_replay -> su número es repetido o antiguo (no se usa el dato)
    // n_state -> tardo mas del periodo en llegar (no se usa el dato)
}status_t;
//--------------------------------------------------------------------------------------------------------------------

// ! falta explicacion
//--------------------------------------------------------------------------------------------------------------------
void supervisor_get_status(status_t *out);
//--------------------------------------------------------------------------------------------------------------------

// ! falta explicacion
//--------------------------------------------------------------------------------------------------------------------
void supervisor_reset_stats(void);
//--------------------------------------------------------------------------------------------------------------------

#endif