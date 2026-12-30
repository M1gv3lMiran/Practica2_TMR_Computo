#include <esp_http_server.h>
#include <cJSON.h>
#include "config.h"
#include "web.h"
#include "irq.h"
#include "mitm.h"
#include "heartbeat.h"
#include "supervisor.h"

static const char *TAG = "STF_P2:web";

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[]   asm("_binary_index_html_end");

// esta es la funcion que hace que la pagina web se envie al dispostivo que se conecta a la zona wifi
// Se ejecuta cada vez que alguien abre http://192.168.4.1.
//--------------------------------------------------------------------------------------------------------------------
static esp_err_t root_get(httpd_req_t *req)
{
    // le dice al navegador del dispositivo que se conecta al wifi que le vas a enviar un pagina web
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    //recibiendo: a quien se la envia, dónde empieza la pagina en la memoria y cuantos bytes ocupa
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start - 1); // ! para que es el -1
}
//--------------------------------------------------------------------------------------------------------------------

//--------------------------------------------------------------------------------------------------------------------
static esp_err_t status_get(httpd_req_t *req)
{
    // aqui creamos dos estructuras donde guardamos tanto el estado del sistema como del atacante
    status_t s;
    mitm_stats_t m;
    supervisor_get_status(&s);
    mitm_get_stats(&m);
    // Calcula el tiempo de la ultima medicion de temperatura buena
    long long age_ms = (esp_timer_get_time() - s.last_valid_us) / 1000;

    // Aqui creamos la variable que va a contener los datos importantes para mosntrarlos en la web
    //El resultado es un texto JSON, con nombres y valores:
    //{"state":1,"temp":23.40,"raw":[23.31,23.52],"src_core":0,"ok":1284}
    char json[512];
    int n = snprintf(json, sizeof(json),
        "{\"state\":%d,\"temp\":%.2f,\"raw\":[%.2f,%.2f],"
        "\"sensor_status\":%d,\"src_core\":%d,\"age_ms\":%lld,"
        "\"hb\":[%lu,%lu],\"alive\":[%d,%d],"
        "\"ok\":%lu,\"gap\":%lu,\"crc\":%lu,\"mac\":%lu,\"replay\":%lu,\"stale\":%lu,"
        "\"mitm\":%d,\"altered\":%lu,\"dropped\":%lu}",
        s.state, s.temp, s.raw[0], s.raw[1],
        s.sensor_status, s.src_core, age_ms,
        (unsigned long)heartbeat_count(0), (unsigned long)heartbeat_count(1),
        heartbeat_alive(0), heartbeat_alive(1),
        (unsigned long)s.n_ok, (unsigned long)s.n_gap, (unsigned long)s.n_bad_crc,
        (unsigned long)s.n_bad_mac, (unsigned long)s.n_replay, (unsigned long)s.n_stale,
        mitm_get_mode(), (unsigned long)m.altered, (unsigned long)m.dropped);

    // Este if no permite mandar un error si no cabe el texto dentro del char en vez de que se envie el texto cortado
    if (n < 0 || n >= (int)sizeof(json)) {   
        return httpd_resp_send_500(req);
    }

    // lo mismo que hemos hecho al principio de la funcion pero para enviar la cadena de caracteres
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json, n);
}
//--------------------------------------------------------------------------------------------------------------------

// ! falta explicacion
//--------------------------------------------------------------------------------------------------------------------
static esp_err_t irq_post(httpd_req_t *req)
{
    char body[64];
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        return ESP_FAIL;
    }
    body[len] = '\0';

    int code = 0;
    cJSON *root = cJSON_Parse(body);
    cJSON *item = cJSON_GetObjectItem(root, "code");
    if (cJSON_IsNumber(item)) {
        code = item->valueint;
    }
    cJSON_Delete(root);

    if (code < 1 || code > IRQ_RESET_STATS) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "code debe ir de 1 a 10");
    }

    httpd_resp_sendstr(req, "ok");   // primero contestar
    irq_raise(code);                 // despues la interrupcion
    return ESP_OK;
}
//--------------------------------------------------------------------------------------------------------------------

// ! falta explicacion
//--------------------------------------------------------------------------------------------------------------------
void web_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.core_id    = CORE_SERVICE;
    config.stack_size = 6144;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    httpd_uri_t root   = { .uri = "/",           .method = HTTP_GET,  .handler = root_get };
    httpd_uri_t status = { .uri = "/api/status", .method = HTTP_GET,  .handler = status_get };
    httpd_uri_t irq    = { .uri = "/api/irq",    .method = HTTP_POST, .handler = irq_post };
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &root));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &status));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &irq));

    ESP_LOGI(TAG, "Servidor web en marcha");
}
//--------------------------------------------------------------------------------------------------------------------
