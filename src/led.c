#include "led.h"
#include <driver/gpio.h>

static int level = 0; // aqui le estamos dando un estado incial al led

// lo que estamos haciendo aqui es primero resetear el pin de la luz led y dejarlo en su configuracion por defecto
// despues le ponemos el pin del led como salida y partimos desde un estado de apagado
//--------------------------------------------------------------------------------------------------------------------
void led_init(void){
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
    led_set(false);
}
//--------------------------------------------------------------------------------------------------------------------

// Aqui lo que comprobamos es si el on es positivo entonces es que el led se tiene que encender por lo que 
// lo que  a la direccion de memoria del led le pasamos un 1 que siginifica que esta en alto o que se encienda
// mientras que si es false lo que se quiere decir es que el led esta apagado por lo que se le pasa a baja o un 0
//--------------------------------------------------------------------------------------------------------------------
void led_set(bool on){
    if(on == true){
        level = 1;
    }else{
        level = 0;
    }
    gpio_set_level(LED_GPIO,level);
}
//--------------------------------------------------------------------------------------------------------------------

// ! solo setea el estado del led contrario al actual
//--------------------------------------------------------------------------------------------------------------------
void led_toggle(void){
    led_set(!level);
}
//--------------------------------------------------------------------------------------------------------------------