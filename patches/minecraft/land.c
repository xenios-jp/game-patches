// The chunks of the world, sent to the GPU in one go. The game replays a
// recorded list for each chunk, with a lock, its context and the driver's draw
// around it, though from one chunk to the next only the place and the address
// of the vertices change. After the first list, which brings all other state,
// this writes the same commands the driver would have written.
//
// The game also tests the alpha of all land, though most of it has no holes.
// The test keeps the GPU from skipping what is hidden, so the sides without
// holes are drawn first, without it (see land_sort.c).

#include "land.h"

// The object with all lists, but for what every version has elsewhere. Later
// versions have one more pointer in the middle.
typedef struct {
  u32 unused0[4];
  List **lists;
  u32 unused1[3];
  u8 *types;
} Lists;

typedef struct {
  u8 *prims;
  u32 unused[14];
  u32 *strides;
} Lists2;

Big *land_big;
static Land *land_of[4][2];  // kept rows of each player: land and water

// Memory of the game, cleared, or 0
void *land_take(u32 size) {
  size = (size + 0xFFFF) & ~0xFFFF;
  u64 *m = land_pages(size, ~0u, 4096, 4);
  for (u32 i = 0; m && i < size / 8; i++) m[i] = 0;
  return m;
}

// Only the thread that draws takes it
int land_have(void) {
  if (!land_big) {
    Big *m = land_take(sizeof *m);
    __atomic_store_n(&land_big, m, 3);
  }
  return land_big != 0;
}

u8 *land_object;  // the one with all lists
f32 land_eye[3];
#define all_lists (*(Lists *)(land_object + land_game.first))
#define more_lists (*(Lists2 *)(land_object + land_game.second))

// Where a list is, or a number below 0
static int number_of(u32 list) {
  return (*(short **)(land_object + land_game.list_of))[list];
}
#define LOCK (land_object + land_game.lock)

void land_find_lists(void) {
  land_object = land_game.behind ? *(u8 **)land_game.lists : (u8 *)land_game.lists;
}

_Static_assert(sizeof(Command) == 68 && sizeof(View) == 48, "");

#define INLINE static inline __attribute__((always_inline))
#define AT(o, type) (*(type *)((u8 *)d + (o)))

static Key key(u8 *world, View *v, u32 count, u32 player) {
  if (land_game.base) return (Key){v, count, ((u32 *)world)[20 + player], 0};
  return (Key){v, count, ((u32 *)world)[40 + player], ((u32 *)world)[66]};
}

// Where the table was last laid around the player: three numbers of 64 bits
static u32 centre_of(const u8 *world, u32 player, int i) {
  return ((u32 *)(world + land_game.centre))[2 * (player + (i & 6) * 2) + (i & 1)];
}

static int same_key(const Key *a, const Key *b) {
  return a->views == b->views && a->count == b->count &&
         a->parts == b->parts && a->distance == b->distance;
}

// A box is out of view if all its corners are behind one plane. The corner that
// lies farthest in front of it decides
typedef struct {
  const f32 (*at)[4];
  u8 corner[6][3];
} Planes;

static Planes planes_of(const f32 (*planes)[4]) {
  Planes p;
  p.at = planes;
  for (int i = 0; i < 6; i++)
    for (int j = 0; j < 3; j++)
      p.corner[i][j] = (planes[i][j] >= 0 ? 24 : 12) + 4 * j;
  return p;
}

// Whether a chunk is in front of those planes in WHICH, as the game computes it
INLINE int in_front(const Planes *planes, const View *v, u32 which) {
  for (; which; which &= which - 1) {
    int k = __builtin_ctz(which);
    const f32 *p = planes->at[k];
    const u8 *c = planes->corner[k];
#define SIDE(j) *(f32 *)((u8 *)v + c[j])
    if (!(p[0] * SIDE(0) + (p[2] * SIDE(2) + p[1] * SIDE(1)) + p[3] > 0))
      return 0;
  }
  return 1;
}

INLINE int has_land(u32 f) {
  return f & 1 && (f & land_game.empty) != land_game.empty;
}

// As the game chooses, each chunk by itself
static void choose_each(const u8 *flags, View *v, u32 count,
                        const f32 (*planes)[4]) {
  Planes p = planes_of(planes);
  for (; count--; v++)
    v->visible = v->chunk != -1 && has_land(flags[v->chunk]) && in_front(&p, v, 63);
}

// How far the box of a chunk reaches from its middle at most, and those of a
// pillar's chunks from the pillar's
enum { REACHES = 14, REACHES_UP = REACHES + 56 };

// Puts the table's chunks together to pillars. Returns 0 if one doesn't fit in.
static int pillars(Seen *s, View *v, u32 count) {
  unsigned short *heads = land_big->heads;
  for (u32 i = 0; i < 2048; i++) heads[i] = NONE;
  s->pillars = s->n = 0;
  for (u32 i = 0; i < count; i++, v++) {
    v->visible = 0, s->low[i] = v->low[0];
    if (v->chunk == -1) continue;
    u32 first = v->chunk & ~7, y = v->chunk & 7, h = first / 8 * 0x9E3779B1 >> 21;
    while (heads[h] != NONE && s->pillar[heads[h]].first != first)
      h = (h + 1) % 2048;
    Pillar *p = &s->pillar[heads[h]];
    if (heads[h] == NONE) {
      if (s->pillars == MOST_VIEWS / 8) return 0;
      p = &s->pillar[heads[h] = s->pillars++];
      p->first = first, p->flags = 0, p->drawn = p->there = 0;
      p->middle[0] = v->at[0], p->middle[2] = v->at[2];
      p->middle[1] = v->at[1] + 56 - 16 * (int)y;
    }
    for (int j = 0; j < 3; j++) {
      f32 far = j == 1 ? REACHES_UP : REACHES;
      if (v->low[j] < p->middle[j] - far || v->high[j] > p->middle[j] + far)
        return 0;
    }
    if (p->there >> y & 1) return 0;
    p->there |= 1 << y, p->entry[y] = i;
  }
  // Even if nothing at all is in view now
  s->pillars_laid = s->laid, s->made++;
  return 1;
}

// The same chunks as choose_each, but most pillars are out of view in whole or
// in view in whole. Sets CHANGED if they aren't those of the last time or one of
// their lists got its first corners.
static u32 choose(const u8 *flags, View *v, const f32 (*planes)[4], Seen *s,
                  int *changed) {
  Planes p = planes_of(planes);
  f32 far[6];
  // More than what rounding can make of it
  for (int i = 0; i < 6; i++)
    far[i] = (__builtin_fabsf(planes[i][0]) + __builtin_fabsf(planes[i][2])) * REACHES +
             __builtin_fabsf(planes[i][1]) * REACHES_UP + 0.05f;
  for (u32 i = 0; i < s->n; i++) v[s->at[i]].visible = 0;
  u32 n = 0;
  for (Pillar *q = s->pillar, *end = q + s->pillars; q < end; q++) {
    u32 which = 0, i = 0;
    for (; i < 6; i++) {
      const f32 *a = planes[i];
      f32 d = a[0] * q->middle[0] + a[1] * q->middle[1] + a[2] * q->middle[2] + a[3];
      if (d < -far[i]) break;
      if (d < far[i]) which |= 1 << i;
    }
    if (i < 6) continue;
    const u8 *f = flags + q->first;
    u64 now = *(const u64 *)f;
    if (now != q->flags) {
      q->flags = now, q->drawn = 0;
      for (u32 y = 0; y < 8; y++) q->drawn |= has_land(f[y]) << y;
      q->drawn &= q->there;
    }
    for (u32 left = q->drawn; left; left &= left - 1) {
      u32 y = __builtin_ctz(left), at = q->entry[y], e = f[y] & land_game.empty;
      View *w = v + at;
      if (which && !in_front(&p, w, which)) continue;
      w->visible = 1;
      *changed |= n >= s->n || s->at[n] != at || s->empty[n] != e;
      // Not all boxes reach as far beyond their chunk, and a chunk set up anew at
      // the same place can get another one
      if (s->low[at] != w->low[0]) s->laid++, *changed = 1;
      s->at[n] = at, s->chunk[n] = w->chunk;
      s->empty[n++] = e;
    }
  }
  return n;
}

