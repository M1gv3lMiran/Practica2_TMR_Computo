#include "channel.h"
#include "config.h"
#include <mbedtls/md.h>

// Parte que se usa para la Firma HMAC
// La gran pregunta: ¿Como el atacamte y la key estan en el mismo sitema esto es un poco tonto, no?
// Como esto es una simulacion para hacer inyeccion de errores, etc , aunque el atacante se encuentre
// en el mismo sistema vamos a ovbiar que pueda tener acceso a la key porque no se ha parado a mirarlo 
// dentro del filetunning que le han metido al agente que esta tacando obviaron que alguien fuera tan 
// inteligente JAJJAJJJA 
//--------------------------------------------------------------------------------------------------------------------
#if CFG_USE_HMAC

// esta es la clave del HMAC que supuestamente no sabe el atacante
// ! estaria chulo esplicar un poco HMAC para saber porque son los nuemeor asi 
static const uint8_t HMAC_KEY[32] = {
    0x5A, 0x1F, 0xC3, 0x77, 0x08, 0xE2, 0x9B, 0x44, 0xD0, 0x3C, 0x6E, 0xA1, 0x12, 0xF5, 0x88, 0x2B,
    0x97, 0x4D, 0x01, 0xBE, 0x63, 0xC9, 0x2A, 0x7F, 0xE4, 0x50, 0x1B, 0x86, 0xDA, 0x35, 0xAF, 0x0C
};

// ! mejorar la explicacion
// Esta funcion solo se usa aqui y lo que hacemos es calcular la firma del payload y deja sus primero 8 bytes en mac
static void compute_mac(const  payload_t *p, uint8_t mac[8]){
    uint8_t full[32]; // SHA-256 da 32 bytes -> que va a ser el resultado del cifrado
    mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), // ! no se para que es esto
                    HMAC_KEY, sizeof(HMAC_KEY), // la clave del cifrado
                    (const uint8_t *)p, sizeof (*p), // los datos / el payload entero
                    full);
    memcpy(mac,full,8);
}

#endif
//--------------------------------------------------------------------------------------------------------------------

//contador de secuencia del emisor 
//--------------------------------------------------------------------------------------------------------------------
static uint32_t next_seq = 1;
//--------------------------------------------------------------------------------------------------------------------

// Cerrojo entre nucleos, se puede selllar copias en el CORE1 
// ! no he entendido nada de esto
//--------------------------------------------------------------------------------------------------------------------
static portMUX_TYPE seq_mux = portMUX_INITIALIZER_UNLOCKED;
//--------------------------------------------------------------------------------------------------------------------

// ! añadir explicacion de esta funcion para entender que hace
//--------------------------------------------------------------------------------------------------------------------
void channel_seal(frame_t *f){

    //Primero  indicamos el numero de seq en el que nos encontramos
    //! entiendo que esto sera como entran dentro de la seccion critica donde se puden producir fallos
    portENTER_CRITICAL(&seq_mux);
    f->p.seq = next_seq++;
    portEXIT_CRITICAL(&seq_mux);

    // Ahora realizamos el envio
    f->p.t_us = esp_timer_get_time();

    //3. CRC32 de todo el payload. Siempre lo último: si tocas p después, el CRC ya no vale.
    // ! no entiendo esto nadaS
    #if CFG_USE_CRC
        f->crc = esp_rom_crc32_le(0, (const uint8_t *)&f->p, sizeof(f->p));
    #endif

    // ! entiendo que lo que esta haciendo aqui es cifrar el mensaje pero no esto seguro
    #if CFG_USE_HMAC
        compute_mac(&f->p, f->mac);
    #endif
}
//--------------------------------------------------------------------------------------------------------------------

// ! no se nada esto porque lo he pegado tal cual porque me tengo que ir al curro a trabajar
// ! me tengo que parar a entenderlo para saber lo que hace cuando llegue de trabajar
//--------------------------------------------------------------------------------------------------------------------
ch_result_t channel_check(const frame_t *f, uint32_t *last_seq)
{
    // 1. Integridad: ¿el contenido es el mismo que selló el emisor?
#if CFG_USE_CRC
    uint32_t crc = esp_rom_crc32_le(0, (const uint8_t *)&f->p, sizeof(f->p));
    if (crc != f->crc) {
        return CH_BAD_CRC;
    }
#endif

    // 2. Autenticidad: se añade en el paso 6
    // ! esta cosa no entiendo que es lo que esta haciendo aqui, creo que esta comprobando el cifrado
#if CFG_USE_HMAC
    uint8_t mac[8];
    compute_mac(&f->p, mac); // Aqui va la firma que deberia tener
    if (memcmp(mac, f->mac, sizeof(mac)) != 0){ //comprobamos si coincide con la firma que trae
        return CH_BAD_MAC; //! esto tiene que ver con la maquina de estado sino tendriamos que meter un control de errores para que no le dejara pasar no???
    } 
#endif

#if CFG_USE_SEQ
    // 3. Frescura por secuencia: ¿es más nueva que la última aceptada?
    if (f->p.seq <= *last_seq) {
        return CH_REPLAY;
    }

    // 4. Frescura por tiempo: ¿cuánto ha tardado en llegar?
    int64_t age_us = esp_timer_get_time() - f->p.t_us;
    if (age_us > (int64_t)FRAME_MAX_AGE_MS * 1000) {
        return CH_STALE;
    }

    // 5. Aceptada. ¿Faltaba alguna entre la anterior y esta?
    bool gap = (f->p.seq > *last_seq + 1);
    *last_seq = f->p.seq;
    return gap ? CH_GAP : CH_OK;
#else
    return CH_OK;
#endif
}
//--------------------------------------------------------------------------------------------------------------------

