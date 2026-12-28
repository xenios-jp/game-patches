// Which sides of a chunk have no holes, and those sides first.
//
// Order matters where two sides are equally near: the later one is seen. That
// happens along an edge two sides share when both lie on the same side of it
// on the screen, as with the lower side of snow and the leaves under it. A
// side without holes that has such an edge with an earlier one of the others
// stays behind it.

#include "land.h"

typedef struct {
  u32 used, texture, unused[3];
  u32 written, levels, kind;
} Texture;

enum { WIDE = 16, HIGH = 34 };  // tiles in the texture of all blocks, at most

static u8 holes[HIGH][WIDE];
static u32 high_now = 32;  // rows of tiles in this version
u32 land_tiles_changed;

// A tile that has shown a hole once counts as one with holes from then on, so
// tiles that change as they move are safe. The game writes a changed texture
// to another address and notes when.
// The game's own note of the texture in use is overwritten by the light map, so
// the device is asked.
int land_tiles_ready(const void *of, const u32 *device) {
  const u8 *textures = of;
#define TEXTURE(i) ((const Texture *)(textures + (i) * land_game.texture_size))
  static u32 seen, written, at;
  static int ready;
  u32 bound = device[3230];
  if (!bound) return 0;
  if (TEXTURE(at)->texture != bound)
    for (at = 0; at < 511 && TEXTURE(at)->texture != bound;) at++;
  const Texture *t = TEXTURE(at);
  if (t->texture != bound) return 0;
  if (t->texture == seen && t->written == written) return ready;
  seen = t->texture, written = t->written, ready = 0;
  const u32 *f = (u32 *)(seen + 0x1C);
  u32 wide = (f[2] & 0x1FFF) + 1, high = (f[2] >> 13 & 0x1FFF) + 1;
  // Colours of four bytes, row by row
  if (f[0] >> 31 || (f[1] & 0xFF) != 0x86 || (f[0] >> 22 & 0x1FF) * 32 != wide ||
      wide % (WIDE * 16) || high % (wide / WIDE) || high / (wide / WIDE) > HIGH)
    return 0;
  u32 w = wide / WIDE, h = w, lost = 0;
  high_now = high / h;
  const u32 *row = (u32 *)(f[1] & ~0xFFFu);
  for (u32 y = 0; y < high_now; y++, row += wide * h)
    for (u32 x = 0; x < WIDE; x++) {
      if (holes[y][x]) continue;
      static u32 all[4] __attribute__((aligned(16)));
      land_tile_and(row + x * w, wide * 4, h, w / 16, all);
      if ((all[0] & all[1] & all[2] & all[3]) >> 24 != 255)
        holes[y][x] = lost = 1;
    }
  land_tiles_changed += lost;
  return ready = 1;
}

// The texture is 4096 units wide and high; more means its first level only
static int open_at(u32 u0, u32 v0, u32 u1, u32 v1) {
  u32 x0 = u0 / (4096 / WIDE), x1 = (u1 - (u1 > u0)) / (4096 / WIDE);
  u32 y0 = v0 * high_now / 4096, y1 = (v1 - (v1 > v0)) * high_now / 4096;
  for (u32 y = y0; y <= y1; y++)
    for (u32 x = x0; x <= x1; x++)
      if (holes[y % high_now][x % WIDE]) return 1;
  return 0;
}

