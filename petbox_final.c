#include <microhttpd.h>
#include <stdio.h>
#include <string.h>
#include <pigpio.h>
#include <unistd.h>

#define DT1 5
#define SCK1 6
#define DT2 20
#define SCK2 21
#define SERVO_MAMA 12
#define SERVO_SU   13
#define PORT 8080

float weight1 = 0.0, weight2 = 0.0;
long offset_1 = 0, offset_2 = 0;
float scale_factor = 22450.0; 

// --- GÜNCELLENMİŞ SERVO FONKSİYONU ---
// 'duration' parametresi kaç saniye açık kalacağını belirler
void trigger_servo(int pin, int duration) {
    printf("Servo calisiyor: GPIO %d, Sure: %d sn\n", pin, duration);
    gpioServo(pin, 2000); // Kapak Açık
    sleep(duration);      // Seçilen süre kadar bekle
    gpioServo(pin, 1000); // Kapak Kapalı
}

long read_hx711(int dt_pin, int sck_pin) {
    long count = 0;
    int timeout = 1000000;
    while (gpioRead(dt_pin) && timeout--) ; 
    for (int i = 0; i < 24; i++) {
        gpioWrite(sck_pin, PI_HIGH);
        gpioDelay(1); 
        count = count << 1;
        gpioWrite(sck_pin, PI_LOW);
        gpioDelay(1);
        if (gpioRead(dt_pin)) count++;
    }
    gpioWrite(sck_pin, PI_HIGH); gpioDelay(1);
    gpioWrite(sck_pin, PI_LOW);  gpioDelay(1);
    if (count & 0x800000) count |= ( (long)0xFF << 24 );
    return count;
}

enum MHD_Result request_handler(void *cls, struct MHD_Connection *connection,
                               const char *url, const char *method,
                               const char *version, const char *upload_data,
                               size_t *upload_data_size, void **con_cls) {
    char response_buffer[256];
    
    // 1. Durum Sorgulama
    if (strcmp(url, "/status") == 0) {
        sprintf(response_buffer, "{\"mama_g\": %.1f, \"su_g\": %.1f}", weight1, weight2);
    } 
    
    // 2. MAMA SEÇENEKLERİ
    else if (strcmp(url, "/feed/kisa") == 0) {
        trigger_servo(SERVO_MAMA, 1);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Kisa mama verildi\"}");
    }
    else if (strcmp(url, "/feed/orta") == 0) {
        trigger_servo(SERVO_MAMA, 3);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Orta mama verildi\"}");
    }
    else if (strcmp(url, "/feed/uzun") == 0) {
        trigger_servo(SERVO_MAMA, 5);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Uzun mama verildi\"}");
    }

    // 3. SU SEÇENEKLERİ
    else if (strcmp(url, "/water/kisa") == 0) {
        trigger_servo(SERVO_SU, 1);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Kisa su verildi\"}");
    }
    else if (strcmp(url, "/water/orta") == 0) {
        trigger_servo(SERVO_SU, 3);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Orta su verildi\"}");
    }
    else if (strcmp(url, "/water/uzun") == 0) {
        trigger_servo(SERVO_SU, 5);
        sprintf(response_buffer, "{\"status\": \"ok\", \"info\": \"Uzun su verildi\"}");
    }
    else {
        return MHD_NO;
    }

    struct MHD_Response *response = MHD_create_response_from_buffer(strlen(response_buffer),
                                                                  (void*)response_buffer, 
                                                                  MHD_RESPMEM_MUST_COPY);
    MHD_add_response_header(response, "Content-Type", "application/json");
    MHD_add_response_header(response, "Access-Control-Allow-Origin", "*");
    
    enum MHD_Result ret = MHD_queue_response(connection, MHD_HTTP_OK, response);
    MHD_destroy_response(response);
    return ret;
}

int main() {
    if (gpioInitialise() < 0) return 1;

    gpioSetMode(DT1, PI_INPUT); gpioSetMode(SCK1, PI_OUTPUT);
    gpioSetMode(DT2, PI_INPUT); gpioSetMode(SCK2, PI_OUTPUT);
    
    // Servoları başlangıçta kapat
    gpioServo(SERVO_MAMA, 1000);
    gpioServo(SERVO_SU, 1000);

    printf("Sifirlaniyor... Lutfen bekleyin.\n");
    long sum1 = 0, sum2 = 0;
    for(int i=0; i<15; i++) {
        sum1 += read_hx711(DT1, SCK1);
        sum2 += read_hx711(DT2, SCK2);
        usleep(50000);
    }
    offset_1 = sum1 / 15;
    offset_2 = sum2 / 15;

    struct MHD_Daemon *daemon = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD, PORT, NULL, NULL,
                                                &request_handler, NULL, MHD_OPTION_END);

    printf("Sunucu Aktif! IP:8080 adresinden ulasabilirsiniz.\n");

    while (1) {
        weight1 = (float)(read_hx711(DT1, SCK1) - offset_1) / scale_factor;
        weight2 = (float)(read_hx711(DT2, SCK2) - offset_2) / scale_factor;
        printf("M: %.1f g | S: %.1f g\r", weight1, weight2);
        fflush(stdout);
        usleep(200000);
    }

    MHD_stop_daemon(daemon);
    gpioTerminate();
    return 0;
}