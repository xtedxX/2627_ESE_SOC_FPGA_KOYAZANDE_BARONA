#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

/* Bridge lwhps2fpga base address + custom_leds_0 offset 0x0 */
#define LWHPS2FPGA_BASE   0xFF200000UL
#define CUSTOM_LEDS_OFF   0x00000000UL
#define MAP_SIZE          4096UL

int main(void)
{
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) {
        perror("open /dev/mem");
        return 1;
    }

    void *bridge = mmap(NULL, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, LWHPS2FPGA_BASE);
    if (bridge == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return 1;
    }

    volatile uint32_t *leds = (volatile uint32_t *)((uint8_t *)bridge + CUSTOM_LEDS_OFF);

    for (int i = 0; i < 16; i++) {
        *leds = (uint32_t)(1U << (i % 8));
        usleep(200000);
    }
    *leds = 0x00;

    munmap(bridge, MAP_SIZE);
    close(fd);
    return 0;
}
