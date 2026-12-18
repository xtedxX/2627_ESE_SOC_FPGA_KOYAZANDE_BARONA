#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DEV_GAME      "/dev/game"
#define DEV_ENC0      "/dev/encoder0"
#define DEV_ENC1      "/dev/encoder1"

#define NUM_SPRITES   64
#define REG_COMMIT    0x400
#define REG_BUTTONS   0x40C
#define REG_LEDS      0x410

#define SCREEN_W      1280
#define SCREEN_H      720
#define WALL_W        12

#define PADDLE_W      140
#define PADDLE_H      16
#define PADDLE_TOP_Y  44
#define PADDLE_BOT_Y  (SCREEN_H - 44 - PADDLE_H)
#define PADDLE_SPEED  6

#define BALL_SIZE     14
#define BALL_SPEED_Y  6.0f
#define BALL_MAX_VX   7.5f

#define BRICK_COLS    9
#define BRICK_ROWS    5
#define BRICK_COUNT   (BRICK_COLS * BRICK_ROWS)
#define BRICK_W       116
#define BRICK_H       22
#define BRICK_GAP_X   14
#define BRICK_GAP_Y   10
#define BRICK_START_X 62
#define BRICK_START_Y_VS   285
#define BRICK_START_Y_COOP 70
#define COOP_WALL_TOP_Y    34
#define COOP_WALL_TOP_H    10

#define MAX_LIVES     5
#define DEBOUNCE_N    3

/* Attribution des 64 sprites (0 = prioritaire) */
#define SP_BALL       0
#define SP_PADDLE_TOP 1
#define SP_PADDLE_BOT 2
#define SP_WALL_L     3
#define SP_WALL_R     4
#define SP_PAUSE_L    5
#define SP_PAUSE_R    6
#define SP_LIVES_P1   7   /* 7..11  (5 vies joueur haut) */
#define SP_LIVES_P2   12  /* 12..16 (5 vies joueur bas)  */
#define SP_SCORE_P1   17
#define SP_SCORE_P2   18
#define SP_BRICKS     19  /* 19..63 (45 briques)         */

struct sprite_hw {
	uint32_t xy;
	uint32_t wh;
	uint32_t color;
	uint32_t rsv;
};

enum game_mode {
	MODE_VS = 0,
	MODE_COOP,
};

enum game_state {
	STATE_WAIT_SERVE = 0,
	STATE_PLAYING,
	STATE_PAUSED,
	STATE_GAME_OVER,
};

struct brick {
	uint16_t x;
	uint16_t y;
	uint32_t color;
	bool alive;
};

struct btn_debounce {
	uint32_t debounced;
	uint8_t cnt[2];
};

static volatile sig_atomic_t running = 1;

static void handle_sigint(int sig)
{
	(void)sig;
	running = 0;
}

static inline uint32_t pack_u16(uint16_t lo, uint16_t hi)
{
	return ((uint32_t)hi << 16) | (uint32_t)lo;
}

static void set_sprite(struct sprite_hw *shadow, bool *dirty, int idx,
		       uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t rgb)
{
	struct sprite_hw next = {
		.xy    = pack_u16(x, y),
		.wh    = pack_u16(w, h),
		.color = rgb & 0x00FFFFFFU,
		.rsv   = 0,
	};
	if (memcmp(&shadow[idx], &next, sizeof(next)) != 0) {
		shadow[idx] = next;
		dirty[idx] = true;
	}
}

static int flush_sprites(int fd_game, struct sprite_hw *shadow, bool *dirty, uint32_t leds)
{
	for (int i = 0; i < NUM_SPRITES; i++) {
		if (!dirty[i])
			continue;
		off_t off = (off_t)(i * sizeof(struct sprite_hw));
		if (pwrite(fd_game, &shadow[i], sizeof(shadow[i]), off) != sizeof(shadow[i]))
			return -1;
		dirty[i] = false;
	}
	if (pwrite(fd_game, &leds, sizeof(leds), REG_LEDS) != sizeof(leds))
		return -1;
	uint32_t one = 1;
	if (pwrite(fd_game, &one, sizeof(one), REG_COMMIT) != sizeof(one))
		return -1;
	return 0;
}

