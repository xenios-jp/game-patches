// What the parts of the land's code share. The way from the game is in land.S

typedef unsigned char u8;
typedef unsigned int __attribute__((may_alias)) u32;
typedef unsigned long long __attribute__((may_alias)) u64;
typedef float __attribute__((may_alias)) f32;
typedef double __attribute__((may_alias)) f64;
typedef unsigned short __attribute__((may_alias)) u16;
typedef short s16;

// What differs between the versions of the game, set by the patch
extern struct {
  u32 *lists;           // the object with all lists, or where its address is
  u32 behind;           // 1: where its address is
  u32 list_of, lock, textures, texture_size;  // in that object
  u32 first, second;    // two parts of it, only later versions
  u32 flags, centre;    // in the world: a byte for each chunk; where the table
                        // was last laid around a player
  u32 layers;           // lists a chunk has
  u32 empty;            // the flags of a chunk with nothing in any of them
  u32 sides;            // 1: the sides of a chunk are in order of where they look
  u32 made, made_kind;  // new lists of a thread, and what they draw
  float unit, factor;   // for water near the eye: how far it is moved forward
  float **depth;        // and where the shaders take it from, or 0
  float depth_a, depth_b;
  u32 *world;           // where the address of the world being drawn is
  void *call[3];        // land_list, land_offset, land_chunk
  u32 place;            // the constant with the place of the chunk
  u32 base;             // 1: the first version, see land_base.c; 2: the next one,
                        // which has its lists too, but the later corners
  u32 own;              // in the world: chunks the game leaves out, or 0
} land_game;

typedef struct {
  u32 kind;  // 0 a place, 1 a draw
  u32 offset, count;
  u8 side, unused0[3];  // which way all sides of the draw look, 0 any
  u32 sorted[4];  // ours: a mark, and how many corners need no alpha test
  u32 unused1[5];
  float place[4];
} Command;

typedef struct {
  u32 *vertices;
  u32 unused[2];
  Command *commands, *end;
} List;

typedef struct {
  u32 unused;
  int chunk;
  u8 visible, unused1[3];
  f32 low[3], high[3];
  int at[3];
} View;

enum { MOST_VIEWS = 8192, MOST_BASE = 4096, MOST_LISTS = 9000, PARTS = 7 };
// All three worlds: 80 x 80 columns of 16 chunks, then twice 44 x 44
enum { MOST_CHUNKS = 16 * (80 * 80 + 2 * 44 * 44) };

// Which chunks a player sees. The game goes through its whole table for this,
// and again for each layer it draws; the numbers of those in view are kept.
typedef struct {
  View *views;
  u32 count, parts, distance;
} Key;

// Eight chunks of the table above each other, whose flags are 64 bits in a row
typedef struct {
  f32 middle[3];
  u32 first;                 // the number of its lowest chunk
  u64 flags;                 // when DRAWN was made of them
  u8 drawn, there;           // chunks with something in them, and in the table
  unsigned short entry[8];
} Pillar;

typedef struct {
  Key key;
  u32 n, centre[6];
  f32 middle[3];  // where the player was then
  unsigned short at[MOST_VIEWS];
  u8 empty[MOST_VIEWS];  // which of their lists had nothing in them
  f32 low[MOST_VIEWS];   // an end of each box in the table when PILLAR was made
  u32 chunk[MOST_VIEWS];
  u32 made, laid;  // counts up when the list, or the table under it, changes
  u32 looked;      // 1: the flags were looked at again for the water
  u32 pillars, pillars_laid;  // how many, and of which LAID
  Pillar pillar[MOST_VIEWS / 8];
} Seen;

// Many chunks in one draw, see land.c
enum {
  ROW = 64,         // corners a table row stands for
  ROWS = 65535 / ROW,
  OURS = 23,        // a constant the shader doesn't use, see many_begin
  TABLES = 128,
  SHADERS = 8,
  SHADER_WORDS = 384,
};

// What the table needs of a list, kept as long as the list and its corners are
// the same
typedef struct {
  void *list;
  u32 *vertices;  // the third word is the last use
  u32 mark, end;  // the end of its corners
  float place[3];
  u32 made;  // counts up when any of these changes
  u32 parts;
  struct {
    u32 at, count, solid;  // corners; the first ones need no test for holes
    u32 side;
  } part[PARTS];
} Mesh;

// A list to be drawn, and which sides of it, a bit for each
typedef struct {
  u32 list, sides;
} Part;

// The tables a view fills
typedef struct {
  f32 (*row)[4];
  u32 rows, n;
  unsigned short table[TABLES], used[TABLES];
} Fill;

// From one picture to the next only few chunks come into view or leave it. So
// the rows of the land each player sees are kept, one set for each picture the
// GPU may still be busy with, and only the rows of those chunks are written.
enum { COPIES = 3, BLOCKS = 192, DEEP = 255, RINGS = 16, MOST_IN = 4000, NONE = 0xFFFF };
enum { NO_BLOCK = 1, NO_MORE };