static Point minus(Point a, Point b) {
  return (Point){a.x - b.x, a.y - b.y, a.z - b.z};
}
static int along(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static int same(Point a, Point b) {
  return a.x == b.x && a.y == b.y && a.z == b.z;
}

// The first version has six numbers of 16 bits for a corner, 1024 to a block
static void read_first(Side *s, const s16 *q) {
  for (int i = 0; i < 4; i++, q += 6)
    s->at[i] = (Point){q[0] >> 3, q[1] >> 3, q[2] >> 3};
}

static void read_side(Side *s, const u16 *q) {
  int x = (q[0] >> 10 & 31) * 128, y = (q[0] >> 5 & 31) * 128;
  int z = (q[0] & 31) * 128;
  if (CORNER == 12)
    read_first(s, (const s16 *)q);
  else for (int i = 0; i < 4; i++, q += 4)
    s->at[i] = (Point){x + (q[1] >> 8), y + (q[1] & 255), z + (q[2] >> 8)};
  Point a = minus(s->at[1], s->at[0]), b = minus(s->at[3], s->at[0]);
  s->normal = (Point){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                      a.x * b.y - a.y * b.x};
}

static u32 head_of(Point a, Point b) {
  u32 h = (a.x + b.x) * 5 + (a.y + b.y) * 37 + (a.z + b.z) * 173;
  return (h ^ h >> 9) % HEADS;
}

// Whether the side has to stay behind one that is held
static int bound(const Room *r, const Side *s) {
  for (int i = 0; i < 4; i++) {
    Point a = s->at[i], b = s->at[(i + 1) & 3];
    if (same(a, b)) continue;
    Point in = minus(s->at[(i + 2) & 3], b);
    for (u32 e = r->heads[head_of(a, b)]; e; e = r->next[e - 1]) {
      const Side *o = &r->sides[(e - 1) / 4];
      u32 j = (e - 1) % 4;
      Point c = o->at[j], g = o->at[(j + 1) & 3];
      if (!(same(a, c) && same(b, g)) && !(same(a, g) && same(b, c))) continue;
      Point into = minus(o->at[(j + 2) & 3], g);
      int m = along(s->normal, into), n = along(o->normal, in);
      if ((m > 0) != (n > 0)) return 1;
      if (!m && !n && along(s->normal, o->normal) > 0 && along(in, into) > 0)
        return 1;
    }
  }
  return 0;
}

static void copy(u32 *to, const u32 *from) {
  int n = CORNER;
  for (int i = 0; i < n; i++) to[i] = from[i];
}

// From kind 4 on the next four corners hold the place in the texture
static int takes_two(const u16 *c, u32 left) {
  return CORNER == 8 && (c[3] & 15) >= 4 && left > 1;
}

static int is_open(const u16 *c, int two) {
  if (!two && CORNER == 8)
    return open_at(c[4], c[8], c[4] + (c[12] >> 8), c[8] + (c[12] & 255));
  // The first version has it in each corner, in halves of these units
  int step = two ? 4 : 6, from = two ? 18 : 4;
  u32 u0 = c[from], u1 = u0, v0 = c[from + 1], v1 = v0;
  for (int j = from + step; j < from + 4 * step; j += step) {
    u32 u = c[j], v = c[j + 1];
    u0 = u < u0 ? u : u0, u1 = u > u1 ? u : u1;
    v0 = v < v0 ? v : v0, v1 = v > v1 ? v : v1;
  }
  return two ? open_at(u0, v0, u1, v1)
             : open_at(u0 / 2, v0 / 2, (u1 + 1) / 2, (v1 + 1) / 2);
}

// How many of CORNERS come before a side with holes
u32 land_solid(const void *of, u32 corners) {
  u32 i = 0, count = corners / 4;
  while (i < count) {
    const u16 *c = (const u16 *)((const u32 *)of + i * CORNER);
    int two = takes_two(c, count - i);
    if (is_open(c, two)) break;
    i += 1 + two;
  }
  return i * 4;
}

// Four corners of 8 or 12 bytes a side. Returns the corners without holes. A
// chunk may come in several parts, one after the other, from FIRST on.
int land_sort(void *of, int corners, int first, int builder) {
  u32 *vertices = of;
  Room *r = &land_big->rooms[builder];
  u16 *heads = r->heads, *next = r->next;
  int count = corners / 4, out = 0, i = 0, size = CORNER;
  if (first) {
    r->kept = 0;
    for (; i < HEADS / 2; i++) ((u32 *)heads)[i] = 0;
  }
  int from = r->kept, kept = from;
  if (corners % 4) return 0;
  for (i = 0; i < count;) {
    u32 *q = vertices + i * size;
    const u16 *c = (u16 *)q;
    int two = takes_two(c, count - i);
    int open = is_open(c, two);
    if (open || kept) {
      if (kept + two >= MOST_SIDES) break;
      Side *s = &r->sides[kept];
      read_side(s, c);
      if (open || bound(r, s)) {
        for (int j = 0; j < 4; j++) {
          u32 h = head_of(s->at[j], s->at[(j + 1) & 3]);
          next[kept * 4 + j] = heads[h], heads[h] = kept * 4 + j + 1;
        }
        copy(r->held[kept++], q);
        if (two) copy(r->held[kept++], q + 8);
        i += 1 + two;
        continue;
      }
    }
    if (out != i) {
      copy(vertices + out * size, q);
      if (two) copy(vertices + out * 8 + 8, q + 8);
    }
    out += 1 + two, i += 1 + two;
  }
  // What came after the last one that could be held is where it was
  for (int j = from; j < kept; j++)
    copy(vertices + (out + j - from) * size, r->held[j]);
  r->kept = kept;
  return out * 4;
}
