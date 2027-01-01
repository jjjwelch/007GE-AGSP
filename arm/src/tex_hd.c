/* tex_hd.c -- finer pictures for the game's textures: ge007hd.dat (tools/arm/hdpack.py makes it from a texture pack for emulators). */
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "arm.h"
#include "tex_hd.h"

/* The emulators keep the N64's memory as 32-bit words of their own byte order, and read the sum's words from there, aligned or not.
 * `turned`: the game's texture code would have changed the halves of every other row's 64 bits about (of 128 for 32-bit colours), which the N64's texture
 * memory undoes; the ports leave that out, so what lies here is the plain picture, and the sum is of the other. */
static inline uint32_t word_at(const uint8_t *s, uint32_t off, uint32_t turn)
{
    const uint32_t odd = (uintptr_t)s & 3;

    if (((odd + off) & 3) == 0) { uint32_t v; memcpy(&v, s + (off ^ turn), 4); return __builtin_bswap32(v); }
    {
        const uint8_t *const base = s - odd;
        const uint32_t at = odd + off;

        return (uint32_t)base[at ^ 3 ^ turn] | (uint32_t)base[(at + 1) ^ 3 ^ turn] << 8 | (uint32_t)base[(at + 2) ^ 3 ^ turn] << 16 | (uint32_t)base[(at + 3) ^ 3 ^ turn] << 24;
    }
}

uint32_t tex_crc(const uint8_t *s, int siz, int w, int h, int stride, int turned)
{
    const int line = (w << siz) >> 1;
    uint32_t crc = 0, e = 0;
    int x, y;

    for (y = h - 1; y >= 0; y--, s += stride)
    {
        const uint32_t turn = turned && ((h - 1 - y) & 1) ? siz == 3 ? 8 : 4 : 0;

        for (x = line - 4; x >= 0; x -= 4)
        {
            e = word_at(s, (uint32_t)x, turn) ^ (uint32_t)x;
            crc = (crc << 4 | crc >> 28) + e;
        }
        crc += e ^ (uint32_t)y;
    }
    return crc;
}

uint32_t tex_crc_palette(const uint8_t *s, int siz, int w, int h, int stride, const uint8_t *tlut)
{
    const int line = (w << siz) >> 1, all = siz == 0 ? 15 : 255;
    int most = 0, x, y;
    uint32_t crc = 0, e = 0;

    for (y = 0; y < h && most < all; y++, s += stride)
        for (x = 0; x < line; x++)
        {
            if (siz == 0) { if ((s[x] >> 4) > most) most = s[x] >> 4; if ((s[x] & 15) > most) most = s[x] & 15; }
            else if (s[x] > most) most = s[x];
        }
    for (x = (most + 1) * 2 - 4; x >= 0; x -= 4)
    {
        e = word_at(tlut, (uint32_t)x, 0) ^ (uint32_t)x;
        crc = (crc << 4 | crc >> 28) + e;
    }
    return crc + e;     /* (^ 0, the only row) */
}

/* ------------------------------------------------------------------------------------------------ the file */
typedef struct Entry { uint32_t crc; uint8_t fmt, siz, kind, levels; uint16_t w, h; uint32_t at, bytes; } Entry;
static const Entry *sE;
static const uint8_t *sFile;
static size_t sBytes;
static int sN;

static volatile uint32_t sQuiet;        /* until then (ms) the card is the game's */
static volatile int sReading;

static uint32_t now_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)t.tv_sec * 1000u + (uint32_t)(t.tv_nsec / 1000000);
}

static void *read_through(void *none)
{
    volatile uint8_t sum = 0;
    size_t i, k;

    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);            /* the game comes first */
    for (i = 0; i < sBytes; i += 256u << 10)    /* a piece at a time, and only while nobody waits for the card: it does one thing after the other */
    {
        while ((int32_t)(sQuiet - now_ms()) > 0) { const struct timespec t = { 0, 40000000 }; nanosleep(&t, NULL); }
        for (k = i; k < sBytes && k < i + (256u << 10); k += 4096) sum = (uint8_t)(sum + sFile[k]);
    }
    sReading = 0;
    return none;
}

static uint32_t must_have(const Entry *e)
{
    uint32_t n = 0;
    int i, w = e->w, h = e->h;

    for (i = 0; i < e->levels; i++)
    {
        n += e->kind == HD_ETC1 ? (uint32_t)((w + 3) / 4 * ((h + 3) / 4) * 8) : (uint32_t)(w * h * 2);
        w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
    }
    return n;
}

int hd_open(const char *file)
{
    const uint32_t *head;
    struct stat st;
    pthread_attr_t a;
    pthread_t t;
    void *m;
    int i, fd = open(file, O_RDONLY | O_CLOEXEC);

    if (fd < 0) return 0;
    if (fstat(fd, &st) != 0 || st.st_size < 36 || (m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_SHARED, fd, 0)) == MAP_FAILED) { close(fd); return 0; }
    close(fd);
    head = m;
    sFile = m;
    sBytes = (size_t)st.st_size;
    if (memcmp(head, "GEHD", 4) != 0 || head[1] != 1 || head[2] > 20000 || 16 + head[2] * sizeof(Entry) > sBytes) { arm_log("hd: %s is not for this version\n", file); return 0; }
    sE = (const Entry *)(sFile + 16);
    for (i = 0; i < (int)head[2]; i++)
    {
        const Entry *e = &sE[i];

        if (e->kind > HD_ROW8 || e->levels < 1 || e->levels > 11 || e->w > 2048 || e->h > 2048 || (uint64_t)e->at + e->bytes > sBytes ||
            (e->kind != HD_ROW8 && e->bytes != must_have(e))) { arm_log("hd: %s is damaged\n", file); return 0; }
    }
    sN = (int)head[2];
    sQuiet = now_ms() + 4000;           /* (the game's own start) */
    sReading = 1;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 64 * 1024);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &a, read_through, NULL) == 0) pthread_setname_np(t, "hd");
    pthread_attr_destroy(&a);
    return sN;
}

int hd_find(uint32_t crc, int fmt, int siz, HdPic *p)
{
    static const struct { uint32_t format, type; } how[5] = { { 0x8D64, 0 }, { 0x1908, 0x8033 }, { 0x1908, 0x8034 }, { 0x190A, 0x1401 }, { 0, 0 } };
    int a = 0, b = sN;

    while (a < b)
    {
        const int m = (a + b) / 2;
        const Entry *e = &sE[m];

        if (e->crc == crc && e->fmt == fmt && e->siz == siz)
        {
            p->format = how[e->kind].format; p->type = how[e->kind].type;
            p->w = e->w; p->h = e->h; p->kind = e->kind; p->levels = e->levels; p->bytes = e->bytes; p->data = sFile + e->at;
            if (sReading)               /* on its way from the card by the time the chip's side wants it */
            {
                const size_t from = e->at & ~4095u;

                sQuiet = now_ms() + 300;
                madvise((void *)(sFile + from), e->at + e->bytes - from, MADV_WILLNEED);
            }
            return 1;
        }
        if (e->crc < crc || (e->crc == crc && (e->fmt < fmt || (e->fmt == fmt && e->siz < siz)))) a = m + 1;
        else b = m;
    }
    return 0;
}