typedef struct {
  u32 list, made;
  Mesh *mesh;
  u32 sides;                     // that can be seen, a bit for each
  int ring;
  unsigned short entry, row[2];  // of the table; see chain_of
} In;
_Static_assert(sizeof(In) % 4 == 0, "");

typedef struct {
  f32 (*row)[4];
  unsigned short next[BLOCKS * DEEP];  // of the same chunk, a lower one
  unsigned short of[BLOCKS * DEEP];    // where in IN that chunk is
  // Each block is a draw. All its corners lie within REACH of its base, and its
  // chunks in one of the rings around the eye, whose blocks hang together.
  struct {
    u32 base, end, high, next;
  } block[BLOCKS];
  u32 first[RINGS][2], blocks, most;  // see chain_of
} Rows;

typedef struct {
  u32 fence, n, way, laid;
  u32 least[2];     // the chunk with the fewest corners to be seen, of water
                    // for each chain
  int cell[3];      // of water: where the eye was
  u32 full;         // why not all had room
  u32 rough, tight; // how often the rings were halved for it, and first for how
                    // many chunks
  // Between which ends of the chunks' boxes the eye is: no side comes into view
  // or leaves it from FROM on, before BEFORE, up to TO and beyond BEYOND
  f32 from[3], before[3], to[3], beyond[3];
  Key key;
  u32 bits[MOST_VIEWS / 32];         // the entries of the table that are in
  unsigned short at[MOST_VIEWS];     // where in IN
  In in[MOST_IN];
  Rows rows;
} Kept;

typedef struct {
  u32 made, bit, last;
  u32 read, done;  // the number the GPU was done with, now and a picture before
  // How many entries are to be shown; of how many on the rows had no room, with
  // this key and table, or 0
  u32 n, most, laid;
  Key key;
  u32 water;
  int cell[3];  // of water: where the eye is
  u32 bad;  // the entry whose list can't go this way, and 1, or 0
  u32 bits[MOST_VIEWS / 32];  // the entries to be shown
  Kept copy[COPIES];
} Land;

// Sorting, see land_sort.c: one for the thread that draws and one for the
// thread that builds chunks
typedef struct {
  int x, y, z;
} Point;

typedef struct {
  Point at[4], normal;
} Side;

enum { MOST_SIDES = 2048, HEADS = 1024 };

typedef struct {
  u32 held[MOST_SIDES][12];
  Side sides[MOST_SIDES];
  u16 heads[HEADS], next[MOST_SIDES * 4];
  int kept;
} Room;

// The first version has an object for each chunk instead of a table: the table
// of a player, made from them
typedef struct {
  u32 count, level;
  View view[MOST_BASE];
} Table;

// The large tables, in memory of the game taken once for the first view.
// Without them the game draws its own way
typedef struct {
  Seen seen_by[4];
  Mesh meshes_of[MOST_LISTS];
  Room rooms[2];
  unsigned short heads[2048];  // see pillars
  Fill fill;
  struct {
    Part of;
    u32 from;
  } later[1024];
  Part others[MOST_VIEWS], seen_lists[MOST_VIEWS];
  u32 *used_by[MOST_VIEWS];
} Big;
extern Big *land_big;
void *land_take(u32 size);
int land_have(void);
void land_find_lists(void);
void land_elsewhere(u32 list);
void land_forget(void);
void land_number(Mesh *m, u32 *v);

extern u8 *land_object;

// Bytes of a corner
#define CORNER (land_game.base == 1 ? 12 : 8)
// How far apart the corners of one draw may lie: a row's number has to stay exact
#define REACH (CORNER == 12 ? 0x4000000u : 0x2000000u)

// The first list of the chunks
static inline u32 land_first_list(const u8 *world) {
  if (land_game.base == 1) return 0;
  return *(u32 *)(world + (land_game.base ? 0x90 : 0xBC));
}

extern f32 land_eye[3];  // as the game has it when it chooses the sides

static inline u32 land_where(u32 at) {
  return (((at >> 20) + 512) & 0x1000) + (at & 0x1FFFFFFF);
}

// land_base.c
extern u32 land_base_color;
int land_base_note(Mesh *m, u32 list, u32 way, int split);
u32 *land_base_buffer(u32 k);

void land_lock(void *lock);
void land_unlock(void *lock);
u32 **land_context(void *lists);
u32 land_list(void *lists, u32 list, u32 first, u32 sides);
void land_offset(void *lists, float unit, float factor);
u32 *land_room(u32 *d);

void *land_physical(u32 size, u32 kind);
void *land_pages(u32 size, u32 where, u32 align, u32 how);
void land_tile_and(const u32 *tile, u32 pitch, u32 rows, u32 blocks, u32 *all);

int land_tiles_ready(const void *textures, const u32 *device);
int land_sort(void *vertices, int corners, int first, int builder);
u32 land_solid(const void *vertices, u32 corners);
extern u32 land_tiles_changed;

int land_chunk(int x, int y, int z, int world);
int land_laid(const u8 *world, u32 player);
void land_view(u8 *world, View *v, u32 count, u32 player, const f32 (*planes)[4]);
int land_layer(u8 *world, View *table, u32 count, u32 player, u32 bit, u32 layer);
