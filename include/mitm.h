#ifndef __MITM_H__
#define __MITM_H__

#include "config.h"

// Modos de ataque. El orden coincide con los códigos 1–6 de task_irq (paso 10):
// el código que llega de la web se puede usar directamente como modo.
//--------------------------------------------------------------------------------------------------------------------
typedef enum {
    MITM_OFF = 0, // para cuando esta apagado es decir el canal esta sano y reenvia tal cual
    MITM_CORRUPT, // invierte un bit al azar del payload provocando ruido y fallos de memoria , es detectado por el CRC
    MITM_DROP, // Tira la trama provocando perdida de informacion y detectado por un hueco en la secuencia
    MITM_DELAY, // retiene tramas lo qeu hace que el canal se vuelva lento cosa qu edetecta la marca de tiempo
    MITM_REPLAY, // reenvía siempre la misma trama vieja
    MITM_FORGE_CRC, // cambia temp por un valor falso provocando que se recalcule el CRC detectado por el HMAC este solo lo hacen atacantes que saben el protocolo de comunicacion
    MITM_FORGE_RAW, // cambia el temp,pero sin tocar el crc por lo que el propio crc es el que se da cuenta, esto es una manipulacion bastante torpe
    MITM_N_MODES // cuenta cuantos modos hay
} mitm_mode_t;
//--------------------------------------------------------------------------------------------------------------------

// Valores de por defecto cuando el parametro es 0
//--------------------------------------------------------------------------------------------------------------------
#define MITM_DEFAULT_DROP_PCT 50 // % de tramas que se tiran
#define MITM_DEFAULT_DELAY_MS 600 // ms de retencion que tiene que ser menor que el FRAME_MAX_AGE_MS
#define MITM_FORGED_TEMP 20.0f // valor flaso creible a proposito para comprobar fallos
//--------------------------------------------------------------------------------------------------------------------

// Contadores del atacante para compararlos con el de superviviente
//--------------------------------------------------------------------------------------------------------------------
typedef struct{
    uint32_t forwarded; // tramas que se han dejado pasar 
    uint32_t altered; // tramas que se han retenido, modificado o repetido
    uint32_t dropped; // tramas que se han tirado
} mitm_stats_t;
//--------------------------------------------------------------------------------------------------------------------

// Esta es la funcion que se encarga a de cambiar a modo activo cuando ocurre un ataque por aqui el cual 
// como nos encontramos en un entorno controlado viende de parte de una interrupcion de la pagina web 
// ataque el cua tambien cambia el estado en la maquina de estados que hay dentro del mitm
//--------------------------------------------------------------------------------------------------------------------
void mitm_set_mode(mitm_mode_t m, uint32_t p);
//--------------------------------------------------------------------------------------------------------------------

// devuelve el valor activo en el que nos encontramos en el momento en el que se le llama
//--------------------------------------------------------------------------------------------------------------------
mitm_mode_t mitm_get_mode(void);
//--------------------------------------------------------------------------------------------------------------------

// se encarga de copiar dentro de nuestra muestra los contadores de los diferentes tipos de tramas que hemos recibido
// cuando digo tipos de tramas me refiero si son tramas que hemos dejado pasar, tramas alteradas o tramas que hemos tirado
//--------------------------------------------------------------------------------------------------------------------
void mitm_get_stats(mitm_stats_t *out);
//--------------------------------------------------------------------------------------------------------------------

// Pone todos los contadores a cero y se utiliza para emoezar el experimento
//--------------------------------------------------------------------------------------------------------------------
void mitm_reset_stats(void);
//--------------------------------------------------------------------------------------------------------------------

#endif