// Whether the table was laid anew around the player since the last time. The game
// does that when it draws a layer, after the chunks were chosen: those it puts
// elsewhere are not to be seen until the next picture.
int land_laid(const u8 *world, u32 player) {
  Seen *s = &land_big->seen_by[player];
  int anew = 0;
  for (int i = 0; i < 6; i++) {
    u32 to = centre_of(world, player, i);
    if (s->centre[i] != to) s->centre[i] = to, anew = 1;
  }
  for (int i = 0; i < 3; i++)
    s->middle[i] = ((f64 *)(world + land_game.centre))[player + 4 * i];
  if (anew) s->laid++, s->made++;
  return anew;
}

void land_view(u8 *world, View *v, u32 count, u32 player,
               const f32 (*planes)[4]) {
  const u8 *flags = *(u8 **)(world + land_game.flags);
  Seen *s = land_have() ? &land_big->seen_by[player] : 0;
  Key k = key(world, v, count, player);
  int changed = 0;
  if (s) {
    if (!same_key(&s->key, &k)) s->key = k, changed = 1, s->laid++;
    land_laid(world, player);
  }
  if (!s || k.count > MOST_VIEWS ||
      (s->pillars_laid != s->laid && !pillars(s, v, k.count))) {
    choose_each(flags, v, k.count, planes);
    if (s) s->key.views = 0;
    return;
  }
  s->looked = 0;
  u32 n = choose(flags, v, planes, s, &changed);
  if (changed || n != s->n) s->made++;
  s->n = n;
}

// The lists of a chunk can get their first corners, or lose the last, after the
// chunks were chosen
static void look_again(Seen *s, const u8 *flags) {
  u32 other = 0;
  for (u32 i = 0; i < s->n; i++) {
    u32 e = flags[s->chunk[i]] & land_game.empty;
    other |= e ^ s->empty[i], s->empty[i] = e;
  }
  if (other) s->made++;
}

// The numbers to go through, or 0 for the whole table
static const unsigned short *in_view(u8 *world, View *v, u32 count,
                                     u32 player, u32 *n) {
  Key k = key(world, v, count, player);
  Seen *s = &land_big->seen_by[player];
  *n = s->n;
  if (same_key(&s->key, &k)) return s->at;
  *n = k.count;
  return 0;
}

// Where to write the next commands, with room for one chunk
static u32 *room(u32 *d) {
  u32 *p = AT(0x30, u32 *);
  if (p + 64 >= AT(0x34, u32 *) || p + 64 >= AT(0x38, u32 *)) p = land_room(d);
  return p;
}

// Which note a list has, and its corners, whose third word is when the GPU used
// them last; the first version notes that for the recorded commands. The game
// moves its last list to the place of one it frees, where the note of an older
// list with the same corners can be left. So each note has a number, also
// written to the fifth word of the corners, which the game clears when it makes
// them and doesn't use. It is odd; 1 is none.
INLINE void *thing_of(u32 k, u32 **vertices) {
  List *l = land_game.base ? 0 : all_lists.lists[k];
  u32 *v = *vertices = land_game.base ? land_base_buffer(k) : l ? l->vertices : 0;
  return v ? (void *)(v[4] | 1) : 0;
}

// A new note, of the list with the corners V
void land_number(Mesh *m, u32 *v) {
  static u32 number = 1;
  v[4] = number += 2;
  m->list = (void *)v[4], m->vertices = v, m->made++;
}

// Before the game's way draws LIST. A new list may lie where an old one was, and
// only that nobody has drawn it yet tells the two apart: after this draw what is
// kept of the old one would pass for the new one's.
void land_elsewhere(u32 list) {
  int k = number_of(list);
  u32 *corners;
  if (k >= 0 && k < MOST_LISTS && thing_of(k, &corners) && !corners[2]) {
    land_big->meshes_of[k].list = 0;
    // The number of an old list's note may still be in its memory
    corners[4] = 0;
  }
}

// The first version, before the game draws a layer itself: it takes the lock
// for each list, so one can be made anew in between and drawn before its rows
// are looked at. All of them are made anew the next time.
void land_forget(void) {
  for (u32 i = 0; i < MOST_LISTS; i++) land_big->meshes_of[i].list = 0;
}

// The list's draw, if it is one place and one draw of land and nothing else
static Command *place_and_draw(const List *l) {
  Command *c = l->commands;
  return !l->vertices || l->end - c != 2 || c[0].kind != 0 || c[1].kind != 1 ||
                 c[1].count > 0xFFFF
             ? 0
             : c;
}

// Only later versions write it; before, anything may be there
static u32 side_of(const Command *c) { return land_game.sides ? c->side : 0; }

static Command *simple(u32 list, List **of, int *kind) {
  int k = number_of(list);
  if (k < 0 || all_lists.types[k] != 1) return 0;
  List *l = all_lists.lists[k];
  Command *c = place_and_draw(l);
  if (!c) return 0;
  *of = l, *kind = k;
  return c;
}

// A chunk's corners from START to END, if they are among SIDES
static int fast(u32 *d, u32 list, u32 sides, u32 start, u32 end) {
  List *l;
  int k;
  land_elsewhere(list);
  Command *c = simple(list, &l, &k);
  if (!c) return 0;
  if (!(sides >> side_of(&c[1]) & 1)) return 1;
  // Something else changed, or the driver has to note more than the last use
  // of the vertices: as the game does it
  if (AT(0, u32) | AT(4, u32) | AT(8, u32) | AT(12, u32) | AT(16, u32) |
      AT(20, u32) | AT(24, u32) | AT(28, u32) | AT(32, u32) | AT(36, u32) |
      (AT(0x2B3C, u8) & 1))
    return 0;
  u32 *p = room(d), used = AT(0x2B1C, u32);
  if (!used || AT(0x3224, u32) ||
      more_lists.strides[1] >> 2 != AT(0x2FE8, u8))
    return 0;
  if (end > c[1].count) end = c[1].count;

  f32 *shadow = &AT(0x900, f32);
  for (int i = 0; i < 4; i++) shadow[i] = c->place[i];
  u32 *v = l->vertices, at = v[6] + c[1].offset;
  AT(0x778, u32) = (((at >> 20) + 512) & 0x1000) + (at & 0x1FFFFFFF);
  AT(0x77C, u32) = v[7] - c[1].offset;
  v[2] = used;

  while (((u32)p & 15) != 8) *++p = 0x80000000;
  *++p = 0x000F4060;
  f64 *to = (f64 *)(p + 1), *from = (f64 *)shadow;
  for (int i = 0; i < 8; i++) to[i] = from[i];
  p += 16;
  p[1] = 0x80000000;
  p += ((u32)p & 7) >> 2;
  *++p = 0x000548BA;
  to = (f64 *)(p + 1), from = &AT(0x768, f64);
  for (int i = 0; i < 3; i++) to[i] = from[i];
  p += 6;
  p[1] = 0x00025000, p[2] = 0, p[3] = 0x00025000, p[4] = 0;
  p[5] = 0x2102, p[6] = start;
  u32 query = AT(0x3113, u8);
  p[7] = 0xC0012201;
  p[8] = ((query != 0) << 8 | AT(0x30D2 + query, u8)) & 0x13F;
  p[9] = (end - start) << 16 | (more_lists.prims[k] & 0x3F) | 0x80;
  AT(0x30, u32 *) = p + 9;
  return 1;
}