static uint32_t update_buttons(struct btn_debounce *db, uint32_t raw_btns)
{
	/* Boutons actifs à l'état bas sur la carte TELECRAN */
	uint32_t cur = (~raw_btns) & 0x3U;
	uint32_t pressed_edge = 0;

	for (int b = 0; b < 2; b++) {
		uint32_t bit = (cur >> b) & 1U;
		uint32_t prev = (db->debounced >> b) & 1U;
		if (bit != prev) {
			if (++db->cnt[b] >= DEBOUNCE_N) {
				db->debounced ^= (1U << b);
				db->cnt[b] = 0;
				if (bit == 1U)
					pressed_edge |= (1U << b);
			}
		} else {
			db->cnt[b] = 0;
		}
	}
	return pressed_edge;
}

static int clamp_int(int v, int lo, int hi)
{
	if (v < lo)
		return lo;
	if (v > hi)
		return hi;
	return v;
}

static bool aabb_overlap(float ax, float ay, float aw, float ah,
			 float bx, float by, float bw, float bh)
{
	return ax < bx + bw && ax + aw > bx &&
	       ay < by + bh && ay + ah > by;
}

static void init_bricks(struct brick *bricks, uint16_t start_y)
{
	static const uint32_t row_colors[BRICK_ROWS] = {
		0xEF4444, /* Rouge */
		0xF59E0B, /* Ambre */
		0x22C55E, /* Vert */
		0x3B82F6, /* Bleu */
		0xA855F7, /* Violet */
	};

	for (int r = 0; r < BRICK_ROWS; r++) {
		for (int c = 0; c < BRICK_COLS; c++) {
			int idx = r * BRICK_COLS + c;
			bricks[idx].x = (uint16_t)(BRICK_START_X + c * (BRICK_W + BRICK_GAP_X));
			bricks[idx].y = (uint16_t)(start_y + r * (BRICK_H + BRICK_GAP_Y));
			bricks[idx].color = row_colors[r];
			bricks[idx].alive = true;
		}
	}
}

static void reset_ball(enum game_mode mode, int serve_dir,
		       float *bx, float *by, float *vx, float *vy)
{
	*bx = (SCREEN_W - BALL_SIZE) / 2.0f;
	if (mode == MODE_COOP) {
		*by = 480.0f;
		*vx = 2.5f;
		*vy = -BALL_SPEED_Y;
	} else {
		*by = (SCREEN_H - BALL_SIZE) / 2.0f;
		*vx = (serve_dir > 0) ? 2.5f : -2.5f;
		*vy = (serve_dir > 0) ? BALL_SPEED_Y : -BALL_SPEED_Y;
	}
}

