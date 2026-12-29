#include "mitm.h"
#include "channel.h"

static const char *TAG = "STF_P2:task_mitm";

// Lo escribe task_irq (CORE1) y lo lee task_mitm (cualquier núcleo).
//--------------------------------------------------------------------------------------------------------------------
static portMUX_TYPE mitm_mux = portMUX_INITIALIZER_UNLOCKED; // ! no se lo que hace
static mitm_mode_t mode = MITM_OFF; // estado por defecto en el que nos encontramos al inicializar
static uint32_t param = 0; // inicializador de la variable para los parametros del mitm
static mitm_stats_t stats = {0}; // valor por defecto de la variable que encarga del estado respeto a las tramas que pasan por aqui
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
void mitm_set_mode(mitm_mode_t m, uint32_t p){

    // ! lo que estamos mirando es si el m tiene mas modos de los que tenemos declarados, pero se ignora en caso de que sea vd
    // ! control de errores un poco inutil pero alomejor despues se quita
    if (m >= MITM_N_MODES){
        return; 
    }

    // entramos y salimos de la seccion critica para poder modificar datos sensibles dentro del mitm
    // ya que estamos cambiando tando el nodo como los parametros con los que vamos a saber el estado del modulo del mitm
    portENTER_CRITICAL(&mitm_mux);
    mode = m;
    param = p;
    portEXIT_CRITICAL(&mitm_mux);
    
    ESP_LOGW(TAG, "Modo MITM -> %d (param %lu)", (int)m, (unsigned long)p);
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
mitm_mode_t mitm_get_mode(void){

    // Aqui tendemos que crear un auxiliar para devolver el valor para que no se quede el semaforo de la seccion 
    // critica abierto y por lo tanto sea un proceso que bloquee la seccion critica del sistema
    portENTER_CRITICAL(&mitm_mux);
    mitm_mode_t aux = mode;
    portEXIT_CRITICAL(&mitm_mux);
    return aux; 
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
void mitm_get_stats(mitm_stats_t *out){
    // entramos en seccion critica para rellenar el out con los datos que tenemos del stats del sistema
    portENTER_CRITICAL(&mitm_mux);
    *out = stats;
    portEXIT_CRITICAL(&mitm_mux);
}
//--------------------------------------------------------------------------------------------------------------------


//--------------------------------------------------------------------------------------------------------------------
void mitm_reset_stats(void){
    // entramos en seccion critica y dejamos en blanco lo que hay en stats para resetearlo
    portENTER_CRITICAL(&mitm_mux);
    memset(&stats,0,sizeof(stats));
    portEXIT_CRITICAL(&mitm_mux);
}
//--------------------------------------------------------------------------------------------------------------------

// ! de donde se saca lo de counter, de donde viene esa funcion
// Suma 1 a un contador con el cerrojo puesto. static: solo se usa aquí para no tener que poner todo el rato 
// lo de entrar dentro de la seccion critica y salir cada vez que se aumente un contador
//--------------------------------------------------------------------------------------------------------------------
static void count(uint32_t *counter)
{
    portENTER_CRITICAL(&mitm_mux);
    (*counter)++;
    portEXIT_CRITICAL(&mitm_mux);
}
//--------------------------------------------------------------------------------------------------------------------


//--------------------------------------------------------------------------------------------------------------------
SYSTEM_TASK(TASK_MITM)
{
    TASK_BEGIN();
	ESP_LOGI(TAG,"Task MITM running");

    task_mitm_args_t *ptr_args = (task_mitm_args_t*) TASK_ARGS; // sirve para crear un objeto con los arguemntos del mitm
    QueueHandle_t *in = ptr_args->in; // muestras del sensor
    QueueHandle_t *out = ptr_args->out; //tramas que van hacia el canal

    frame_t saved; //trama guaradada para el REPLAY
    bool have_saved = false; // valor por defecto en false ya que no hay nada guardado dentro de saved
    TickType_t wait = pdMS_TO_TICKS(SAMPLE_PERIOD_MS*2);

    TASK_LOOP()
    {
        
        frame_t f;
        
        // Control de errores apra saber si estamos consiguiendo muestras o no esta llegando nada
        //-------------------------------------------------------------------------------------------------------
        if (xQueueReceive(*in,&f,wait) != pdTRUE)
        {
            ESP_LOGW(TAG,"No ha llegado nada seguimos esperando.");
            continue;
        }
        //-------------------------------------------------------------------------------------------------------

        // aqui hacemos una copia del modo actual
        // ! no se porque se hace aqui una foto del modo actual pero bueno
        mitm_mode_t m;
        uint32_t p;
        
        // ! esto se podria hacer como un funcion no ??
        portENTER_CRITICAL(&mitm_mux);
        m = mode;
        p = param;
        portEXIT_CRITICAL(&mitm_mux);

        bool send = true; // esto es para saber si se reenvia al final

        // Ahora voy a hacer un swicth  para la maquina de estados que hemos hecho dentro del man in the middle
        switch (m)
        {
        case MITM_OFF:
            have_saved = false; // el proximo replay guaradar una trama nueva 
            break;

        case MITM_CORRUPT:
            uint32_t bit = esp_random() % (sizeof(f.p) * 8); // lo que esta haciendo es randomizar un bit aleatorio del payload de la trama
            uint8_t *bytes = (uint8_t*)&f.p; // ! no entiendo que es lo que hago aqui 
            bytes[bit/8] ^= (uint8_t)(1u << (bit % 8)); // ! esto lo que hace es invertir algo pero la vd que no entiendo lo que hago aqui
            count(&stats.altered);
            break;

        case MITM_DROP:
            uint32_t pct = p ? p : MITM_DEFAULT_DROP_PCT;
            if ((esp_random() % 100) < pct) {
                send = false;
                count(&stats.dropped);
            }
            break;

        case MITM_REPLAY:
            if(!have_saved){
                saved = f;
                have_saved = true;
            }else{
                f=saved;
                count(&stats.altered);
            }
            break;

        case MITM_DELAY:
            vTaskDelay(pdMS_TO_TICKS(p ? p : MITM_DEFAULT_DELAY_MS));
            count(&stats.altered);
            break;

        case MITM_FORGE_CRC:
            f.p.temp = MITM_FORGED_TEMP;
            f.p.valid = true; // ! si hay un error porque estamos poniendo su estado true en si es valido, creo que es por la siguiente linea que lo arregla
            f.crc = esp_rom_crc32_le(0, (const uint8_t *)&f.p, sizeof(f.p)); // ! lo que hace es tapar la huella pero no lo entiendo del todo
            count(&stats.altered);
            break;

        case MITM_FORGE_RAW:
            f.p.temp = MITM_FORGED_TEMP; // cambiamos el crc por el crc antiguo que si estaba bien
            f.p.valid = true;
            count(&stats.altered);
            break;
        
        default:
            break;
        }

        if (send) {
            if (xQueueSend(*out, &f, 0) == pdTRUE) {
                count(&stats.forwarded);
            } else {
                ESP_LOGW(TAG, "Cola hacia el CORE1 llena. Trama perdida");
            }
        }

    }

    ESP_LOGI(TAG, "Deteniendo la tarea...");
    TASK_END();
}
//--------------------------------------------------------------------------------------------------------------------