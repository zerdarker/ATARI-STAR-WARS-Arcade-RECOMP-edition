/* vr_sound.h - binaural sound for the headset */
#ifndef SW_VR_SOUND_H
#define SW_VR_SOUND_H
#ifdef __cplusplus
extern "C" {
#endif
#define VR_SOURCES 11                   /* the effects' two POKEYs, channel by channel, the music's two, the speech */
enum { VR_SOUND_SPACE, VR_SOUND_CABINET };
void vr_sound_init(int rate, int room);
void vr_sound_hall(const short *lr, int frames, float gain);          /* after init: what is heard around the cabinet, looped; left right at half the rate, kept by the caller */
void vr_sound_head(const float q[4], const float p[3]);              /* the head in the seat's axes: turn (x y z w), metres (right, up, back) */
void vr_sound_place(int src, const float at[3]);                     /* metres right, up, ahead of the seated head; NULL: at its usual place. VR_SOUND_SPACE only */
void vr_sound(const float *const src[VR_SOURCES], int n, float *out);     /* out: left, right, ... */
#ifdef __cplusplus
}
#endif
#endif
