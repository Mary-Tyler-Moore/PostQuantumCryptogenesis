#ifndef CRYPTOGENESIS_PLOT_H
#define CRYPTOGENESIS_PLOT_H
#include <stdint.h>
#define PLOT_W 256
#define PLOT_H 128
#define PLOT_TILES 512
#define PLOT_BYTES 16384
#define UPLOAD_TILES 32
/* Screen origin top left; x right, y down. Integer pixels, inclusive clipping.
 * Colors 0..15. Tile order row-major, 8x8, high nibble is left pixel.
 * Coordinates must be in [-2048,2048]. No fixed point, no byte/word casts. */
typedef struct {
    uint8_t pixels[PLOT_BYTES];
    uint8_t dirty[64];
} Plot;
/* The snapshot is word aligned on both host and 68000. Access its representation
 * through uint8_t, which is unsigned char on both supported targets. */
typedef struct {
    uint16_t snapshot[UPLOAD_TILES * 16];
    uint16_t ids[UPLOAD_TILES];
    uint16_t count, scan;
} Upload;
void plot_init(Plot *p);
void plot_clear(Plot *p, uint8_t color);
void plot_invalidate(Plot *p);
void plot_point(Plot *p, int16_t x, int16_t y, uint8_t color);
uint8_t plot_get(const Plot *p, uint16_t x, uint16_t y);
void plot_tile(Plot *p, uint16_t tile, uint8_t color);
void plot_line(Plot *p, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
void plot_axes(Plot *p);
/* Publish a rendered tile. Dirty only when the final bytes differ. */
void plot_copy_tile(Plot *dst,const Plot *src,uint16_t tile);
uint16_t plot_pending(const Plot *p);
/* prepare only when previous batch has completed. Dirty bits are cleared when
 * copied; subsequent writes set them again. snapshot is immutable until complete. */
void upload_init(Upload *q);
void upload_prepare(Upload *q, Plot *p);
void upload_complete(Upload *q);
void upload_retry(Upload *q, Plot *p, uint16_t first);
#endif
