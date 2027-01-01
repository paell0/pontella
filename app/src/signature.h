/* Verifies that a package was built by Pontella's author. Plain C without Qt: also used by pontella-update, which runs as root.
   Signs a text containing the version, system and package hash: none of the three can be altered on its own. */
#pragma once
#include <openssl/evp.h>
#include <stdio.h>
#include <string.h>

/* Public key (Ed25519). The private key is not in the repo: see installers/sign.sh */
#ifndef PONTELLA_PUBLIC_KEY
#ifdef PONTELLA_CLAVE
#define PONTELLA_PUBLIC_KEY PONTELLA_CLAVE
#else
#define PONTELLA_PUBLIC_KEY "41327cec2c6df360b0f4a56c3144cdd46c02dfd86cfee9f5139f089cb6a4c0d7"
#endif
#endif
enum { PontellaSigBytes = 64, PontellaHashHex = 64 };

/* Exactly n lowercase hex bytes */
static inline int pontella_hex(const char *s, unsigned char *d, size_t n)
{
    if (strlen(s) != n * 2 || strspn(s, "0123456789abcdef") != n * 2) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned v;
        if (sscanf(s + i * 2, "%2x", &v) != 1) return 0;
        d[i] = (unsigned char)v;
    }
    return 1;
}

/* Three numbers and nothing else: a.b.c. Returns -1 otherwise */
static inline long long pontella_version(const char *s)
{
    unsigned a, b, c;
    char other[32];
    if (strlen(s) > 14 || sscanf(s, "%4u.%4u.%4u", &a, &b, &c) != 3) return -1;
    snprintf(other, sizeof other, "%u.%u.%u", a, b, c);
    return strcmp(s, other) ? -1 : a * 100000000LL + b * 10000LL + c;
}

static inline int pontella_verify_signature(const char *version, const char *system, const char *digest, const char *sig)
{
    unsigned char key[32], f[PontellaSigBytes], dummy[PontellaHashHex / 2];
    char text[256];
    if (pontella_version(version) < 0 || !*system || strlen(system) > 32 || strspn(system, "abcdefghijklmnopqrstuvwxyz0123456789.") != strlen(system)
        || !pontella_hex(digest, dummy, sizeof dummy) || !pontella_hex(sig, f, sizeof f) || !pontella_hex(PONTELLA_PUBLIC_KEY, key, sizeof key)) return 0;
    const int n = snprintf(text, sizeof text, "pontella-actualizacion\n%s\n%s\n%s\n", version, system, digest);
    EVP_PKEY *k = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, key, sizeof key);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    const int ok = k && c && EVP_DigestVerifyInit(c, NULL, NULL, NULL, k) == 1 && EVP_DigestVerify(c, f, sizeof f, (const unsigned char *)text, (size_t)n) == 1;
    EVP_MD_CTX_free(c);
    EVP_PKEY_free(k);
    return ok;
}