static u32 send(u32 *d, Part of, u32 first) {
  // The first version's lists are recorded commands
  if (!first && !land_game.base && fast(d, of.list, of.sides, 0, ~0u)) return 0;
  land_elsewhere(of.list);
  return land_list(land_object, of.list, first, of.sides) & 0xFF ? 0 : first;
}

static void put(u32 *d, u32 where, u32 value) {
  u32 *p = room(d);
  p[1] = where, p[2] = value;
  AT(0x30, u32 *) = p + 2;
}

// The first version has it in its recorded commands
#define COLOR_CONTROL (land_game.base ? land_base_color : AT(0x293C, u32))
enum { ALPHA_TEST = 8 };

static volatile u32 tiles_known;  // which tiles have holes

// How many draws of land a list has, one after the other in its memory, after
// the one place they share. 0 if there is anything else.
static u32 draws_of(const List *l) {
  const Command *c = l->commands;
  u32 n = l->end - c - 1;
  if (!l->vertices || n - 1 >= PARTS || c->kind) return 0;
  for (u32 i = 1; i <= n; i++)
    if (c[i].kind != 1 || c[i].count > 0xFFFF || c[i].count % 4 ||
        (i > 1 && c[i].offset != c[i - 1].offset + c[i - 1].count * 8))
      return 0;
  return n;
}

// Puts the corners that need no alpha test first in each draw. A chunk is
// sorted before its first use, when the GPU can't be reading it yet.
static u32 sort_list(const List *l, int builder) {
  u32 n = draws_of(l), mark = 0x50A10000 + land_tiles_changed, at = (u32)l->vertices,
      done = 1;
  Command *c = l->commands + 1;
  for (u32 i = 0; i < n; i++)
    done &= c[i].sorted[0] == mark && c[i].sorted[1] == at &&
            c[i].sorted[2] == c[i].count;
  if (done || !n) return n;
  if (l->vertices[2]) return 0;
  for (u32 i = 0; i < n; i++) {
    c[i].sorted[3] = land_sort((void *)((l->vertices[6] & ~3u) + c[i].offset),
                                c[i].count, !i, builder);
    c[i].sorted[0] = mark, c[i].sorted[1] = at, c[i].sorted[2] = c[i].count;
  }
  return n;
}

// How many corners of a list with one draw, from its first on, need no test
static u32 solid(u32 list) {
  List *l;
  int k;
  Command *c = simple(list, &l, &k);
  if (!c || (more_lists.prims[k] & 0x3F) != 13 || !sort_list(l, 0)) return 0;
  return c[1].sorted[3];
}

// The thread that builds chunks has put its new lists together, and nobody else
// knows them yet: the land among them is sorted here, not when it is drawn
void land_chunks_ready(void) {
  static u32 busy;
  if (!land_big) return;
  land_find_lists();
  u8 *context = (u8 *)land_context(land_object);
  if (!context[land_game.made] || __atomic_exchange_n(&busy, 1, 2)) return;
  u32 first = *(u32 *)(*(u8 **)land_game.world + 0xBC);
  struct {
    List *list;
    u32 unused0, number, type, kind[20];
  } *n = *(void **)(context + land_game.made + 4),
    *end = *(void **)(context + land_game.made + 8);
  for (; n < end; n++) {
    u32 of = n->number - first;
    if (of >= 3 * MOST_CHUNKS || of % 3 || (n->type & 255) != 1 ||
        (n->kind[land_game.made_kind] & 0x3F) != 13)
      continue;
    // Before the textures are known the marks of an old list must go, too
    for (Command *c = n->list->commands; c < n->list->end; c++) c->sorted[0] = 0;
    if (tiles_known) sort_list(n->list, 1);
  }
  __atomic_store_n(&busy, 0, 3);
}

static void test_rest(u32 *d, u32 n, u32 *off) {
  if (*off) put(d, 0x2202, COLOR_CONTROL);
  *off = 0;
  for (u32 i = 0; i < n; i++) {
    Part of = land_big->later[i].of;
    u32 from = land_big->later[i].from;
    if (!from || !fast(d, of.list, of.sides, from, ~0u)) send(d, of, 0);
  }
  if (n) put(d, 0x2102, 0);
}

// Many chunks in one draw. All corners lie within reach of one address, and
// the game's own shader finds a side from the number of its corner alone. A
// few instructions put in front of it turn the number within the draw into a
// row of a table and a corner of that row; the row has the place of the chunk,
// which the shader otherwise takes from a constant.
// Bytes a row of the table stands for
#define ROW_SIZE (ROW * CORNER)
// Rows begin at multiples of this from their draw's base
#define STEP (CORNER == 12 ? ROW_SIZE : 32)

// The rows of a chunk's SIDES: corners AT to TO, as many whole rows as follow
// each other in one side and all need the test for holes or all don't, or a
// single one. The sides of a chunk lie one after the other, so a row goes on
// into the next ones, up to one that isn't to be seen.
typedef struct {
  const Mesh *mesh;
  u32 sides, at, to, holes, part;
} Walk;

INLINE int next_rows(Walk *w) {
  const Mesh *m = w->mesh;
  u32 at = w->to, to = 0, p = w->part, size = CORNER, whole = ROW * size;
  w->holes = 0;
  for (; p < m->parts; p++) {
    u32 from = m->part[p].at, end = from + m->part[p].count * size,
        open = from + m->part[p].solid * size;
    if (end == from) continue;
    if (!(w->sides >> m->part[p].side & 1)) {
      if (to) break;
      continue;
    }
    if (!to && at < from) at = from;
    if (!to && end - at >= whole) {
      to = at + whole <= open ? open : end;
      to -= (to - at) % whole;
    } else {
      to = end - at > whole ? at + whole : end;
    }
    w->holes |= to > open;
    if (to - at >= whole) {
      p += to == end;
      break;
    }
  }
  w->at = at, w->to = to, w->part = p;
  return to != 0;
}

// One number for where a row begins, counted in corners from BASE on, and how
// many corners it has. Of 12 bytes: the last corner, as rows begin at multiples
// of ROW. Of 8 bytes: sixteen times the first plus the count less 4; both come
// in fours, so it stays exact.
static inline float row_from(u32 at, u32 to, u32 base) {
  u32 n = (at - base) / CORNER, count = (to - at) / CORNER;
  return (float)(int)(CORNER == 12 ? n + count - 1 : n * 16 + count - 4);
}

// The highest place to count from that lies at or below LOW and suits AT
static u32 base_for(u32 at, u32 low) { return at - (at - low) / STEP * STEP; }

typedef struct {
  u32 from, words, check;
  u32 *code;
} Shader;

static Shader shaders[SHADERS];
static u32 shader_count, table_next, table_used[TABLES];
static f32 (*tables)[ROWS + 1][4];

// Two control instructions of 48 bits lie in three words
static u32 control_high(const u32 *w, u32 i) {
  w += i / 2 * 3;
  return i & 1 ? w[2] >> 16 : w[1] & 0xFFFF;
}

static void control_add(u32 *w, u32 i, u32 n) {
  w += i / 2 * 3;
  if (i & 1)
    w[1] += n << 16;
  else
    w[0] += n;
}

enum { ADDED = 33 };

