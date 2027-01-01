/* tex_hd.h -- finer pictures for the game's textures (tex_hd.c) */
#ifndef TEX_HD_H
#define TEX_HD_H
#include <stdint.h>
/* What an emulator's texture packs call a texture by: a sum of its texels as they lie in the N64's memory (width x height of them, `stride` bytes from row
 * to row), and for one of colour numbers (*pal) one of the palette as far as it uses it. `four`: a palette of 16. */
uint32_t tex_crc(const uint8_t *s, int siz, int w, int h, int stride, int turned);
uint32_t tex_crc_palette(const uint8_t *s, int siz, int w, int h, int stride, const uint8_t *tlut);

/* ---- the finer pictures themselves: ge007hd.dat, if it is there. A picture is read by a thread of its own, and is there some pictures later. */
enum { HD_ETC1, HD_4444, HD_5551, HD_LA88, HD_ROW8 };
typedef struct HdGot { int32_t tex; uint32_t serial; uint16_t w, h; uint8_t kind, levels; uint32_t bytes; void *data; } HdGot;
int hd_open(const char *file);                          /* how many there are */
int hd_find(uint32_t crc, int fmt, int siz);            /* its number, or -1 */
void hd_want(int number, int32_t tex, uint32_t serial); /* tex, serial: who it is for */
int hd_got(HdGot *g);                                   /* one that has come (its data is the caller's) */
/* the gun barrel's picture: 440 x 299 greys, which the pack has line by line; HD_BARREL_W x HD_BARREL_H once all of it is there */
#define HD_BARREL_W 1024
#define HD_BARREL_H 598
const uint8_t *hd_barrel(const uint8_t *grey);
#endif
