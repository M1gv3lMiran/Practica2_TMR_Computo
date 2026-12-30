#ifndef __IRQ_H__
#define __IRQ_H__

#include "config.h"

// Aqui tomamos un pin que sabemos que no se va a usar, para que cuando el codigo 
// ponga a 1 este pin salte una interrupcion hardware real. Aqui lo que estamos haciendo es poner el pin 
// como GPIO_MODE_INPUT_OUTPUT con interrupcion por flanco de subida
#define IRQ_GPIO GPIO_NUM_4

// ! sirve para la maquina de estados de la web para saber que e slo que esta haciendo con las interrupciones
//--------------------------------------------------------------------------------------------------------------------
enum{
    IRQ_MITM_OFF = 7,
    IRQ_HANG_CORE0 = 8,
    IRQ_HANG_CORE1 = 9,
    IRQ_RESET_STATS = 10
};
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
typedef struct{
    uint8_t code; // Boton que se ha pulsado
    int64_t t_raise; //cuando se porvoca la interrupcion
    int64_t t_isr; // cuando la antendio la ISR
}irq_evt_t;
//--------------------------------------------------------------------------------------------------------------------

// Funcion para inicializar la cola de las interrupciones
//--------------------------------------------------------------------------------------------------------------------
void irq_init(QueueHandle_t q);
//--------------------------------------------------------------------------------------------------------------------

// Provoca la interrupción. Se llama cada vez que se pulsa un botón de la web.
//--------------------------------------------------------------------------------------------------------------------
void irq_raise(uint8_t code);
//--------------------------------------------------------------------------------------------------------------------

#endif