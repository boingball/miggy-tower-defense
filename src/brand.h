/* The boingball.uk screen, up while the first world is made (made by
 * tools/mkbrand.py): its colours, the backdrop's colour on each line and
 * the art's rows as runs: length - 1 << 5 | pen, or 0 and the length for
 * the backdrop. */
#ifndef BRAND_H
#define BRAND_H
#include <stdint.h>
#define BRAND_PENS 26
#define BRAND_LINES 200
extern const uint32_t brand_palette[BRAND_PENS], brand_sky[BRAND_LINES];
extern const uint8_t brand_runs[];
#endif