// The shader with the new beginning, or 0 if it isn't one that takes a place
// from the constant just once
static int change(u32 *to, const u32 *from, u32 words, u32 spare) {
  u32 *w = to + 3, end = words / 3 * 2, found = 0;
  for (u32 i = 0; i < words; i++) w[i] = from[i];
  for (u32 i = 0; i < end; i++) {
    u32 kind = control_high(w, i) >> 12;
    const u32 *c = w + i / 2 * 3;
    u32 low = i & 1 ? c[1] >> 16 | c[2] << 16 : c[0];
    if ((kind >= 1 && kind <= 6) || kind == 13 || kind == 14) {
      u32 at = low & 0xFFF, n = low >> 12 & 7;
      if (at * 2 < end) end = at * 2;
      for (u32 k = 0; k < n; k++) {
        if (low >> (16 + 2 * k) & 1) continue;  // reads memory
        u32 *x = w + (at + k) * 3 + 2;
        for (u32 s = 0; s < 3; s++)
          // Its fourth number is always 1 and may stay
          if (!(*x >> (29 + s) & 1) && (*x >> 8 * s & 0xFF) == land_game.place &&
              (x[-1] >> 8 * s & 0xFF) != 0x1B) {
            *x = (*x & ~(0xFFu << 8 * s)) | spare << 8 * s | 1u << (29 + s);
            found++;
          }
      }
      control_add(w, i, 1);
    } else if (kind == 7 || kind == 8 || kind == 9 || kind == 11) {
      control_add(w, i, 2);
    }
  }
  if (found != 1) return 0;
  to[0] = (words / 3 + 1) | 5 << 12 | 0x90 << 16, to[1] = 1 << 12, to[2] = 0;
  u32 *t = w + words;
  // r1.x = trunc(r0.x * c.x); spare = row r1.x of the table
  t[0] = 0xC8010001, t[1] = 0x006C6C00;
  t[2] = 1u << 31 | 1 << 29 | 1 << 24 | OURS << 8;
  t[3] = 0xC8010001, t[4] = 0x006C6C00, t[5] = 0xE9010100;
  t[6] = spare << 12 | 1 << 5 | 1 << 19 | 31 << 20 | 1 << 25;
  t[7] = 03210 | 38 << 16 | 1 << 13, t[8] = 4;
  // r0.x += r1.x * c.y, the corner in its row; r1.y = trunc(spare.w * c.x);
  // r1.z = spare.w + r1.y * c.y + c.z, the last corner of the row;
  // r0.x = min(r0.x, r1.z) + r1.y * c.w
  static const u32 more[] = {0xC8010000, 0x006CB16C, 0xAB010000 | OURS << 8,
                             0xC8020001, 0x001B6C00, 0xA1000000 | OURS << 8,
                             0xC8020001, 0x00B1B100, 0xE9010100,
                             0xC8040001, 0x00B1B11B, 0xAB010000 | OURS << 8,
                             0xC8040001, 0x00C6C600, 0xA0010000 | OURS << 8,
                             0xC8010000, 0x006CC600, 0xE3000100,
                             0xC8010000, 0x00B11B6C, 0xAB010000 | OURS << 8};
  for (u32 i = 0; i < 21; i++) t[9 + i] = more[i];
  t[14] |= spare << 16, t[20] |= spare;
  u32 second = (words / 3 + 6) | 5 << 12;
  to[1] |= second << 16, to[2] = second >> 16 | 1u << 28;
  return 1;
}

// The changed form of the shader the packet LOAD brings
static Shader *changed(u32 *d, const u32 *load, u32 spare) {
  const u8 *s = AT(13072, u8 *);
  const u32 *from = 0;
  u32 words = load[2] & 0xFFFF;
  if (!s || words % 3 || words + ADDED > SHADER_WORDS) return 0;
  for (int i = 0; i < 2; i++) {
    u32 at = *(u32 *)(s + 872 + ((u32 *)s)[224 + 2 * i]) + ((u32 *)s)[8];
    if (land_where(at) == (load[1] & ~3u)) {
      from = (u32 *)at;
      break;
    }
  }
  if (!from) return 0;
  u32 check = words;
  for (u32 i = 0; i < words; i += 8) check = check * 31 + from[i];
  for (u32 i = 0; i < shader_count; i++) {
    Shader *k = &shaders[i];
    if (k->from == load[1] && k->words == words && k->check == check)
      return k->code ? k : 0;
  }
  if (shader_count == SHADERS) return 0;
  if (!tables) {
    tables = land_physical(sizeof *tables * TABLES + SHADERS * SHADER_WORDS * 4,
                         0xB2800000);
    if (!tables) return 0;
  }
  Shader *k = &shaders[shader_count];
  *k = (Shader){load[1], words, check,
                (u32 *)(tables + TABLES) + shader_count * SHADER_WORDS};
  shader_count++;
  if (!change(k->code, from, words, spare)) k->code = 0;
  return k->code ? k : 0;
}

// The packet between FROM and TO that brings the vertex shader
static const u32 *load_in(const u32 *from, const u32 *to) {
  while (from < to) {
    u32 w = *from;
    if (w == 0xC0012700 && !(from[1] & 3)) return from;
    from += w >> 30 == 2 ? 1 : (w >> 16 & 0x3FFF) + 2;
  }
  return 0;
}

// The same in what the driver wrote from FROM on, or 0 if it has gone on in
// another buffer, whose end isn't END. With the state of a whole picture before
// it the shader can come late
static const u32 *load_since(u32 *d, const u32 *from, const u32 *end) {
  const u32 *to = AT(0x30, u32 *);
  return to > from && end == AT(0x38, u32 *) ? load_in(from + 1, to) : 0;
}

enum { OUR_REGISTER = 0x4000 + 4 * OURS };

typedef struct {
  u32 *d;
  u32 load[3];
  Shader *shader;
} Many;

static void many_begin(Many *m) {
  u32 *d = m->d, *p = room(d);
  p[1] = m->load[0], p[2] = land_where((u32)m->shader->code);
  p[3] = m->shader->words + ADDED;
  p[4] = 0x2180, p[5] = AT(10528, u32) + 1;
  p[6] = 0x00030000 | OUR_REGISTER;
  f32 *f = (f32 *)p;
  // What row_from put into one number, see change
  f[7] = 1.0f / ROW, f[8] = -(float)ROW;
  f[9] = CORNER == 12 ? 0 : 3, f[10] = CORNER == 12 ? ROW : 4;
  p[11] = 0x2102, p[12] = 0;
  AT(0x30, u32 *) = p + 12;
}

static void many_end(Many *m) {
  u32 *d = m->d, *p = room(d);
  for (int i = 0; i < 3; i++) p[1 + i] = m->load[i];
  p[4] = 0x2180, p[5] = AT(10528, u32);
  p[6] = 0x00030000 | OUR_REGISTER;
  for (int i = 0; i < 4; i++) p[7 + i] = AT(0x780 + 16 * OURS + 4 * i, u32);
  p[11] = 0x000348BC;
  for (int i = 0; i < 4; i++) p[12 + i] = AT(0x770 + 4 * i, u32);
  p[16] = 0x00025000, p[17] = 0, p[18] = 0x00025000, p[19] = 0;
  AT(0x30, u32 *) = p + 19;
}

// A table the GPU has finished with, or 0
static int next_table(u32 *d, Fill *f) {
  u32 now = AT(0x2B1C, u32), done = *AT(0x2B10, volatile u32 *);
  if (now - table_used[table_next] < now - done) return 0;
  if (f->n) f->used[f->n - 1] = f->rows;
  f->table[f->n++] = table_next;
  f->row = tables[table_next], f->rows = 0;
  table_used[table_next] = now;
  table_next = (table_next + 1) % TABLES;
  return 1;
}

// The row of a chunk from AT to TO
static int fill(u32 *d, Fill *f, const Mesh *m, u32 at, u32 to, u32 base) {
  if (f->rows == ROWS && (f->n == TABLES || !next_table(d, f))) return 0;
  f32 *t = f->row[f->rows++];
  t[0] = m->place[0], t[1] = m->place[1], t[2] = m->place[2];
  t[3] = row_from(at, to, base);
  return 1;
}

