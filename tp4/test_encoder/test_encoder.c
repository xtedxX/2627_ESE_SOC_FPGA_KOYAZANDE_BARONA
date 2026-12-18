#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;

static void handle_sigint(int sig)
{
	(void)sig;
	running = 0;
}

int main(void)
{
	int fd0, fd1;
	int32_t d0 = 0, d1 = 0;
	int64_t total0 = 0, total1 = 0;

	signal(SIGINT, handle_sigint);

	fd0 = open("/dev/encoder0", O_RDONLY);
	if (fd0 < 0) {
		fprintf(stderr, "Erreur ouverture /dev/encoder0: %s\n", strerror(errno));
		return 1;
	}

	fd1 = open("/dev/encoder1", O_RDONLY);
	if (fd1 < 0) {
		fprintf(stderr, "Erreur ouverture /dev/encoder1: %s\n", strerror(errno));
		close(fd0);
		return 1;
	}

	printf("Lecture des encodeurs (Ctrl-C pour quitter)...\n");

	while (running) {
		ssize_t r0 = read(fd0, &d0, sizeof(d0));
		ssize_t r1 = read(fd1, &d1, sizeof(d1));

		if (r0 != sizeof(d0) || r1 != sizeof(d1)) {
			fprintf(stderr, "Erreur read(): r0=%zd r1=%zd (%s)\n",
				r0, r1, strerror(errno));
			break;
		}

		if (d0 != 0 || d1 != 0) {
			total0 += d0;
			total1 += d1;
			printf("enc0: delta=%+4d (total=%+6lld) | enc1: delta=%+4d (total=%+6lld)\n",
			       d0, (long long)total0, d1, (long long)total1);
		}

		usleep(20000); /* 50 Hz */
	}

	close(fd0);
	close(fd1);
	return 0;
}
