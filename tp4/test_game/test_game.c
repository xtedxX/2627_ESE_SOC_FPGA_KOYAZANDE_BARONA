#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define DEV_GAME      "/dev/game"
#define NUM_SPRITES   64
#define REG_COMMIT    0x400
#define REG_IRQ_ACK   0x404
#define REG_IRQ_MASK  0x408
#define REG_BUTTONS   0x40C
#define REG_LEDS      0x410

struct sprite_hw {
	uint32_t xy;     /* [15:0] = x, [31:16] = y */
	uint32_t wh;     /* [15:0] = width, [31:16] = height */
	uint32_t color;  /* [23:0] = 0xRRGGBB */
	uint32_t rsv;
};

static inline uint32_t pack_u16(uint16_t lo, uint16_t hi)
{
	return ((uint32_t)hi << 16) | (uint32_t)lo;
}

static int write_sprite(int fd, int idx, uint16_t x, uint16_t y,
			uint16_t w, uint16_t h, uint32_t rgb)
{
	struct sprite_hw sp = {
		.xy    = pack_u16(x, y),
		.wh    = pack_u16(w, h),
		.color = rgb & 0x00FFFFFFU,
		.rsv   = 0,
	};
	off_t off = (off_t)(idx * sizeof(sp));
	ssize_t n = pwrite(fd, &sp, sizeof(sp), off);
	return (n == (ssize_t)sizeof(sp)) ? 0 : -1;
}

static int commit_sprites(int fd)
{
	uint32_t one = 1;
	return (pwrite(fd, &one, sizeof(one), REG_COMMIT) == sizeof(one)) ? 0 : -1;
}

static double elapsed_ms(struct timespec a, struct timespec b)
{
	return (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_nsec - a.tv_nsec) / 1e6;
}

