#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define LED_BRIGHTNESS_PATH "/sys/class/leds/hps_led0/brightness"

int main(void)
{
    int fd = open(LED_BRIGHTNESS_PATH, O_WRONLY);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    for (int i = 0; i < 10; i++) {
        if (write(fd, "1\n", 2) < 0) {
            perror("write 1");
            break;
        }
        usleep(500000);

        if (write(fd, "0\n", 2) < 0) {
            perror("write 0");
            break;
        }
        usleep(500000);
    }

    close(fd);
    return 0;
}
