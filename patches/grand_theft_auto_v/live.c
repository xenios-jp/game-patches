// Grand Theft Auto V (C290B43AEEFA5166): the picture's size changes while the game runs. Method of Midnight Club and GTA IV (the same engine):
// every picture-sized render target is made with the memory of the High size. A change writes the new width and height into each target's object,
// texture header and EDRAM surface; addresses stay, a smaller picture fits.
#define HI_W 1600            // the High size: what every picture-sized target is made with (the Fill Screen patch's size entries)
#define HI_H 896
typedef unsigned int u32; typedef unsigned short u16;
#define A(s) ((u32)(s))
#define W(a) (*(volatile u32*)(a))
#define H(a) (*(volatile u16*)(a))
#define F(a) (*(volatile float*)(a))
#define REQ (A(cave_83cd7804) + 0x7fc)     // the app's size_request
#define WANT (A(cave_83cd7804) + 0x804)    // width, height asked for (the app writes them; 0 with 10 MB of EDRAM)
#define CUR (A(cave_83cd7804) + 0x80c)     // width, height in use, 0 before the first frame
#define COUNT (A(cave_83cd7804) + 0x814)
#define TABLE ((volatile u32*)(A(cave_83cd7804) + 0x8fc))  // object, what part of the picture it is
#define WORLD (A(cave_83cd7804) + 0x818)    // set when the world is drawn (hook_world)
extern char cave_83cd7804[], code_836b1b90[], data_8200917c[], data_8383bbd4[], data_83897228[], data_838975e4[], data_8389e0b0[], data_83954e60[], data_8395503c[], data_839550b8[], data_8395624c[], data_839585d0[], data_83958c54[], data_83958d5c[], data_83b9d298[], data_83bfb148[], data_83bfb3ec[], data_83bfb580[], data_83bfbc5c[], data_83bfbe8c[], data_83bfd6d4[];
#define MAXN 240
#define VTABLE A(data_8200917c)
#define OK(p) ((p) >= 0x40000000u)
#define NONE 7