int main(void)
{
	int fd, fd2, fd_nb;
	uint32_t f1 = 0, f2 = 0, val = 1;
	struct timespec t0, t1;
	struct pollfd pfd;

	fd = open(DEV_GAME, O_RDWR);
	if (fd < 0) {
		perror("open " DEV_GAME);
		return 1;
	}

	/* 1. Test sécurité : accès IRQ et écriture REG_BUTTONS interdits depuis user space */
	if (pwrite(fd, &val, sizeof(val), REG_IRQ_ACK) >= 0 || errno != EACCES) {
		fprintf(stderr, "FAIL: REG_IRQ_ACK write devrait renvoyer EACCES\n");
		return 1;
	}
	if (pwrite(fd, &val, sizeof(val), REG_IRQ_MASK) >= 0 || errno != EACCES) {
		fprintf(stderr, "FAIL: REG_IRQ_MASK write devrait renvoyer EACCES\n");
		return 1;
	}
	if (pread(fd, &val, sizeof(val), REG_IRQ_ACK) >= 0 || errno != EACCES) {
		fprintf(stderr, "FAIL: REG_IRQ_ACK read devrait renvoyer EACCES\n");
		return 1;
	}
	if (pread(fd, &val, sizeof(val), REG_IRQ_MASK) >= 0 || errno != EACCES) {
		fprintf(stderr, "FAIL: REG_IRQ_MASK read devrait renvoyer EACCES\n");
		return 1;
	}
	if (pwrite(fd, &val, sizeof(val), REG_BUTTONS) >= 0 || errno != EACCES) {
		fprintf(stderr, "FAIL: REG_BUTTONS write devrait renvoyer EACCES\n");
		return 1;
	}
	printf("[PASS] Protection REG_IRQ_ACK / REG_IRQ_MASK / REG_BUTTONS (write)\n");

	/* 2. Test O_NONBLOCK -> -EAGAIN */
	fd_nb = open(DEV_GAME, O_RDONLY | O_NONBLOCK);
	if (fd_nb < 0) {
		perror("open O_NONBLOCK");
		return 1;
	}
	if (read(fd_nb, &f1, sizeof(f1)) >= 0 || errno != EAGAIN) {
		fprintf(stderr, "FAIL: read O_NONBLOCK immédiat devrait renvoyer EAGAIN\n");
		close(fd_nb);
		return 1;
	}
	close(fd_nb);
	printf("[PASS] O_NONBLOCK -> EAGAIN\n");

	/* 3. Test VSync 60 Hz (~16.67 ms/frame) et indépendance de deux descripteurs */
	fd2 = open(DEV_GAME, O_RDONLY);
	if (fd2 < 0) {
		perror("open fd2");
		return 1;
	}

	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (int i = 0; i < 60; i++) {
		if (read(fd, &f1, sizeof(f1)) != sizeof(f1)) {
			perror("read fd");
			return 1;
		}
		if (i > 0 && f1 <= f2) {
			fprintf(stderr, "FAIL: frame non croissante (%u <= %u)\n", f1, f2);
			return 1;
		}
		f2 = f1;
	}
	clock_gettime(CLOCK_MONOTONIC, &t1);
	double ms = elapsed_ms(t0, t1);
	printf("[PASS] 60 frames lues en %.2f ms (%.2f Hz), dernière frame=%u\n",
	       ms, 60000.0 / ms, f1);

	/* fd2 n'a pas encore lu : poll() doit signaler EPOLLIN immédiatement */
	pfd.fd = fd2;
	pfd.events = POLLIN;
	if (poll(&pfd, 1, 0) <= 0 || !(pfd.revents & POLLIN)) {
		fprintf(stderr, "FAIL: fd2 devrait être lisible après 60 frames\n");
		return 1;
	}
	uint32_t f_fd2 = 0;
	if (read(fd2, &f_fd2, sizeof(f_fd2)) != sizeof(f_fd2)) {
		perror("read fd2");
		return 1;
	}
	close(fd2);
	printf("[PASS] Indépendance last_seen + poll() (fd2 frame=%u)\n", f_fd2);

	/* 4. Test affichage sprites : priorité sprite 0 > sprite 1, masquage w=0, animation 3s */
	for (int i = 0; i < NUM_SPRITES; i++)
		write_sprite(fd, i, 0, 0, 0, 0, 0);

	/* Sprite 1 : grand carré rouge fixe au centre */
	write_sprite(fd, 1, 540, 260, 200, 200, 0xFF0000);
	/* Sprite 2 : masqué (width = 0) ne doit pas apparaître */
	write_sprite(fd, 2, 560, 280, 0, 100, 0x00FF00);
	/* Sprite 0 : carré blanc mobile (prioritaire devant le rouge) */
	for (int frame = 0; frame < 180; frame++) {
		if (read(fd, &f1, sizeof(f1)) != sizeof(f1)) {
			perror("read anim");
			return 1;
		}
		uint16_t x = (uint16_t)(200 + (frame * 5) % 880);
		write_sprite(fd, 0, x, 310, 100, 100, 0xFFFFFF);

		/* Animation chenillard sur les 10 LEDs TELECRAN */
		uint32_t leds = 1U << ((frame / 6) % 10);
		pwrite(fd, &leds, sizeof(leds), REG_LEDS);

		/* Lecture non bloquante des boutons poussoirs */
		uint32_t btns = 0;
		if (pread(fd, &btns, sizeof(btns), REG_BUTTONS) != sizeof(btns)) {
			perror("pread REG_BUTTONS");
			return 1;
		}
		if (frame % 60 == 0)
			printf("  t=%ds REG_BUTTONS=0x%x (LEFT_PB=%u RIGHT_PB=%u)\n",
			       frame / 60, btns, btns & 1U, (btns >> 1) & 1U);

		commit_sprites(fd);
	}

	/* 5. Test Ticket 04 : pread(REG_BUTTONS) non bloquant -> pwrite(REG_LEDS) */
	uint32_t idle_btns = 0;
	if (pread(fd, &idle_btns, sizeof(idle_btns), REG_BUTTONS) != sizeof(idle_btns)) {
		perror("pread REG_BUTTONS init");
		return 1;
	}
	idle_btns &= 0x3U;
	uint32_t prev_btns = idle_btns;
	int btn_events = 0;

	printf("[INFO] Test boutons -> LEDs pendant 5s (etat repos=0x%x). "
	       "Appuyez sur LEFT_PB / RIGHT_PB...\n", idle_btns);

	for (int frame = 0; frame < 300; frame++) {
		if (read(fd, &f1, sizeof(f1)) != sizeof(f1)) {
			perror("read btn loop");
			return 1;
		}
		uint32_t btns = 0;
		if (pread(fd, &btns, sizeof(btns), REG_BUTTONS) != sizeof(btns)) {
			perror("pread REG_BUTTONS");
			return 1;
		}
		btns &= 0x3U;

		uint32_t pressed = btns ^ idle_btns;
		uint32_t leds = 0;
		if (pressed & 0x1U)
			leds |= 0x01FU; /* LED0..LED4 pour LEFT_PB */
		if (pressed & 0x2U)
			leds |= 0x3E0U; /* LED5..LED9 pour RIGHT_PB */

		if (pwrite(fd, &leds, sizeof(leds), REG_LEDS) != sizeof(leds)) {
			perror("pwrite REG_LEDS");
			return 1;
		}

		if (btns != prev_btns) {
			btn_events++;
			printf("  [BTN] frame=%u raw=0x%x LEFT_PB=%u RIGHT_PB=%u -> LEDS=0x%03x\n",
			       f1, btns, pressed & 0x1U, (pressed >> 1) & 0x1U, leds);
			prev_btns = btns;
		}
	}
	printf("[PASS] Test boutons -> LEDs (%d transition(s) detectee(s))\n", btn_events);

	uint32_t zero = 0;
	pwrite(fd, &zero, sizeof(zero), REG_LEDS);
	close(fd);
	printf("[PASS] Test Seam 3 (/dev/game) terminé avec succès.\n");
	return 0;
}
