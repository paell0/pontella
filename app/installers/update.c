// pontella-update <version> <system> <signature> <package>: installs a new version. Called by Pontella via pkexec, so it runs as
// root and does not trust the caller: copies the package where no one else can touch it, and installs it only if signed and newer than this one.
#include "../src/signature.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char dir[] = "/var/tmp/pontella-XXXXXX", path[64];

static int done(const char *reason)
{
    if (*path) unlink(path);
    rmdir(dir);
    if (reason) fprintf(stderr, "Pontella: %s\n", reason);
    return reason ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc != 5 || geteuid()) { fprintf(stderr, "Usage, as root: pontella-update <version> <system> <signature> <package>\n"); return 2; }
    const char *version = argv[1], *system = argv[2];
    if (pontella_version(version) <= pontella_version(PONTELLA_VERSION)) { fprintf(stderr, "Pontella: not a newer version.\n"); return 1; }
    const int arch = !strcmp(system, "arch");
    if (!arch && strncmp(system, "ubuntu", 6)) { fprintf(stderr, "Pontella: unknown system.\n"); return 1; }
    umask(077);
    if (chdir("/") || !mkdtemp(dir)) { perror("Pontella"); return 1; }
    snprintf(path, sizeof path, "%s/pontella%s", dir, arch ? ".pkg.tar.zst" : ".deb");

    const int src = open(argv[4], O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), dst = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    struct stat s;
    if (src < 0 || dst < 0 || fstat(src, &s) || !S_ISREG(s.st_mode)) return done("cannot read package.");
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    if (!c || EVP_DigestInit_ex(c, EVP_sha256(), NULL) != 1) return done("OpenSSL failed.");
    static char b[1 << 16];
    long long total = 0;
    ssize_t m;
    while ((m = read(src, b, sizeof b)) > 0) {
        if ((total += m) > 500LL << 20) return done("package is too large.");
        for (ssize_t i = 0, k; i < m; i += k) if ((k = write(dst, b + i, (size_t)(m - i))) <= 0) return done("cannot write to /var/tmp.");
        EVP_DigestUpdate(c, b, (size_t)m);
    }
    unsigned char h[32];
    char digest[PontellaHashHex + 1];
    if (m < 0 || EVP_DigestFinal_ex(c, h, NULL) != 1 || close(dst)) return done("could not copy package.");
    EVP_MD_CTX_free(c);
    for (int i = 0; i < 32; ++i) snprintf(digest + i * 2, 3, "%02x", h[i]);
    if (!pontella_verify_signature(version, system, digest, argv[3])) return done("invalid signature: refusing to install.");

    // apt reads packages as a different user
    if (!arch) { chmod(dir, 0755); chmod(path, 0644); }
    const pid_t p = fork();
    if (!p) {
        clearenv();
        setenv("PATH", "/usr/sbin:/usr/bin:/sbin:/bin", 1);
        setenv("LC_ALL", "C.UTF-8", 1);
        setenv("DEBIAN_FRONTEND", "noninteractive", 1);
        if (arch) execl("/usr/bin/pacman", "pacman", "-U", "--noconfirm", path, (char *)NULL);
        else execl("/usr/bin/apt-get", "apt-get", "install", "-y", path, (char *)NULL);
        _exit(127);
    }
    int r = 1;
    while (p > 0 && waitpid(p, &r, 0) < 0 && errno == EINTR) {}
    return done(p > 0 && WIFEXITED(r) && !WEXITSTATUS(r) ? NULL : "package manager failed to install it.");
}
