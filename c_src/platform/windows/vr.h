/* vr.h - native VR output (OpenXR): the picture's strokes at their own distance, one view per eye. */
#ifndef SW_VR_H
#define SW_VR_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { float x0, y0, x1, y1, w0, w1; uint32_t rgb; } vr_stroke;   /* tube units, 3072 / distance, colour already dimmed */

int  vr_wanted(void);                       /* RELIEF_VR is set: draw for the headset */
int  vr_headset(void);                      /* 1 = a headset answers now; nothing is kept open */
int  vr_init(void *hdc, void *hglrc);       /* 1 = the headset is there */
void vr_shutdown(void);
void vr_begin(void);
void vr_add(const vr_stroke *s);
void vr_yoke(float right, float up);         /* the cabinet's yoke, -1..1 each way */
int  vr_frame(int win_w, int win_h, float glow);    /* waits for the headset's next refresh; 0 = nothing shown in it yet */
void vr_test_picture(unsigned fbo, int w, int h, float glow);     /* both eyes side by side, head still */
typedef struct { int fire_r, fire_l, thumb, cable, coin, leave; } vr_buttons;     /* thumb: A or B; cable: X; leave: Y, back to the menu */
/* the controllers. 3 = a hand points (x, y: where on the picture, 0..250 from the left, 0..280 from the top), 2 = a stick
 * steers (-1..1, right and up), 1 = buttons only, 0 = not in use. The right hand aims from the start; a side button gives
 * the aim to its hand; pressed again, where it points becomes the middle; let_go: 1 = the mouse has moved,
 * 2 = a pad's stick: it steers until the next button here */
int  vr_input(int let_go, float *x, float *y, vr_buttons *b);
#ifdef __cplusplus
}
#endif
#endif
