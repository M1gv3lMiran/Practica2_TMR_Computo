#include "irq.h"
#include <driver/gpio.h>
#include <esp_attr.h>

// Cola para los avisos
static QueueHandle_t irq_q = NULL;
//Indica que boton se ha pulsado para saber que interrupcion es la que estamos pididendo
static volatile uint8_t pending_code = 0;
// la hora a la que se pulso el boton que provoca la interrupcion
static volatile int64_t t_raise_us = 0;

// Aqui lo que declaramos la ISR que lo que esta haciendo es apuntar la los datos que ha recibido la rutina por 
// una interrupcion y los deja en la cola de avisos que hemos creado antes
//--------------------------------------------------------------------------------------------------------------------
static void IRAM_ATTR isr(void *arg){
    // aqui lo que estamos apuntando son los diferentes datos que tiene la interrupcion
    irq_evt_t e = {
        .code    = pending_code, 
        .t_raise = t_raise_us,
        .t_isr   = esp_timer_get_time(), // hora actual
    };

    // ! tara para saber si se ha despertado una tarea mas importante de  la que esta en la cola
    BaseType_t woken = pdFALSE;
    // Copia la ficha e dentro de la cola de interrupcuiones pero al contrario que xQueuaSend a esta funcion 
    // le da igual se la cola esta llena, en el caso de que lo este se pierde el aviso y se le pasa woken por referencia 
    // porque si hay una tarea mas importante esperando se pasa a pdTRUE
    xQueueSendFromISR(irq_q,&e,&woken);
    //Aqui lo que hacemos es despertar la tarea TASK_IRQ si la woken es true en el caso de que fuera false seguirmos 
    //con el fujo normal.
    portYIELD_FROM_ISR(woken);
}
//--------------------------------------------------------------------------------------------------------------------


//--------------------------------------------------------------------------------------------------------------------
void irq_init(QueueHandle_t q){
    // guaradmos la cola que hemos recibido como parametro
    irq_q = q;

    gpio_config_t cfg = {
        // Aqui lo que estamos haciendo es poner a 1 el bit 4 de la mascara para hacer referencia al GPIO 4
        // es como si pusieramos 1ULL << 4
        // ! no he entendido del todo bien lo del ULL
        .pin_bit_mask = 1ULL << IRQ_GPIO,
        // Aqui lo estamos poniendo a como entrada y salida para que ppodemos cambiar su valor entre 0 y 1 ademas
        // de detectar los cambios de 0 a 1
        .mode = GPIO_MODE_INPUT_OUTPUT,
        // mantinee el gpio a 0 cuando nadie lo mueve
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        // esto es lo que indica cuando se realiza el cambio
        .intr_type = GPIO_INTR_POSEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    ESP_ERROR_CHECK(gpio_set_level(IRQ_GPIO, 0));
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(IRQ_GPIO, isr, NULL));
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
void irq_raise(uint8_t code){
    pending_code = code; //boton que se ha pulsado
    t_raise_us   = esp_timer_get_time(); // momento en el que se ha pulsado el boton
    gpio_set_level(IRQ_GPIO, 1);   // aqui salta la interrupcion
    gpio_set_level(IRQ_GPIO, 0);
}
//--------------------------------------------------------------------------------------------------------------------
