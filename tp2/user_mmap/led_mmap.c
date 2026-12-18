#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

/* Cyclone V HPS GPIO1 base address (hps_led0 = GPIO53 = bit 24 of GPIO1) */
#define GPIO1_BASE      0xFF709000UL
#define GPIO_SWPORTA_DR 0x00
#define GPIO_SWPORTA_DDR 0x04
#define HPS_LED0_BIT    (1U << 24)
#define MAP_SIZE        4096UL

int main(void)
{
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) {
        perror("open /dev/mem");
        return 1;
    }

    void *base = mmap(NULL, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, GPIO1_BASE);
    if (base == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return 1;
    }

    volatile uint32_t *dr = (volatile uint32_t *)((uint8_t *)base + GPIO_SWPORTA_DR);
    volatile uint32_t *ddr = (volatile uint32_t *)((uint8_t *)base + GPIO_SWPORTA_DDR);

    *ddr |= HPS_LED0_BIT;

    for (int i = 0; i < 10; i++) {
        *dr |= HPS_LED0_BIT;
        usleep(500000);
        *dr &= ~HPS_LED0_BIT;
        usleep(500000);
    }

    munmap(base, MAP_SIZE);
    close(fd);
    return 0;
}
