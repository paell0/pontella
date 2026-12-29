// pontella-dosctrl: writes a line whenever both Ctrl keys are pressed together. With "actividad", whenever a local mouse,
// trackpad or keyboard is used: at most four times per second so typing cannot be traced.
// Runs under the "input" group to read them, so it reports nothing else: not even which keys. Exits when stdin closes.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#define MAX 64
static struct pollfd f[MAX];
static int n = 2, leftCtrl[MAX], rightCtrl[MAX], activity;
static long since, accum, last = -1000;
static int hasBit(const unsigned char *bits, int code) { return bits[code / 8] >> (code % 8) & 1; }
static long nowMs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}
// Is someone actually using it? Bumping the desk moves the mouse, but only a little
static int isActive(const struct input_event *e, long t)
{
    if (e->type == EV_KEY) return e->value;
    if (e->type == EV_ABS) return e->code == ABS_X || e->code == ABS_Y || e->code == ABS_MT_POSITION_X || e->code == ABS_MT_POSITION_Y;
    if (e->type != EV_REL) return 0;
    if (e->code != REL_X && e->code != REL_Y) return 1;
    if (t - since > 400) { since = t; accum = 0; }
    accum += labs((long)e->value);
    return accum >= 12;
}
static void openDevice(const char *name)
{
    char path[300];
    unsigned char bits[KEY_MAX / 8 + 1] = {0};
    if (strncmp(name, "event", 5) || n >= MAX) return;
    snprintf(path, sizeof path, "/dev/input/%s", name);
    const int d = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (d < 0) return;
    char phys[64] = {0};
    if (ioctl(d, EVIOCGPHYS(sizeof phys), phys) > 0 && !strcmp(phys, "pontella/remote")) { close(d); return; }
    if (ioctl(d, EVIOCGBIT(EV_KEY, sizeof bits), bits) < 0 || !(hasBit(bits, KEY_LEFTCTRL) || (activity && (hasBit(bits, BTN_LEFT) || hasBit(bits, BTN_TOUCH))))) { close(d); return; }
    f[n] = (struct pollfd){d, POLLIN, 0};
    leftCtrl[n] = rightCtrl[n] = 0;
    ++n;
}
int main(int argc, char **argv)
{
    activity = argc > 1 && !strcmp(argv[1], "actividad");
    f[0] = (struct pollfd){0, POLLIN, 0};
    f[1] = (struct pollfd){inotify_init1(IN_NONBLOCK | IN_CLOEXEC), POLLIN, 0};
    inotify_add_watch(f[1].fd, "/dev/input", IN_ATTRIB); // a new keyboard: once udev has set its permissions
    DIR *d = opendir("/dev/input");
    for (struct dirent *e; d && (e = readdir(d));) openDevice(e->d_name);
    if (d) closedir(d);
    for (;;) {
        if (poll(f, (nfds_t)n, -1) < 0) { if (errno == EINTR) continue; return 1; }
        char b[4096] __attribute__((aligned(8)));
        if (f[0].revents && read(0, b, sizeof b) <= 0) return 0;
        for (int i = n - 1; i > 1; --i) {
            if (!f[i].revents) continue;
            const ssize_t m = read(f[i].fd, b, sizeof b);
            if (m <= 0) {
                if (m < 0 && errno == EAGAIN) continue;
                close(f[i].fd);
                --n;
                f[i] = f[n]; leftCtrl[i] = leftCtrl[n]; rightCtrl[i] = rightCtrl[n];
                continue;
            }
            for (const struct input_event *e = (void *)b; (char *)(e + 1) <= b + m; ++e) {
                if (activity) {
                    const long t = nowMs();
                    if (!isActive(e, t) || t - last < 250) continue;
                    last = t;
                    if (write(1, "\n", 1) != 1) return 0;
                    continue;
                }
                if (e->type != EV_KEY || e->value == 2) continue;
                if (e->code == KEY_LEFTCTRL) leftCtrl[i] = e->value; else if (e->code == KEY_RIGHTCTRL) rightCtrl[i] = e->value; else continue;
                if (e->value && leftCtrl[i] && rightCtrl[i] && write(1, "\n", 1) != 1) return 0;
            }
        }
        if (f[1].revents) {
            const ssize_t m = read(f[1].fd, b, sizeof b);
            for (ssize_t i = 0; i < m;) {
                const struct inotify_event *e = (void *)(b + i);
                i += (ssize_t)sizeof *e + e->len;
                if (!e->len) continue;
                // If already open it would open twice: compare device IDs
                char path[300], link[300], fdPath[64];
                int exists = 0;
                snprintf(path, sizeof path, "/dev/input/%s", e->name);
                for (int j = 2; j < n && !exists; ++j) {
                    snprintf(fdPath, sizeof fdPath, "/proc/self/fd/%d", f[j].fd);
                    const ssize_t k = readlink(fdPath, link, sizeof link - 1);
                    if (k > 0) { link[k] = 0; exists = !strcmp(link, path); }
                }
                if (!exists) openDevice(e->name);
            }
        }
    }
}