static void draw_rows(u32 *d, const f32 (*row)[4], u32 rows, u32 base, u32 end) {
  u32 *p = room(d);
  p[1] = 0x000348BC;
  p[2] = land_where((u32)row) | 3;
  p[3] = 0x10000002 | rows * 4 << 2;
  p[4] = base | 3, p[5] = 0x10000002 | ((end - base) & 0x3FFFFFC);
  p[6] = 0x00025000, p[7] = 0, p[8] = 0x00025000, p[9] = 0;
  u32 query = AT(0x3113, u8);
  p[10] = 0xC0012201;
  p[11] = ((query != 0) << 8 | AT(0x30D2 + query, u8)) & 0x13F;
  p[12] = rows * ROW << 16 | 0x8D;
  AT(0x30, u32 *) = p + 12;
}

static void draw_tables(u32 *d, Fill *f, u32 base, u32 end) {
  if (f->n) f->used[f->n - 1] = f->rows;
  for (u32 i = 0; i < f->n; i++) {
    draw_rows(d, (const f32 (*)[4])tables[f->table[i]], f->used[i], base, end);
    // Only now: it may have gone on in another buffer
    table_used[f->table[i]] = AT(0x2B1C, u32);
  }
}

// Writes down what the table needs of a list. Returns 0 if it can't go this
// way. Without SPLIT its order stays and all of it is drawn with the test.
static int note(Mesh *m, u32 list, u32 way, int split) {
  if (land_game.base) return land_base_note(m, list, way, split);
  int k = number_of(list);
  if (k < 0 || all_lists.types[k] != 1 || (more_lists.prims[k] & 0x3F) != 13)
    return 0;
  List *l = all_lists.lists[k];
  Command *c = l->commands;
  u32 n = draws_of(l), at = land_where(l->vertices[6] & ~3u);
  if (!n) return 0;
  int sorted = split && sort_list(l, 0);
  m->parts = n;
  for (u32 i = 1; i <= n; i++) {
    __typeof__(m->part[0]) *p = &m->part[i - 1];
    p->at = at + c[i].offset, p->side = side_of(&c[i]);
    p->count = c[i].count, p->solid = sorted ? c[i].sorted[3] : 0;
  }
  m->end = at + c[n].offset + c[n].count * CORNER;
  for (int j = 0; j < 3; j++) m->place[j] = c->place[j];
  m->mark = way;
  land_number(m, l->vertices);
  return 1;
}

// Whether the driver has nothing left to send and the shader can be changed
static int possible(Many *m) {
  u32 *d = m->d, most = (AT(10528, u32) & 0x3F) + 1;
  // In the first version the list just sent has recorded commands, after which
  // the driver always has something left to send
  if (land_game.base) return !!(m->shader = changed(d, m->load, most));
  return !(AT(0, u32) | AT(4, u32) | AT(8, u32) | AT(12, u32) | AT(16, u32) |
           AT(20, u32) | AT(24, u32) | AT(28, u32) | AT(32, u32) | AT(36, u32) |
           (AT(0x2B3C, u8) & 0x41) || AT(0x3224, u32) ||
           more_lists.strides[1] >> 2 != AT(0x2FE8, u8)) &&
         (m->shader = changed(d, m->load, most));
}

// All of LISTS that can go this way; the others go the game's. LOW is where
// the corners of this layer began the last time. Returns 0 if nothing was sent.
static int many(u32 *d, const u32 *load, const Part *lists, u32 n, u32 *low) {
  Many m = {d, {load[0], load[1], load[2]}, 0};
  if (!possible(&m)) return 0;
  u32 way = 0x51A10000 + land_tiles_changed, count = 0, other = 0, end = 0,
      base = *low, lowest = ~0u, used = AT(0x2B1C, u32);
  if (!used) return 0;
  Fill *f = &land_big->fill;
  f->n = 0, f->rows = ROWS;  // no room: the first row takes a table
  for (u32 i = 0; i < n; i++) {
    int k = number_of(lists[i].list);
    u32 *corners;
    void *l = k < 0 ? 0 : thing_of(k, &corners);
    if (!l || (u32)k >= MOST_LISTS) {
      land_big->others[other++] = lists[i];
      continue;
    }
    Mesh *r = &land_big->meshes_of[k];
    if ((r->list != l || r->vertices != corners || r->mark != way ||
         !r->vertices[2]) &&
        !note(r, lists[i].list, way, 0)) {
      r->list = 0;
      land_big->others[other++] = lists[i];
      continue;
    }
    u32 at = r->part[0].at, to = r->end;
    if (at < lowest) lowest = at;
    if (at < base || to - base > REACH || (at - base) % STEP) {
      land_big->others[other++] = lists[i];
      continue;
    }
    if (to > end) end = to;
    // No table is free: all of them the game's way
    for (Walk w = {r, lists[i].sides}; next_rows(&w);)
      for (u32 at = w.at; at < w.to; at += ROW_SIZE)
        if (!fill(d, f, r, at, w.to - at > ROW_SIZE ? at + ROW_SIZE : w.to, base))
          return 0;
    r->vertices[2] = used;
    land_big->used_by[count++] = r->vertices;
  }
  // The same chunks may lie a little lower the next time
  *low = lowest == ~0u ? base : lowest > 0x400000 ? (lowest - 0x400000) & ~4095u : 0;
  for (u32 i = 0; i < other; i++) send(d, land_big->others[i], 0);
  if (!count) return 1;
  many_begin(&m);
  draw_tables(d, f, base, end);
  many_end(&m);
  // The game waits for this number before it uses the memory again
  u32 now = AT(0x2B1C, u32);
  if (now != used)
    for (u32 i = 0; i < count; i++) land_big->used_by[i][2] = now;
  return 1;
}

// LISTS in as few draws as can be: the first the game's way, with the shader
// sent again, the rest in one go. Returns how many were sent.
static u32 together(u32 *d, const Part *lists, u32 n, u32 *low, u32 *first) {
  if (n < 2) return 0;
  AT(20, u32) |= 0x80000;
  const u32 *from = room(d), *end = AT(0x38, u32 *);
  // Nothing of one may be to be seen
  u32 i = 0;
  while (i < n && *first) *first = send(d, lists[i++], *first);
  const u32 *load = load_since(d, from, end);
  return load && !*first && many(d, load, lists + i, n - i, low) ? n : i;
}

// Where the corners of each player's layers began the last time
static u32 lows[4][2];

// Rows for corners AT to TO, in the block IN tells or a later one of its ring:
// the first of them, or NONE. N of them have room there.
static u32 row_take(Rows *r, u32 **in, u32 at, u32 to, u32 *n) {
  for (;; *in = &r->block[**in].next) {
    if (**in == NONE) {
      if (r->blocks == r->most) return NONE;
      r->block[r->blocks] = (__typeof__(r->block[0])){0, 0, 0, NONE};
      **in = r->blocks++;
    }
    __typeof__(r->block[0]) *k = &r->block[**in];
    if (!k->high) k->base = base_for(at, at & -(REACH / 2)), k->end = 0;
    if (k->high == DEEP || at < k->base || to - k->base > REACH ||
        (at - k->base) % STEP)
      continue;
    u32 row = k->high, left = DEEP - row, all = (to - at + ROW_SIZE - 1) / ROW_SIZE;
    if (all > left) all = left, to = at + all * ROW_SIZE;
    if (to > k->end) k->end = to;
    k->high += *n = all;
    return **in * DEEP + row;
  }
}

