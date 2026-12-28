// pontella-actualizar <version> <sistema> <firma> <paquete>: instala una versión nueva. Lo llama Pontella con pkexec, así que corre como
// root y no se fía de quien llama: copia el paquete donde nadie más puede tocarlo, y solo lo instala si va firmado y es más nuevo que este.
#include "../src/firma.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char dir[] = "/var/tmp/pontella-XXXXXX", ruta[64];

static int fin(const char *por)
{
    if (*ruta) unlink(ruta);
    rmdir(dir);
    if (por) fprintf(stderr, "Pontella: %s\n", por);
    return por ? 1 : 0;
}

int main(int n, char **v)
{
    if (n != 5 || geteuid()) { fprintf(stderr, "Uso, como root: pontella-actualizar <version> <sistema> <firma> <paquete>\n"); return 2; }
    const char *version = v[1], *sistema = v[2];
    if (pontella_version(version) <= pontella_version(PONTELLA_VERSION)) { fprintf(stderr, "Pontella: no es una versión más nueva.\n"); return 1; }
    const int arch = !strcmp(sistema, "arch");
    if (!arch && strncmp(sistema, "ubuntu", 6)) { fprintf(stderr, "Pontella: sistema desconocido.\n"); return 1; }
    umask(077);
    if (chdir("/") || !mkdtemp(dir)) { perror("Pontella"); return 1; }
    snprintf(ruta, sizeof ruta, "%s/pontella%s", dir, arch ? ".pkg.tar.zst" : ".deb");

    const int de = open(v[4], O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), a = open(ruta, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    struct stat s;
    if (de < 0 || a < 0 || fstat(de, &s) || !S_ISREG(s.st_mode)) return fin("no se puede leer el paquete.");
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    if (!c || EVP_DigestInit_ex(c, EVP_sha256(), NULL) != 1) return fin("falla OpenSSL.");
    static char b[1 << 16];
    long long total = 0;
    ssize_t m;
    while ((m = read(de, b, sizeof b)) > 0) {
        if ((total += m) > 500LL << 20) return fin("el paquete es demasiado grande.");
        for (ssize_t i = 0, k; i < m; i += k) if ((k = write(a, b + i, (size_t)(m - i))) <= 0) return fin("no se puede escribir en /var/tmp.");
        EVP_DigestUpdate(c, b, (size_t)m);
    }
    unsigned char h[32];
    char suma[PontellaSuma + 1];
    if (m < 0 || EVP_DigestFinal_ex(c, h, NULL) != 1 || close(a)) return fin("no se ha podido copiar el paquete.");
    EVP_MD_CTX_free(c);
    for (int i = 0; i < 32; ++i) snprintf(suma + i * 2, 3, "%02x", h[i]);
    if (!pontella_firma_buena(version, sistema, suma, v[3])) return fin("la firma no es buena: no se instala.");

    // apt lee los paquetes con otro usuario
    if (!arch) { chmod(dir, 0755); chmod(ruta, 0644); }
    const pid_t p = fork();
    if (!p) {
        clearenv();
        setenv("PATH", "/usr/sbin:/usr/bin:/sbin:/bin", 1);
        setenv("LC_ALL", "C.UTF-8", 1);
        setenv("DEBIAN_FRONTEND", "noninteractive", 1);
        if (arch) execl("/usr/bin/pacman", "pacman", "-U", "--noconfirm", ruta, (char *)NULL);
        else execl("/usr/bin/apt-get", "apt-get", "install", "-y", ruta, (char *)NULL);
        _exit(127);
    }
    int r = 1;
    while (p > 0 && waitpid(p, &r, 0) < 0 && errno == EINTR) {}
    return fin(p > 0 && WIFEXITED(r) && !WEXITSTATUS(r) ? NULL : "el gestor de paquetes no ha podido instalarlo.");
}