static u32 half(u32 h) { return (h / 2 + 31) & ~31u; }   // the G-buffer is drawn in two halves
static u32 part(u32 w, u32 h, u32 pw, u32 ph) {  // 0..5: the picture halved as often, 6: half of the G-buffer
  u32 k;
  for (k = 0; k < 6; k++)
    if (w == pw >> k && h == ph >> k) return k;
  return w == pw && h == half(ph) ? 6 : NONE;
}
static u32 size(u32 k, u32 w, u32 h) { return k == 6 ? w << 16 | half(h) : (w >> k) << 16 | h >> k; }
u32 grow(u32 w, u32 h) {  // before the constructor
  u32 k;
  if (W(CUR) && (k = part(w, h, W(CUR), W(CUR + 4))) != NONE) return size(k, HI_W, HI_H);
  return w << 16 | h;
}
static void texture(u32 t, u32 w, u32 h) {
  if (!OK(t)) return;
  W(t + 28) = (W(t + 28) & ~0x7FC00000u) | ((w + 31) >> 5) << 22;
  W(t + 36) = (W(t + 36) & 0xFC000000u) | (h - 1) << 13 | (w - 1);
}
static void surface(u32 s, u32 w, u32 h) {
  if (!OK(s)) return;
  u32 v = W(s + 24), msaa = v >> 16 & 3;
  u32 px = msaa > 1 ? 40 : 80, hz = msaa > 1 ? (w + 15) & ~15u : (w + 31) & ~31u;
  W(s + 24) = ((hz << 2 | msaa) << 16) | (v & 0xC000u) | (w + px - 1) / px * px;
  W(s + 36) = (w - 1) << 18 | (h - 1) << 3 | (W(s + 36) & 7);
  // +44, its bytes of EDRAM, stays that of the High size: the game places the next surface after it.
}
// The lower half of the G-buffer's third color isn't copied out of EDRAM while the sun casts shadows: the game goes on drawing on it as the lower part of
// a whole picture that starts where the fourth color does. So the third, the last of the G-buffer there, has to start right below the fourth's upper half.
#define TILES(w, h) (((w) + 79) / 80 * (((h) + 15) / 16))   // EDRAM tiles of 4 bytes a pixel
#define FOURTH (3 * TILES(HI_W, HI_H / 2))                  // after the depth and two colors
static void third(u32 o, u32 w, u32 h) {
  u32 s;
  if (!OK(o) || W(o) != VTABLE || !OK(s = W(o + 76)) || (W(s + 28) & 0x1FFF) <= FOURTH) return;
  W(s + 28) = (W(s + 28) & ~0x1FFFu) | (FOURTH + TILES(w, half(h)));
}
static void target(u32 o, u32 wh) {
  u32 w = wh >> 16, h = wh & 0xFFFF;
  if (!OK(o) || W(o) != VTABLE) return;
  W(o + 64) = wh;
  texture(W(o + 88), w, h); surface(W(o + 76), w, h);
}
static void fit(u32 o, u32 k, u32 w, u32 h) {
  target(o, size(k, w, h));
  if (k == 6) third(o, w, h);
}
void record(u32 obj, u32 w, u32 h) {  // after the constructor
  u32 k, i, n = W(COUNT), slot = n;
  volatile u32* t = TABLE;
  if (!OK(obj)) return;
  for (i = 0; i < n; i++)
    if (t[2 * i] == obj || !t[2 * i]) { t[2 * i] = 0; slot = i; }   // the same memory, used again
  if ((k = part(w, h, HI_W, HI_H)) == NONE || slot == MAXN) return;
  t[2 * slot] = obj; t[2 * slot + 1] = k;
  if (slot == n) W(COUNT) = n + 1;
  if (W(CUR)) fit(obj, k, W(CUR), W(CUR + 4));
}
static u32 place(u32 x, u32 y, u32 w, u32 l) {  // a pixel's place in a tiled picture w wide of 1 << l bytes a pixel
  u32 m = (x & 7) + ((y & 6) << 2);
  u32 o = (((x >> 5) + (y >> 5) * ((w + 31) >> 5)) << (l + 7)) + ((m << l & ~15u) << 1) + (m << l & 15) + ((y & 8) << (3 + l)) + ((y & 1) << 4);
  return (((o & ~511u) << 3) + ((o & 448) << 2) + (o & 63) + ((y & 16) << 7) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6)) >> l;
}
static void lights(u32 w, u32 h) {  // the light tiles' rectangles: one for each 16x16 pixels, with the place of its pixel in the picture the lights are sorted in
  u32 x, y, p, tw = (w + 15) / 16, th = (h + 15) / 16;
  u32 v = W(A(data_83958d5c));
  if (!OK(v) || !OK(v = W(v + 8))) return;
  for (y = 0; y < th; y++)
    for (x = 0; x < tw; x++, v += 24) {
      p = place(x, y, tw, 3); p = (p & 63) << 16 | p >> 6;
      W(v) = x * 16 << 16 | (h - y * 16);            W(v + 4) = p;
      W(v + 8) = (x * 16 + 16) << 16 | (h - y * 16); W(v + 12) = p;
      W(v + 16) = x * 16 << 16 | ((h - y * 16 - 16) & 0xFFFF); W(v + 20) = p;
    }
}
static void depths(u32 w, u32 h) {  // the small picture the nearest depth is read from, and the places of its pixels
  u32 o = W(A(data_83958d5c) + 0x10), x, y, n = 0;
  if (!OK(o)) return;
  w = (w + 15) / 16; h = (h + 15) / 16;
  F(o + 8) = (float)(int)w; F(o + 12) = (float)(int)h;
  w /= 2; h /= 4;
  W(o) = w; W(o + 4) = h;
  target(W(o + 16), w << 16 | h);
  for (y = 2; y < h - 2; y++)
    for (x = 2; x < w - 2 && n < 512; x++) H(o + 52 + 2 * n++) = place(x, y, w, 2);
  W(o + 1076) = n;
}
void frame_end(void) {
  u32 l = W(REQ), i;
  if (l) {
    W(REQ) = 0;
    for (i = W(l), l += 4; i; i--, l += 8) W(W(l)) = W(l + 4);
  }
  u32 w = W(WANT), h = W(WANT + 4), world = W(WORLD);
  W(WORLD) = 0;
  if (!world) return;                    // the pause menu shows a kept picture of the last frame, whose size can't change under it: once the world is drawn again
  if (!w || !h || w > HI_W || h > HI_H || (w == W(CUR) && h == W(CUR + 4))) return;
  u32 pw = W(CUR) ? W(CUR) : HI_W, ph = W(CUR) ? W(CUR + 4) : HI_H;
  if (W(A(data_83bfd6d4)) != pw || W(A(data_83bfd6d4) + 0x4) != ph) return;   // a target's size while one is in use: at the next frame
  ((void (*)(u32))A(code_836b1b90))(W(A(data_83bfb3ec)));   // the GPU finishes the last frame first (Direct3D's own wait): it still reads the two tables below
  W(CUR) = w; W(CUR + 4) = h;
  volatile u32* t = TABLE;
  for (i = W(COUNT); i; i--, t += 2) {
    u32 o = t[0], k = t[1];
    if (OK(o) && W(o) == VTABLE && W(o + 64) == size(k, pw, ph)) fit(o, k, w, h);
    else t[0] = 0;                       // gone since, its memory is something else's now
  }
  u32 f = W(A(data_83bfbe8c));               // the factory's own targets: the device's buffers
  if (OK(f)) for (i = 60; i <= 84; i += 4) target(W(f + i), w << 16 | h);
  for (i = A(data_83bfbc5c); i <= (A(data_83bfbc5c) + 0x8); i += 4) texture(W(i), w, h);
  surface(W(A(data_83bfb3ec) + 0x4), w, h); surface(W(A(data_83bfb580)), w, h);
  if (W(A(data_83958c54))) { W(A(data_83958c54)) = w; W(A(data_83958c54) + 0x4) = h; }   // the G-buffer's size, as it was asked for
  lights(w, h); depths(w, h);
  W(A(data_83bfd6d4)) = w; W(A(data_83bfd6d4) + 0x4) = h; W(A(data_8383bbd4)) = w; W(A(data_8383bbd4) + 0x4) = h;
  W(A(data_83954e60)) = w; W(A(data_839585d0)) = h; W(A(data_83954e60) + 0x4) = w; W(A(data_8395624c)) = h; W(A(data_839550b8)) = w; W(A(data_8395503c)) = h;
  W(A(data_83bfb148)) = w; W(A(data_83bfb148) + 0x4) = h; W(A(data_83b9d298) + 0x44) = w; W(A(data_83b9d298)) = h;
  F(A(data_83897228)) = (float)(int)w; F(A(data_83897228) + 0x4) = (float)(int)h;   // the screen movies (radar, menus): the size they take their area from,
  if (OK(W(A(data_838975e4))))
    for (i = 0; i < H(A(data_838975e4) + 0x4) && i < 50; i++) H(W(A(data_838975e4)) + 432 * i + 2) = 0x0101;   // which each sets again when it's marked as moved
  W(A(data_8389e0b0)) &= ~3u;                 // the radar's 1 / size, worked out again at its next use
  F(A(data_83b9d298) + 0x40) = 1.0f / (float)(int)w; F(A(data_83b9d298) + 0x4c) = 1.0f / (float)(int)h;
}
