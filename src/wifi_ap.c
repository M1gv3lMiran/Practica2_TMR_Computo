#include "wifi_ap.h"
#include <esp_wifi.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_log.h>

static const char *TAG = "STF_P2:wifi";

void wifi_ap_start(void){
    // Primero lo que hacemos es preparar la red
    // esto arranca la parte del esp que entiende de redes 
    ESP_ERROR_CHECK(esp_netif_init());
    // Aqui creamos un buzon que sencarga de recibir los mensajes que ocurren dentro de la red wifi como cuando 
    //se conecta un nuevo dispositivo o cuando se enciende el wifi
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    // Creamos la conexion de red del punto de acceso
    // Dandole al esp32 la direccion 192.168.4.1 y prepara el reparto de las direcciones a los dispositivos que se conectan
    esp_netif_create_default_wifi_ap();

    // Arrancamos el driver del wifi dentro del esp32
    // Declaramos la variable que contiene los ajustes del driver y lo rellenamos con unos ajustes por defecto del mismo 
    // porque el driver tiene muchisimos ajustes ysolo vamos a tocar algunos y los demas no se pueden dejar con valores 
    // vacios o basura
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    // Aqui lo que hacemos dentro de la funcion que reinicia la placa si algo falla es reservar memoria  apr alos ajustes 
    // que rellenamos y creamos la tarea del wifi
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    // Como queremos que se muestre la web
    // Los datos que queremos cambiar de la red wifi
    wifi_config_t ap_cfg = {
        .ap = {
            .ssid = WIFI_AP_SSID,
            .password = WIFI_AP_PASS,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = WIFI_AP_MAX_CONN,
        },
    };

    // Aplicar los cambios y encender
    // Aqui lo que hacemos es poner el esp para qeu cree su propia red wifi
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    // ! aqui lo que estamos haciendo es pasarle a la parte que crea la zona wifi los datos que hemos rellenado antes con la contraseña y el nombre
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    // Esta funcion lo que hace es encender el wifi par aque lo puedan ver los dispositivos
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Red %s creada. Panel en http://192.168.4.1", WIFI_AP_SSID);
}