// How many chunks lie between a chunk and the middle of the table
static int ring_of(const Seen *s, const View *v) {
  f32 far = 0;
  for (int i = 0; i < 3; i++) {
    f32 d = (v->low[i] + v->high[i]) * 0.5f - s->middle[i];
    far += d * d;
  }
  int ring = 0;
  while (ring < RINGS - 1 && (ring + 1) * (ring + 1) * 256 <= far) ring++;
  return ring;
}

// Frees the rows of a chunk in one of its chains. The last rows of a block take
// their places. The rows of a chunk stay in their order, so of a chunk that gets
// a place all rows above it move.
static void rows_free(Kept *k, u32 i, int j) {
  Rows *r = &k->rows;
  unsigned short gap[DEEP], from[DEEP], to[DEEP];
  for (u32 row = k->in[i].row[j]; row != NONE;) {
    u32 b = row / DEEP, end = b * DEEP + r->block[b].high, n = 0, g = 0;
    for (; row != NONE && row >= b * DEEP; row = r->next[row]) gap[n++] = row;
    u32 kept = end - n;
    r->block[b].high -= n;
    while (g < n && gap[g] >= kept) g++;
    while (g < n) {
      u32 c = r->of[--end];
      if (c == i) continue;
      unsigned short *link = &k->in[c].row[j];
      while (*link != end) link = &r->next[*link];
      // One place for each of its rows beyond the new end, all of them now
      u32 first = g, rows = 0, at;
      for (at = end; at != NONE && at >= kept; at = r->next[at])
        g++, r->of[at] = i;
      for (at = end; at != NONE && at > gap[g - 1]; at = r->next[at])
        from[rows++] = at;
      for (u32 x = 0, own = g - first; x < rows; x++) {
        to[x] = first < g && (own == rows || gap[first] > from[own])
                    ? gap[first++]
                    : from[own++];
        *link = to[x], link = &r->next[to[x]], r->of[to[x]] = c;
      }
      *link = at;
      while (rows--) {
        const f64 *a = (const f64 *)r->row[from[rows]];
        f64 *t = (f64 *)r->row[to[rows]];
        t[0] = a[0], t[1] = a[1];
      }
    }
  }
}

static void take_out(Kept *k, u32 i) {
  In *in = &k->in[i];
  for (int j = 0; j < 2; j++) rows_free(k, i, j);
  k->bits[in->entry >> 5] &= ~(1u << (in->entry & 31));
  In *last = &k->in[--k->n];
  if (in == last) return;
  // Word by word: for the whole the compiler would call memcpy
  for (u32 j = 0; j < sizeof *in / 4; j++)
    ((volatile u32 *)in)[j] = ((u32 *)last)[j];
  k->at[in->entry] = i;
  for (int j = 0; j < 2; j++)
    for (u32 row = in->row[j]; row != NONE; row = k->rows.next[row])
      k->rows.of[row] = i;
}

// What was noted of a list, or 0 if it can't go this way
static Mesh *mesh_of(u32 list, u32 way) {
  int n = number_of(list);
  u32 *corners;
  void *l = n < 0 ? 0 : thing_of(n, &corners);
  if (!l || (u32)n >= MOST_LISTS) return 0;
  Mesh *m = &land_big->meshes_of[n];
  if ((m->list != l || m->vertices != corners || m->mark != way ||
       !m->vertices[2]) &&
      !note(m, list, way, way >> 24 == 0x50)) {
    m->list = 0;
    return 0;
  }
  return m;
}

// In which chain of blocks rows go: of land without and with holes, of water
// near the eye and farther away
enum { WATER_NEAR = 0x1FF, WATER_FAR = 0x2FF };
INLINE int chain_of(u32 sides, u32 holes) { return sides >> 8 ? sides >> 9 : holes; }

// By itself, as land_layer leaves its loop no registers
__attribute__((noinline))
static int put_in(Kept *k, u32 entry, u32 list, u32 way, u32 sides, int ring) {
  Mesh *m = mesh_of(list, way);
  if (!m) return 0;
  if (k->n == MOST_IN) return k->full = NO_MORE, 0;
  In *in = &k->in[k->n];
  *in = (In){list, m->made, m, sides, ring, entry, {NONE, NONE}};
  Rows *r = &k->rows;
  u32 *first = r->first[ring >> k->rough], *block[2] = {first, first + 1};
  f32 x = m->place[0], y = m->place[1], z = m->place[2];
  for (Walk w = {m, sides}; next_rows(&w);)
    for (u32 at = w.at, n, j = chain_of(sides, w.holes); at < w.to; at += n * ROW_SIZE) {
      u32 row = row_take(r, &block[j], at, w.to, &n), last = row + n;
      if (row == NONE)
        return k->full = NO_BLOCK, k->at[entry] = k->n++, take_out(k, k->n - 1), 0;
      // From one whole row to the next its number grows by the same
      f32 number = row_from(at, w.to - at > ROW_SIZE ? at + ROW_SIZE : w.to,
                            r->block[*block[j]].base),
          step = CORNER == 12 ? ROW : ROW * 16, (*t)[4] = r->row + row;
      u32 before = in->row[j], of = k->n;
      for (; row < last; before = row++, t++, number += step) {
        t[0][0] = x, t[0][1] = y, t[0][2] = z, t[0][3] = number;
        r->next[row] = before, r->of[row] = of;
      }
      in->row[j] = before;
    }
  k->at[entry] = k->n++;
  k->bits[entry >> 5] |= 1u << (entry & 31);
  return 1;
}

// The sides of a chunk the eye can see, as the game chooses them: one that
// looks up if the eye is above the chunk's lower end, and so on
static u32 sides_of(const View *v, const float *e) {
  if (!land_game.sides) return 0xFF;
  return 1 | (v->low[1] <= e[1]) << 1 | (v->high[2] >= e[2]) << 2 |
         (v->low[0] <= e[0]) << 3 | (v->low[2] <= e[2]) << 4 |
         (v->high[0] >= e[0]) << 5 | (v->high[1] >= e[1]) << 6;
}

// CELL is where the eye is, for water, or 0
static u32 sides_in(const int *cell, const View *v) {
  if (!cell) return sides_of(v, land_eye);
  if (!land_game.unit) return WATER_FAR;
  int a = v->at[0] - cell[0], b = v->at[1] - cell[1], c = v->at[2] - cell[2];
  return (u32)a * a + (u32)b * b + (u32)c * c < 0x400 ? WATER_NEAR : WATER_FAR;
}

// Notes the ends of a chunk's box, which belong to it, on both sides of the eye
static void note_ends(Kept *k, const View *v, const f32 *e) {
  for (int i = 0; i < 3; i++) {
    float low = v->low[i], high = v->high[i];
    if (low <= e[i])
      k->from[i] = low > k->from[i] ? low : k->from[i];
    else
      k->before[i] = low < k->before[i] ? low : k->before[i];
    if (high >= e[i])
      k->to[i] = high < k->to[i] ? high : k->to[i];
    else
      k->beyond[i] = high > k->beyond[i] ? high : k->beyond[i];
  }
}

// Whether the eye went past one of them since
static int eye_moved(const Land *of, const Kept *k, const f32 *e) {
  if (of->water)
    return land_game.unit &&
           ((of->cell[0] ^ k->cell[0]) | (of->cell[1] ^ k->cell[1]) |
            (of->cell[2] ^ k->cell[2]));
  if (!land_game.sides) return 0;
  for (int i = 0; i < 3; i++)
    if (!(e[i] >= k->from[i] && e[i] < k->before[i] && e[i] <= k->to[i] &&
          e[i] > k->beyond[i]))
      return 1;
  return 0;
}

static void no_ends(Kept *k) {
  for (int i = 0; i < 3; i++)
    k->from[i] = k->beyond[i] = -1e9f, k->before[i] = k->to[i] = 1e9f;
}

