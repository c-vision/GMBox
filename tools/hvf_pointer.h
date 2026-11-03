/* Pointer coordinates are normalized HID absolute axes, independent of Retina
 * backing pixels and guest resolution. AppKit points have a bottom-left origin. */
#ifndef GMBOX_HVF_POINTER_H
#define GMBOX_HVF_POINTER_H
#include <stdint.h>
#define HVF_POINTER_REPORT_SIZE 6
static inline int hvf_pointer_capture(int inside,int key,int active)
{ return inside && key && active; }
static inline uint16_t hvf_pointer_axis(double p, double extent)
{
    if (!(extent > 1) || !(p > 0)) return 0;
    if (p >= extent - 1) return 32767;
    return (uint16_t)(p * 32767.0 / (extent - 1) + 0.5);
}
static inline void hvf_pointer_map(double x, double y, double width, double height,
                                   uint16_t *out_x, uint16_t *out_y)
{
    *out_x = hvf_pointer_axis(x, width);
    *out_y = hvf_pointer_axis(height - 1 - y, height);
}
static inline void hvf_pointer_report(uint8_t r[8], uint8_t buttons,
                                      uint16_t x, uint16_t y, int wheel)
{
    r[0]=buttons & 7; r[1]=(uint8_t)x; r[2]=(uint8_t)(x>>8);
    r[3]=(uint8_t)y; r[4]=(uint8_t)(y>>8);
    r[5]=(uint8_t)(int8_t)(wheel>127?127:wheel < -127?-127:wheel);
    r[6]=r[7]=0;
}
#endif
