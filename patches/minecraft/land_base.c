// What the first version of the game has in another way. It has an object for
// each chunk instead of a table, and a list's commands are recorded in whole:
// they bring the state, the place, the address of the corners and the draw.

#include "land.h"

typedef struct {
  u32 level;
  int at[3];
  u32 unused0[9];
  u8 visible, unused1[19];
  const f64 *box;  // its low and its high end
} Chunk;
_Static_assert(__builtin_offsetof(Chunk, box) == 72, "");

static Table *table_of[4];
u32 land_base_color;  // as the recorded commands set it

static int number_of(const Chunk *c) {
  if (land_game.base == 2)
    return land_chunk(c->at[0], c->at[1], c->at[2], c->level);
  int x = (c->at[0] >> 4) + 40;
  return x < 0 ? -1 : land_chunk(c->at[1], c->at[2], c->level, x);
}

// The table with the chunks as they lie now. Most of the time nothing moved.
static Table *table(u8 *world, u32 player, Chunk **c, u32 n) {
  Table *t = table_of[player];
  if (!t && !(t = table_of[player] = land_take(sizeof *t))) return 0;
  u32 level = ((u32 *)world)[20 + player];
  int all = t->count != n || t->level != level, moved = 0;
  t->count = n, t->level = level;
  for (u32 i = 0; i < n; i++) {
    View *v = &t->view[i];
    const Chunk *o = c[i];
    if (!all && v->at[0] == o->at[0] + 8 && v->at[1] == o->at[1] + 8 &&
        v->at[2] == o->at[2] + 8)
      continue;
    v->chunk = number_of(o), v->visible = o->visible;
    for (int j = 0; j < 3; j++) {
      v->at[j] = o->at[j] + 8;
      v->low[j] = o->box[j], v->high[j] = o->box[3 + j];
    }
    moved = 1;
  }
  // As if the table was laid anew: what is kept of it is looked at again
  if (moved) land_big->seen_by[player].centre[0] ^= 1;
  return t;
}

static Chunk **chunks_of(const u8 *world, u32 player, u32 *n) {
  Chunk ***o = *(Chunk ****)(world + 100 + 4 * player);
  *n = o[1] - o[0];
  return o[0];
}

// VIEWER: the place of the eye and the planes of the view around it. Returns 0
// if the game has to do it.
int land_base_view(u8 *world, const u8 *viewer, u32 player) {
  u32 n;
  Chunk **c = chunks_of(world, player, &n);
  if (!n || n > MOST_BASE || !land_have()) return 0;
  Table *t = table(world, player, c, n);
  if (!t) return 0;
  const f32 **rows = **(const f32 ****)(viewer + 4);
  const f64 *eye = (const f64 *)(viewer + 8);
  f32 planes[6][4];
  for (int i = 0; i < 6; i++) {
    f64 d = rows[i][3];
    for (int j = 0; j < 3; j++) {
      planes[i][j] = rows[i][j];
      d -= rows[i][j] * eye[j];
    }
    planes[i][3] = d;
  }
  land_view(world, t->view, n, player, (const f32 (*)[4])planes);
  for (u32 i = 0; i < n; i++) c[i]->visible = t->view[i].visible;
  return 1;
}

// Whether the game would draw what the table says. It can make its objects
// anew or show others after the chunks were chosen.
static int is_shown(const Table *t, Chunk *const *c, u32 n) {
  if (!t || t->count != n) return 0;
  for (u32 i = 0; i < n; i++)
    if (t->view[i].visible != c[i]->visible) return 0;
  return 1;
}

int land_base_layer(u8 *world, u32 player, u32 layer) {
  u32 n;
  Chunk **c = chunks_of(world, player, &n);
  if (!land_big || layer) return -1;
  if (n <= MOST_BASE && table_of[player] && land_laid(world, player))
    table(world, player, c, n);
  Table *t = table_of[player];
  if (is_shown(t, c, n))
    return land_layer(world, t->view, n, player, 4 << layer, layer);
  // The game draws them itself
  u32 lists = land_first_list(world) + layer;
  land_find_lists();
  land_lock(land_object + land_game.lock);
  for (u32 i = 0; i < n; i++) {
    int k = number_of(c[i]);
    if (k != -1) land_elsewhere(land_game.layers * k + lists);
  }
  land_forget();
  land_unlock(land_object + land_game.lock);
  return -1;
}

u32 *land_base_buffer(u32 k) { return (*(u32 ***)(land_object + 8))[k]; }

// The commands of a list as the game records them, or 0
enum { WORDS = 65 };
static const u32 *words_of(u32 k, const u32 **blocks, u32 *n) {
  const u32 *data = (*(const u32 ***)(land_object + 12))[k];
  const u32 *part = (const u32 *)land_base_buffer(k)[29];
  *blocks = (const u32 *)data[5], *n = (data[6] - data[5]) / 4;
  if (part[0] || part[1] != 1 || (part[2] & 0xFFFFF) != WORDS || !*n) return 0;
  const u32 *w = (const u32 *)((*blocks)[0] & ~3u);
  if (land_where((u32)w) != (part[3] & 0x1FFFFFFF) || w[0] != 0x22080 ||
      w[7] != 0xF4020 || w[24] != 0x2200 || w[26] != 0x12202 ||
      w[47] != 0x548BA || w[58] != 0xC0012201 || (w[60] & 0x3F) != 13)
    return 0;
  return w;
}

int land_base_note(Mesh *m, u32 list, u32 way, int split) {
  int k = (*(short **)(land_object + land_game.list_of))[list];
  const u32 *block, *w;
  u32 blocks;
  if (k < 0 || !(w = words_of(k, &block, &blocks))) return 0;
  u32 at = w[52] & 0x1FFFFFFC, count = w[60] >> 16,
      *b = land_base_buffer(k), solid = 0;
  if (!count || count % 4) return 0;
  // The corners lie behind the commands or at the start of the next block
  u32 *corners = (u32 *)((block[0] & ~3u) + at - land_where(block[0] & ~3u));
  if (blocks > 1 && at == land_where(block[1] & ~3u))
    corners = (u32 *)(block[1] & ~3u);
  else if (at - land_where(block[0] & ~3u) >= 0x100000)
    return 0;
  // Sorted only before its first use, when the GPU can't be reading it yet
  if (split)
    solid = b[2] ? land_solid(corners, count) : land_sort(corners, count, 1, 0);
  if (land_base_color && land_base_color != w[27]) return 0;
  land_base_color = w[27];
  m->end = at + count * CORNER;
  for (int j = 0; j < 3; j++) m->place[j] = ((const f32 *)w)[20 + j];
  m->parts = 1;
  m->part[0].at = at, m->part[0].side = 0;
  m->part[0].count = count, m->part[0].solid = solid;
  m->mark = way;
  land_number(m, b);
  return 1;
}