static void empty(Kept *k) {
  k->n = 0;
  no_ends(k);
  for (u32 i = 0; i < MOST_VIEWS / 32; i++) k->bits[i] = 0;
  k->rows.blocks = 0;
  for (u32 i = 0; i < RINGS; i++)
    k->rows.first[i][0] = k->rows.first[i][1] = NONE;
}

// The last of the first N chunks whose list is no longer the one its rows were
// made of, as its number + 1, or 0. The lists may have been freed since, so
// their own memory is only read when the game's table still has them; the lock is
// held from here until the rows are drawn.
static u32 last_gone(const Kept *k, u32 n) {
  const Mesh *notes = land_big->meshes_of;
  const short *numbers = *(short **)(land_object + land_game.list_of);
  for (const In *in = k->in + n; n; n--) {
    const Mesh *m = (--in)->mesh;
    int j = numbers[in->list];
    u32 *corners;
    if (j < 0 || m != &notes[j] || m->made != in->made) break;
    void *l = thing_of(j, &corners);
    if (!l || l != m->list || corners != m->vertices || !corners[2]) break;
  }
  return n;
}

// Whether nothing changed since a set was brought up to date. It may be drawn
// again while the GPU still reads it.
static int is_current(const Land *of, Kept *k, const Seen *s, u32 way) {
  if (!k->fence || k->way != way || !same_key(&k->key, &s->key) ||
      k->laid != s->laid || eye_moved(of, k, land_eye))
    return 0;
  for (u32 w = 0; w < MOST_VIEWS / 32; w++)
    if (of->bits[w] != k->bits[w]) return 0;
  return !last_gone(k, k->n);
}

// The corners of a chunk that are to be seen
static u32 length_of(const In *in) {
  const Mesh *m = in->mesh;
  u32 n = 0;
  for (u32 p = 0; p < m->parts; p++)
    if (in->sides >> m->part[p].side & 1) n += m->part[p].count;
  return n;
}

// The next set of rows, brought up to date, or 0
static Kept *up_to_date(u32 *d, Land *of, const Seen *s, const View *table,
                        u32 lists, u32 way) {
  u32 fence = AT(0x2B1C, u32), done = of->done;
  const int *cell = of->water ? of->cell : 0;
  Kept *k = &of->copy[of->last];
  if (is_current(of, k, s, way)) return k;
  // The newest one the GPU is done with lacks the fewest changes
  k = 0;
  for (Kept *c = of->copy; c < of->copy + COPIES; c++)
    if (fence - c->fence >= fence - done &&
        (!k || fence - c->fence < fence - k->fence))
      k = c;
  if (!k) return 0;
  if (!k->rows.row) {
    u32 most = cell ? BLOCKS / 3 : BLOCKS;
    f32 (*m)[4] = land_physical(sizeof *m * most * DEEP, 0xB2800000);
    if (!m) return 0;
    k->rows.row = m, k->rows.most = most;
  }
  // With so much less in view there may be room for all rings again
  int finer = k->rough && of->n < k->tight / 2,
      anew = finer || !same_key(&k->key, &s->key) || k->way != way;
  // What was drawn by another set or got new corners since
  if (!anew)
    for (u32 i = k->n; (i = last_gone(k, i));) take_out(k, --i);
  if (!anew && (k->laid != s->laid || eye_moved(of, k, land_eye))) {
    no_ends(k);
    for (u32 i = k->n; i--;) {
      const View *v = table + k->in[i].entry;
      int off = ring_of(s, v) - k->in[i].ring;
      // Not each time one is a little nearer or farther
      if (k->in[i].sides != sides_in(cell, v) || off < -1 || off > 1 ||
          land_game.layers * v->chunk + lists != k->in[i].list)
        take_out(k, i);
      else
        note_ends(k, v, land_eye);
    }
  }
  k->way = 0;
  for (;;) {
    if (anew) {
      if (finer || !same_key(&k->key, &s->key)) finer = k->rough = 0;
      empty(k);
      k->key = s->key, k->full = 0;
    }
    int ok = 1;
    for (u32 w = 0; w < MOST_VIEWS / 32 && ok; w++)
      for (u32 b = of->bits[w] ^ k->bits[w]; b && ok; b &= b - 1) {
        u32 j = 31 - __builtin_clz(b & -b), e = w * 32 + j;
        if (k->bits[w] >> j & 1)
          take_out(k, k->at[e]);
        else if (!put_in(k, e, land_game.layers * table[e].chunk + lists, way,
                         sides_in(cell, table + e),
                         ring_of(s, table + e)))
          ok = 0, of->bad = k->full ? 0 : e + 1;
        else
          note_ends(k, table + e, land_eye);
      }
    if (ok) break;
    if (of->bad) return 0;
    if (anew && (k->full == NO_MORE || 1 << k->rough == RINGS)) {
      of->most = k->n + 1, of->key = s->key, of->laid = s->laid;
      return 0;
    }
    // Fewer rings need fewer blocks, but there may just be empty ones
    if (anew && !k->rough++) k->tight = k->n;
    anew = 1;
  }
  k->laid = s->laid, k->way = way, k->least[0] = k->least[1] = NONE;
  for (int j = 0; j < 3; j++) k->cell[j] = of->cell[j];
  for (u32 i = 0, least[2] = {~0u, ~0u}; i < k->n; i++) {
    u32 n = length_of(&k->in[i]), j = chain_of(k->in[i].sides, 0);
    if (n && n < least[j]) least[j] = n, k->least[j] = i;
  }
  return k;
}

static void draw_block(u32 *d, const Rows *r, u32 b, u32 from, u32 to) {
  if (from < to)
    draw_rows(d, (const f32 (*)[4])r->row + b * DEEP + from, to - from,
              r->block[b].base, r->block[b].end);
}

// The water in one chain without that of the chunk BUT, which was sent before:
// seen through itself it would look different
static void draw_water(u32 *d, const Kept *k, int j, const In *but) {
  const Rows *r = &k->rows;
  for (u32 i = 0; i < RINGS; i++)
    for (u32 b = r->first[i][j]; b != NONE; b = r->block[b].next) {
      u32 end = r->block[b].high;
      for (u32 row = but->row[j]; row != NONE; row = r->next[row])
        if (row / DEEP == b)
          draw_block(d, r, b, row % DEEP + 1, end), end = row % DEEP;
      draw_block(d, r, b, 0, end);
    }
}

static void draw_land(u32 *d, const Kept *k) {
  // What is near hides what is farther away, with holes or without
  const Rows *r = &k->rows;
  for (u32 i = 0; i < RINGS * 2; i++) {
    u32 b = r->first[i / 2][i & 1];
    if (b == NONE) continue;
    put(d, 0x2202, COLOR_CONTROL & ~(i & 1 ? 0 : ALPHA_TEST));
    for (; b != NONE; b = r->block[b].next) draw_block(d, r, b, 0, r->block[b].high);
  }
  put(d, 0x2202, COLOR_CONTROL);
}

// One of them the game's way, as it brings all other state, and then the rest,
// of land all of them. FIRST is 0 as soon as one was sent. Returns 0 if only
// that one could be sent.
static int draw_kept(u32 *d, Land *of, Kept *k, int j, u32 *first) {
  AT(20, u32) |= 0x80000;
  const u32 *from = room(d), *end = AT(0x38, u32 *);
  const In *least = &k->in[k->least[j]];
  *first = send(d, (Part){least->list, least->sides & 0xFF}, 1);
  const u32 *load = load_since(d, from, end);
  if (*first || !load) return 0;
  Many m = {d, {load[0], load[1], load[2]}, 0};
  if (!possible(&m)) return 0;
  many_begin(&m);
  if (of->water)
    draw_water(d, k, j, least);
  else
    draw_land(d, k);
  many_end(&m);
  // The game waits for this number before it uses the memory again
  u32 now = AT(0x2B1C, u32);
  for (u32 i = 0; i < k->n; i++) k->in[i].mesh->vertices[2] = now;
  k->fence = now, of->last = k - of->copy;
  return 1;
}