int main(int argc, char **argv)
{
	enum game_mode mode = MODE_VS;
	if (argc == 2) {
		if (strcmp(argv[1], "vs") == 0) {
			mode = MODE_VS;
		} else if (strcmp(argv[1], "coop") == 0) {
			mode = MODE_COOP;
		} else {
			fprintf(stderr, "Usage: %s [vs|coop]\n", argv[0]);
			return 1;
		}
	} else if (argc > 2) {
		fprintf(stderr, "Usage: %s [vs|coop]\n", argv[0]);
		return 1;
	}

	signal(SIGINT, handle_sigint);

	int fd_game = open(DEV_GAME, O_RDWR);
	if (fd_game < 0) {
		perror("open " DEV_GAME);
		return 1;
	}
	int fd_enc0 = open(DEV_ENC0, O_RDONLY);
	if (fd_enc0 < 0) {
		perror("open " DEV_ENC0);
		close(fd_game);
		return 1;
	}
	int fd_enc1 = open(DEV_ENC1, O_RDONLY);
	if (fd_enc1 < 0) {
		perror("open " DEV_ENC1);
		close(fd_enc0);
		close(fd_game);
		return 1;
	}

	struct sprite_hw shadow[NUM_SPRITES];
	bool dirty[NUM_SPRITES];
	memset(shadow, 0xFF, sizeof(shadow)); /* force l'initialisation complète */
	memset(dirty, 0, sizeof(dirty));
	for (int i = 0; i < NUM_SPRITES; i++)
		set_sprite(shadow, dirty, i, 0, 0, 0, 0, 0);

	/* Murs gauche / droite */
	set_sprite(shadow, dirty, SP_WALL_L, 0, 0, WALL_W, SCREEN_H, 0x334155);
	set_sprite(shadow, dirty, SP_WALL_R, SCREEN_W - WALL_W, 0, WALL_W, SCREEN_H, 0x334155);

	uint16_t brick_start_y = (mode == MODE_COOP) ? BRICK_START_Y_COOP : BRICK_START_Y_VS;
	struct brick bricks[BRICK_COUNT];
	init_bricks(bricks, brick_start_y);

	int p1_x = (mode == MODE_COOP) ? (SCREEN_W / 2 - PADDLE_W) / 2
				       : (SCREEN_W - PADDLE_W) / 2;
	int p2_x = (mode == MODE_COOP) ? SCREEN_W / 2 + (SCREEN_W / 2 - PADDLE_W) / 2
				       : (SCREEN_W - PADDLE_W) / 2;
	int lives1 = MAX_LIVES;
	int lives2 = MAX_LIVES;
	int score1 = 0;
	int score2 = 0;
	int last_hitter = 2;
	int serve_dir = 1;

	float bx = 0.0f, by = 0.0f, vx = 0.0f, vy = 0.0f;
	reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);

	enum game_state state = STATE_WAIT_SERVE;
	struct btn_debounce db = { .debounced = 0, .cnt = {0, 0} };

	/* Vider les deltas initiaux des encodeurs */
	int32_t d0 = 0, d1 = 0;
	(void)read(fd_enc0, &d0, sizeof(d0));
	(void)read(fd_enc1, &d1, sizeof(d1));

	printf("Breakout mode %s demarre. Boutons: lancer/pause/rejouer. Ctrl-C pour quitter.\n",
	       (mode == MODE_COOP) ? "COOP" : "VS");

	uint32_t frame = 0;
	uint32_t prev_frame = 0;

	while (running) {
		if (read(fd_game, &frame, sizeof(frame)) != sizeof(frame)) {
			if (errno == EINTR)
				continue;
			perror("read /dev/game");
			break;
		}
		if (prev_frame != 0 && frame > prev_frame + 1)
			fprintf(stderr, "[WARN] %u frame(s) manquee(s)\n", frame - prev_frame - 1);
		prev_frame = frame;

		if (read(fd_enc0, &d0, sizeof(d0)) != sizeof(d0))
			d0 = 0;
		if (read(fd_enc1, &d1, sizeof(d1)) != sizeof(d1))
			d1 = 0;

		uint32_t raw_btns = 0;
		if (pread(fd_game, &raw_btns, sizeof(raw_btns), REG_BUTTONS) != sizeof(raw_btns))
			raw_btns = 0x3U;
		uint32_t btn_edge = update_buttons(&db, raw_btns);

		/* Gestion des transitions d'état via LEFT_PB / RIGHT_PB */
		if (btn_edge != 0) {
			if (state == STATE_WAIT_SERVE) {
				reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);
				state = STATE_PLAYING;
			} else if (state == STATE_PLAYING) {
				state = STATE_PAUSED;
			} else if (state == STATE_PAUSED) {
				state = STATE_PLAYING;
			} else if (state == STATE_GAME_OVER) {
				init_bricks(bricks, brick_start_y);
				lives1 = MAX_LIVES;
				lives2 = MAX_LIVES;
				score1 = 0;
				score2 = 0;
				reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);
				state = STATE_WAIT_SERVE;
			}
		}

		/* Déplacement des raquettes (autorisé hors pause et game over) */
		if (state == STATE_PLAYING || state == STATE_WAIT_SERVE) {
			p1_x = clamp_int(p1_x + (int)d0 * PADDLE_SPEED,
					 WALL_W, SCREEN_W - WALL_W - PADDLE_W);
			p2_x = clamp_int(p2_x + (int)d1 * PADDLE_SPEED,
					 WALL_W, SCREEN_W - WALL_W - PADDLE_W);
		}

		/* Physique de la balle */
		if (state == STATE_PLAYING) {
			bx += vx;
			by += vy;

			/* Murs gauche / droite */
			if (bx <= (float)WALL_W) {
				bx = (float)WALL_W;
				vx = fabsf(vx);
			} else if (bx + BALL_SIZE >= (float)(SCREEN_W - WALL_W)) {
				bx = (float)(SCREEN_W - WALL_W - BALL_SIZE);
				vx = -fabsf(vx);
			}

			/* Raquette 1 (haut en VS, bas-gauche en COOP) */
			uint16_t p1_y = (mode == MODE_COOP) ? PADDLE_BOT_Y : PADDLE_TOP_Y;
			if (mode == MODE_COOP) {
				if (by <= (float)(COOP_WALL_TOP_Y + COOP_WALL_TOP_H)) {
					by = (float)(COOP_WALL_TOP_Y + COOP_WALL_TOP_H);
					vy = fabsf(vy);
				}
				if (vy > 0.0f &&
				    aabb_overlap(bx, by, BALL_SIZE, BALL_SIZE,
						 (float)p1_x, (float)p1_y, PADDLE_W, PADDLE_H)) {
					float center = (float)p1_x + PADDLE_W * 0.5f;
					float hit = ((bx + BALL_SIZE * 0.5f) - center) / (PADDLE_W * 0.5f);
					by = (float)(p1_y - BALL_SIZE);
					vy = -fabsf(vy);
					vx = hit * BALL_MAX_VX;
					last_hitter = 1;
				}
			} else {
				if (vy < 0.0f &&
				    aabb_overlap(bx, by, BALL_SIZE, BALL_SIZE,
						 (float)p1_x, (float)p1_y, PADDLE_W, PADDLE_H)) {
					float center = (float)p1_x + PADDLE_W * 0.5f;
					float hit = ((bx + BALL_SIZE * 0.5f) - center) / (PADDLE_W * 0.5f);
					by = (float)(p1_y + PADDLE_H);
					vy = fabsf(vy);
					vx = hit * BALL_MAX_VX;
					last_hitter = 1;
				}
			}

			/* Raquette 2 (bas) */
			if (vy > 0.0f &&
			    aabb_overlap(bx, by, BALL_SIZE, BALL_SIZE,
					 (float)p2_x, (float)PADDLE_BOT_Y, PADDLE_W, PADDLE_H)) {
				float center = (float)p2_x + PADDLE_W * 0.5f;
				float hit = ((bx + BALL_SIZE * 0.5f) - center) / (PADDLE_W * 0.5f);
				by = (float)(PADDLE_BOT_Y - BALL_SIZE);
				vy = -fabsf(vy);
				vx = hit * BALL_MAX_VX;
				last_hitter = 2;
			}

			/* Collisions briques */
			int alive_count = 0;
			bool hit_brick = false;
			for (int i = 0; i < BRICK_COUNT; i++) {
				if (!bricks[i].alive)
					continue;
				alive_count++;
				if (hit_brick)
					continue;
				if (aabb_overlap(bx, by, BALL_SIZE, BALL_SIZE,
						 (float)bricks[i].x, (float)bricks[i].y,
						 BRICK_W, BRICK_H)) {
					float overlap_l = (bx + BALL_SIZE) - bricks[i].x;
					float overlap_r = (bricks[i].x + BRICK_W) - bx;
					float overlap_t = (by + BALL_SIZE) - bricks[i].y;
					float overlap_b = (bricks[i].y + BRICK_H) - by;
					float min_x = (overlap_l < overlap_r) ? overlap_l : overlap_r;
					float min_y = (overlap_t < overlap_b) ? overlap_t : overlap_b;

					if (min_x < min_y)
						vx = -vx;
					else
						vy = -vy;

					bricks[i].alive = false;
					alive_count--;
					hit_brick = true;
					if (mode == MODE_COOP || last_hitter == 1)
						score1++;
					else
						score2++;
				}
			}
			if (alive_count == 0)
				init_bricks(bricks, brick_start_y);

			/* Sorties haut / bas (perte de vie) */
			if (mode == MODE_VS && by + BALL_SIZE < 0.0f) {
				lives1--;
				score2 += 5;
				serve_dir = -1;
				reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);
				state = (lives1 <= 0) ? STATE_GAME_OVER : STATE_WAIT_SERVE;
				printf("Point Joueur 2 ! Vies: P1=%d P2=%d | Scores: P1=%d P2=%d\n",
				       lives1, lives2, score1, score2);
			} else if (by >= (float)SCREEN_H) {
				if (mode == MODE_COOP) {
					lives1--;
					reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);
					state = (lives1 <= 0) ? STATE_GAME_OVER : STATE_WAIT_SERVE;
					printf("Balle perdue ! Vies=%d | Score=%d\n",
					       lives1, score1);
				} else {
					lives2--;
					score1 += 5;
					serve_dir = 1;
					reset_ball(mode, serve_dir, &bx, &by, &vx, &vy);
					state = (lives2 <= 0) ? STATE_GAME_OVER : STATE_WAIT_SERVE;
					printf("Point Joueur 1 ! Vies: P1=%d P2=%d | Scores: P1=%d P2=%d\n",
					       lives1, lives2, score1, score2);
				}
			}
		}

		/* Mise à jour des sprites */
		set_sprite(shadow, dirty, SP_BALL,
			   (uint16_t)clamp_int((int)bx, 0, SCREEN_W - BALL_SIZE),
			   (uint16_t)clamp_int((int)by, 0, SCREEN_H - BALL_SIZE),
			   BALL_SIZE, BALL_SIZE, 0xFFFFFF);
		set_sprite(shadow, dirty, SP_PADDLE_TOP,
			   (uint16_t)p1_x, (mode == MODE_COOP) ? PADDLE_BOT_Y : PADDLE_TOP_Y,
			   PADDLE_W, PADDLE_H, 0x00E5FF);
		set_sprite(shadow, dirty, SP_PADDLE_BOT,
			   (uint16_t)p2_x, PADDLE_BOT_Y, PADDLE_W, PADDLE_H, 0xFF9100);

		/* Indicateur de pause au centre */
		if (state == STATE_PAUSED) {
			set_sprite(shadow, dirty, SP_PAUSE_L, 616, 336, 16, 48, 0xFACC15);
			set_sprite(shadow, dirty, SP_PAUSE_R, 648, 336, 16, 48, 0xFACC15);
		} else {
			set_sprite(shadow, dirty, SP_PAUSE_L, 0, 0, 0, 0, 0);
			set_sprite(shadow, dirty, SP_PAUSE_R, 0, 0, 0, 0, 0);
		}

		/* Vies en bordure gauche */
		for (int i = 0; i < MAX_LIVES; i++) {
			uint16_t lx = (uint16_t)(20 + i * 22);
			set_sprite(shadow, dirty, SP_LIVES_P1 + i,
				   lx, 14, (i < lives1) ? 14 : 0, 14, 0x00E5FF);
			set_sprite(shadow, dirty, SP_LIVES_P2 + i,
				   lx, SCREEN_H - 28,
				   (mode == MODE_VS && i < lives2) ? 14 : 0, 14, 0xFF9100);
		}

		/* Barres de score en bordure droite (+ mur supérieur en mode COOP) */
		uint16_t s1_w = (uint16_t)clamp_int(score1 * 6, 0, 240);
		uint16_t s2_w = (uint16_t)clamp_int(score2 * 6, 0, 240);
		set_sprite(shadow, dirty, SP_SCORE_P1,
			   (uint16_t)(SCREEN_W - 20 - s1_w), 18, s1_w, 6, 0xFACC15);
		if (mode == MODE_COOP)
			set_sprite(shadow, dirty, SP_SCORE_P2,
				   0, COOP_WALL_TOP_Y, SCREEN_W, COOP_WALL_TOP_H, 0x334155);
		else
			set_sprite(shadow, dirty, SP_SCORE_P2,
				   (uint16_t)(SCREEN_W - 20 - s2_w), SCREEN_H - 24, s2_w, 6, 0xFACC15);

		/* Briques */
		for (int i = 0; i < BRICK_COUNT; i++) {
			if (bricks[i].alive)
				set_sprite(shadow, dirty, SP_BRICKS + i,
					   bricks[i].x, bricks[i].y,
					   BRICK_W, BRICK_H, bricks[i].color);
			else
				set_sprite(shadow, dirty, SP_BRICKS + i, 0, 0, 0, 0, 0);
		}

		/* LEDs TELECRAN : en VS (LED0..4=P1, LED5..9=P2), en COOP (2 LEDs/vie partagée) */
		uint32_t leds;
		if (mode == MODE_COOP)
			leds = (1U << (clamp_int(lives1, 0, MAX_LIVES) * 2)) - 1U;
		else
			leds = ((1U << clamp_int(lives1, 0, MAX_LIVES)) - 1U) |
			       (((1U << clamp_int(lives2, 0, MAX_LIVES)) - 1U) << 5);
		if (state == STATE_PAUSED && ((frame / 20) & 1U))
			leds = 0;

		if (flush_sprites(fd_game, shadow, dirty, leds) < 0) {
			perror("flush_sprites");
			break;
		}
	}

	/* Extinction propre à la sortie */
	for (int i = 0; i < NUM_SPRITES; i++)
		set_sprite(shadow, dirty, i, 0, 0, 0, 0, 0);
	(void)flush_sprites(fd_game, shadow, dirty, 0);

	close(fd_enc1);
	close(fd_enc0);
	close(fd_game);
	return 0;
}
