// pontella-camera: re-announces Pontella's virtual camera to PipeWire (removes and re-adds it). Runs under the "video" group,
// the only one allowed to write to its "uevent" (70-pontella-camera.rules). Takes no arguments and does nothing else.
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define V "/sys/devices/virtual/video4linux"
int main(void)
{
    DIR *d = opendir(V);
    for (struct dirent *e; d && (e = readdir(d));) {
        char r[400], n[64] = {0};
        if (strncmp(e->d_name, "video", 5)) continue;
        snprintf(r, sizeof r, V "/%s/name", e->d_name);
        int f = open(r, O_RDONLY | O_CLOEXEC);
        if (f < 0) continue;
        const ssize_t m = read(f, n, sizeof n - 1);
        close(f);
        if (m <= 0 || (!strstr(n, "Pontella") && !strstr(n, "(PC)"))) continue; // "(PC)": the one created by the earlier Puente
        // access() checks the caller's permissions, not the borrowed group's: only allowed for someone who can already use the camera
        snprintf(r, sizeof r, "/dev/%s", e->d_name);
        if (access(r, R_OK | W_OK)) continue;
        snprintf(r, sizeof r, V "/%s/uevent", e->d_name);
        if ((f = open(r, O_WRONLY | O_CLOEXEC)) < 0) return 1;
        const int removed = write(f, "remove", 6) == 6;
        usleep(700000); // PipeWire needs to see it disappear
        return !(removed && write(f, "add", 3) == 3);
    }
    return 1;
}