static void water_depth(int near) {
  if (land_game.depth) {
    (*land_game.depth)[2] = near ? land_game.depth_a : 0;
    (*land_game.depth)[3] = near ? land_game.depth_b : 0;
  }
  land_offset(land_object, near ? land_game.unit : 0, near ? land_game.factor : 0);
}

// All land or water of a view. CELL is where the eye is, for water. Returns 0 if
// it can't go this way, before anything of it but the first chunk of the land is
// sent.
static int kept_land(u32 *d, u8 *world, View *table, u32 count, u32 player,
                     const u8 *flags, u32 bit, u32 lists, const int *cell) {
  Seen *s = &land_big->seen_by[player];
  Key key_now = key(world, table, count, player);
  if (!AT(0x2B1C, u32) || !same_key(&s->key, &key_now))
    return 0;
  Land **at = &land_of[player][cell != 0], *of = *at;
  if (!of && !(of = *at = land_take(sizeof *of))) return 0;
  // The game draws the water more than once in each picture
  if (!cell || !s->looked) {
    look_again(s, flags);
    // The driver's number can be seen a little before one written behind the
    // draws of a set, so only what was done a picture before counts as free
    of->done = of->read, of->read = *AT(0x2B10, volatile u32 *);
  }
  if ((of->water = cell != 0)) {
    s->looked = 1;
    for (int i = 0; i < 3; i++) of->cell[i] = cell[i];
  }
  if (of->made != s->made || of->bit != bit) {
    for (u32 i = 0; i < MOST_VIEWS / 32; i++) of->bits[i] = 0;
    of->n = 0;
    for (u32 i = 0; i < s->n; i++) {
      u32 e = s->at[i];
      const View *v = table + e;
      if (v->visible && v->chunk != -1 && (flags[v->chunk] & bit) != bit)
        of->bits[e >> 5] |= 1u << (e & 31), of->n++;
    }
    of->made = s->made, of->bit = bit;
  }
  // Rows for this much had no room: not made in vain again for each picture
  if (of->most && of->n >= of->most && of->laid == s->laid &&
      same_key(&of->key, &s->key))
    return 0;
  // Nor while one that can't go this way is in view
  u32 way = (cell ? 0x51A10000 : 0x50A10000) + land_tiles_changed, bad = of->bad - 1;
  if (of->bad && of->bits[bad >> 5] >> (bad & 31) & 1 &&
      !mesh_of(land_game.layers * table[bad].chunk + lists, way))
    return 0;
  of->bad = 0;
  Kept *k = up_to_date(d, of, s, table, lists, way);
  if (!k || (k->least[0] == NONE && k->least[1] == NONE)) return 0;
  u32 first = 1;
  if (!cell) return draw_kept(d, of, k, 0, &first) ? k->n : 0;
  // Of the water's sides one behind the other only the nearest is seen, in any
  // order: the game sends all of it for the depth first
  for (int j = 2; j--;) {
    if (k->least[j] == NONE) continue;
    if (!j) water_depth(1);
    if (draw_kept(d, of, k, j, &first)) continue;
    for (u32 i = 0; i < k->n; i++)
      if (chain_of(k->in[i].sides, 0) == j && (first || i != k->least[j]))
        first = send(d, (Part){k->in[i].list, 0xFF}, first);
  }
  return k->n;
}

// The game holds the lock for each list; held once for all, nobody else can
// change a list in between either
int land_layer(u8 *world, View *table, u32 count, u32 player, u32 bit, u32 layer) {
  land_find_lists();
  land_laid(world, player);
  const u8 *flags = *(u8 **)(world + land_game.flags);
  u32 lists = land_first_list(world) + layer, sent = 0;
  land_lock(LOCK);
  u32 *d = *land_context(land_object), rest = 0, off = 0, n_seen;
  int split = !layer && (land_game.base || COLOR_CONTROL & ALPHA_TEST) &&
              land_tiles_ready(land_object + land_game.textures, d);
  if (split) tiles_known = 1;
  // A later version can leave out chunks of a list of its own
  const u32 *own = (const u32 *)(world + land_game.own);
  int leave = land_game.base || (land_game.own && own[0] != own[1]);
  static const int cell[3];
  if ((split || (land_game.base && layer)) && (land_game.base || !leave) &&
      (sent = kept_land(d, world, table, count, player, flags, bit, lists,
                        layer ? cell : 0))) {
    land_unlock(LOCK);
    return sent;
  }
  if (leave) {
    // The game itself goes through them, in the first version only if there are
    // any
    int any = !land_game.base;
    for (u32 i = 0; i < count; i++)
      if (table[i].visible && table[i].chunk != -1) {
        any |= (flags[table[i].chunk] & bit) != bit;
        land_elsewhere(land_game.layers * table[i].chunk + lists);
      }
    if (land_game.base && any) land_forget();
    land_unlock(LOCK);
    return any ? -1 : 0;
  }
  const unsigned short *at = in_view(world, table, count, player, &n_seen);
  for (u32 i = 0; i < n_seen && sent < 8192; i++) {
    View *v = table + (at ? at[i] : i);
    if (v->visible && v->chunk != -1 && (flags[v->chunk] & bit) != bit)
      land_big->seen_lists[sent++] =
          (Part){land_game.layers * v->chunk + lists, sides_of(v, land_eye)};
  }
  // Going through the sides of all of them costs more than sending them, so land
  // the kept rows can't take goes list by list
  u32 first = 1, i = split ? 0 : together(d, land_big->seen_lists, sent,
                                          &lows[player][layer & 1], &first);
  for (; i < sent; i++) {
    Part of = land_big->seen_lists[i];
    u32 list = of.list, n = split ? solid(list) : 0;
    if (!split || first) {
      first = send(d, of, first);
      continue;
    }
    if (n) {
      if (!off) put(d, 0x2202, COLOR_CONTROL & ~ALPHA_TEST), off = 1;
      if (!fast(d, list, of.sides, 0, n)) n = 0;
    }
    if (n && n == all_lists.lists[number_of(list)]->commands[1].count)
      continue;
    if (rest == 1024)
      test_rest(d, rest, &off), rest = 0;
    land_big->later[rest].of = of, land_big->later[rest++].from = n;
  }
  test_rest(d, rest, &off);
  land_unlock(LOCK);
  return sent;
}

// The water of later versions. X, Y and Z are where the eye is.
u32 land_water(u8 *world, View *table, u32 count, u32 player, u32 bit, int x,
               int y, int z) {
  land_find_lists();
  land_laid(world, player);
  const u8 *flags = *(u8 **)(world + land_game.flags);
  u32 lists = land_first_list(world) + 2, first = 1, sent, n_seen;
  const int cell[] = {x, y, z};
  land_lock(LOCK);
  u32 *d = *land_context(land_object);
  sent = kept_land(d, world, table, count, player, flags, bit, lists, cell);
  if (!sent) {
    const unsigned short *seen = in_view(world, table, count, player, &n_seen);
    for (int near = 0; near < 2; near++) {
      if (near) water_depth(1);
      for (u32 i = 0; i < n_seen; i++) {
        View *v = table + (seen ? seen[i] : i);
        if (!v->visible || v->chunk == -1 || (flags[v->chunk] & bit) == bit ||
            (sides_in(cell, v) == WATER_NEAR) != near)
          continue;
        first = send(d, (Part){land_game.layers * v->chunk + lists, 0xFF}, first);
        sent++;
      }
    }
  }
  land_unlock(LOCK);
  return sent;
}
