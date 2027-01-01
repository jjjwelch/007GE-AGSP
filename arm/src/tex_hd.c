/* tex_hd.c -- finer pictures for the game's textures: ge007hd.dat (tools/arm/hdpack.py makes it from a texture pack for emulators). */
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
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
static Entry *sE;
static int sN, sFd = -1;

#define RING 1024
static struct { int number; int32_t tex; uint32_t serial; } sAsk[RING];
static HdGot sGot[RING];
static unsigned sAskPut, sAskTook, sGotPut, sGotTook;
static uint8_t *sGrey, *sFine;          /* the barrel's: as the game has it, and finer */
static int sBarrelDone;
static pthread_mutex_t sMu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t sCv = PTHREAD_COND_INITIALIZER;

static int read_all(void *to, uint32_t n, uint32_t at)
{
    uint8_t *p = to;

    while (n > 0)
    {
        const ssize_t r = pread(sFd, p, n, at);

        if (r <= 0) return 0;
        p += r; at += (uint32_t)r; n -= (uint32_t)r;
    }
    return 1;
}

/* four of the pack's rows for one of the game's: two are made of them */
static void barrel_read(const uint8_t *grey)
{
    uint8_t *fine = malloc(HD_BARREL_W * HD_BARREL_H), rows[4][HD_BARREL_W];
    int y, x;

    if (fine == NULL) return;
    for (y = 0; y < HD_BARREL_H / 2; y++)
    {
        const int n = hd_find(tex_crc(grey + y * 440, 1, 440, 1, 440, 0), 4, 1);
        uint8_t *o = fine + y * 2 * HD_BARREL_W;

        if (n < 0 || sE[n].kind != HD_ROW8 || sE[n].w != HD_BARREL_W || sE[n].bytes != sizeof(rows) || !read_all(rows, sizeof(rows), sE[n].at)) { free(fine); return; }
        for (x = 0; x < HD_BARREL_W; x++) { o[x] = (uint8_t)((rows[0][x] + rows[1][x] + 1) >> 1); o[x + HD_BARREL_W] = (uint8_t)((rows[2][x] + rows[3][x] + 1) >> 1); }
    }
    __atomic_store_n(&sFine, fine, __ATOMIC_RELEASE);
}

static void *reader(void *none)
{
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);            /* the game comes first */
    pthread_mutex_lock(&sMu);
    for (;;)
    {
        HdGot g;
        const Entry *e;

        while (sAskTook == sAskPut && !(sGrey && !sBarrelDone)) pthread_cond_wait(&sCv, &sMu);
        if (sGrey && !sBarrelDone)
        {
            sBarrelDone = 1;
            pthread_mutex_unlock(&sMu);
            barrel_read(sGrey);
            pthread_mutex_lock(&sMu);
            continue;
        }
        e = &sE[sAsk[sAskTook % RING].number];
        g.tex = sAsk[sAskTook % RING].tex;
        g.serial = sAsk[sAskTook % RING].serial;
        sAskTook++;
        pthread_mutex_unlock(&sMu);
        while (__atomic_load_n(&sGotPut, __ATOMIC_ACQUIRE) - __atomic_load_n(&sGotTook, __ATOMIC_ACQUIRE) >= 24) usleep(8000);      /* not all at once in the memory */
        g.w = e->w; g.h = e->h; g.kind = e->kind; g.levels = e->levels; g.bytes = e->bytes;
        g.data = malloc(e->bytes);
        if (g.data && !read_all(g.data, e->bytes, e->at)) { free(g.data); g.data = NULL; }
        if (g.data)
        {
            sGot[sGotPut % RING] = g;
            __atomic_store_n(&sGotPut, sGotPut + 1, __ATOMIC_RELEASE);
        }
        pthread_mutex_lock(&sMu);
    }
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
    uint32_t head[4];
    struct stat st;
    pthread_attr_t a;
    pthread_t t;
    int i;

    if ((sFd = open(file, O_RDONLY | O_CLOEXEC)) < 0) return 0;
    if (fstat(sFd, &st) != 0 || !read_all(head, sizeof(head), 0) || memcmp(head, "GEHD", 4) != 0 || head[1] != 1 || head[2] > 20000) { arm_log("hd: %s is not for this version\n", file); return 0; }
    sE = malloc(head[2] * sizeof(Entry));
    if (sE == NULL || !read_all(sE, head[2] * sizeof(Entry), sizeof(head))) return 0;
    for (i = 0; i < (int)head[2]; i++)
    {
        const Entry *e = &sE[i];

        if (e->kind > HD_ROW8 || e->levels < 1 || e->levels > 11 || e->w > 2048 || e->h > 2048 || (uint64_t)e->at + e->bytes > (uint64_t)st.st_size ||
            (e->kind != HD_ROW8 && e->bytes != must_have(e))) { arm_log("hd: %s is damaged\n", file); return 0; }
    }
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 64 * 1024);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &a, reader, NULL) == 0) { sN = (int)head[2]; pthread_setname_np(t, "hd"); }
    pthread_attr_destroy(&a);
    return sN;
}

int hd_find(uint32_t crc, int fmt, int siz)
{
    int a = 0, b = sN;

    while (a < b)
    {
        const int m = (a + b) / 2;
        const Entry *e = &sE[m];

        if (e->crc == crc && e->fmt == fmt && e->siz == siz) return m;
        if (e->crc < crc || (e->crc == crc && (e->fmt < fmt || (e->fmt == fmt && e->siz < siz)))) a = m + 1;
        else b = m;
    }
    return -1;
}

void hd_want(int number, int32_t tex, uint32_t serial)
{
    pthread_mutex_lock(&sMu);
    if (sAskPut - sAskTook < RING)
    {
        sAsk[sAskPut % RING].number = number;
        sAsk[sAskPut % RING].tex = tex;
        sAsk[sAskPut % RING].serial = serial;
        sAskPut++;
        pthread_cond_signal(&sCv);
    }
    pthread_mutex_unlock(&sMu);
}

int hd_got(HdGot *g)
{
    if (__atomic_load_n(&sGotPut, __ATOMIC_ACQUIRE) == sGotTook) return 0;
    *g = sGot[sGotTook % RING];
    __atomic_store_n(&sGotTook, sGotTook + 1, __ATOMIC_RELEASE);
    return 1;
}

const uint8_t *hd_barrel(const uint8_t *grey)
{
    if (sN == 0) return NULL;
    if (sGrey == NULL)
    {
        uint8_t *own = malloc(440 * 299);

        if (own == NULL) return NULL;
        memcpy(own, grey, 440 * 299);
        pthread_mutex_lock(&sMu);
        sGrey = own;
        pthread_cond_signal(&sCv);
        pthread_mutex_unlock(&sMu);
    }
    return __atomic_load_n(&sFine, __ATOMIC_ACQUIRE);
}
