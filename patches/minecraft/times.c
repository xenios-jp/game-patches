// The menus and the HUD of the newest version are trees of elements with a
// timeline each. For every picture the game goes through all of them, shown or
// not: it orders the parts of each by a routine for every pair, works out its
// box through two calls for every part, and nearly all stand still. This is the
// same work without the calls. An element whose picture changes, or whose parts
// are out of order, goes the game's way.

typedef unsigned char u8;
typedef unsigned int __attribute__((may_alias)) u32;
typedef float __attribute__((may_alias)) f32;

typedef struct Element Element;

// The class of an element: its routines
typedef struct {
  void* unused0[1];
  void (*tell)(void);
  void (*step)(void);
  void* unused1[12];
  void (*box)(void);
} Class;

typedef struct {
  unsigned short unused[3], pictures;
} Timeline;

struct Element {
  const Class* class;
  u32 flags;
  u32 unused0;
  u32 number;  // the order among the parts
  u32 unused1;
  const Timeline* line;
  u32 unused2;
  f32 width, unused3[2], height, x, y;  // a scale and a place
  u32 unused4[15];
  f32 box[4];
  u8 unused5[96];
  Element* owner;  // what is told of a change
  Element **parts, **end;
  u32 unused6[7];
  int now, next;  // the picture it shows and the one to show
};

_Static_assert(__builtin_offsetof(Element, line) == 20, "");
_Static_assert(__builtin_offsetof(Element, width) == 28, "");
_Static_assert(__builtin_offsetof(Element, y) == 48, "");
_Static_assert(__builtin_offsetof(Element, box) == 112, "");
_Static_assert(__builtin_offsetof(Element, owner) == 224, "");
_Static_assert(__builtin_offsetof(Element, parts) == 228, "");
_Static_assert(__builtin_offsetof(Element, now) == 264, "");

#define FRESH 0x01u     // made or shown anew
#define MOVES 0x02u     // the picture is to be looked at
#define RUNS 0x04u      // goes on by itself
#define JUMPED 0x10u    // was sent to a picture
#define TELLS 0x40u     // its owner wants to know

#define RETURN 0x4E800020u  // a routine that does nothing

typedef void Step(Element* e, u32 on);

// Rounded once, as the game does it
static inline f32 placed(f32 at, f32 scale, f32 place) {
  f32 v;
  asm("fmadds %0, %1, %2, %3" : "=f"(v) : "f"(at), "f"(scale), "f"(place));
  return v;
}

// The routines of the game, see times.S
extern struct {
  void *step, *box, *fresh, *shown;
} times_game;

void times_call(void* routine, void* a, u32 b);
void times_game_step(Element* e, u32 on);


// Whether the parts are in order. The game's way of ordering up to 32 leaves
// them alone then
static inline int in_order(const Element* e) {
  Element *const *p = e->parts, *const *end = e->end;
  if (end - p > 32) return 0;
  if (p == end) return 1;
  u32 before = (*p)->number;
  while (++p != end) {
    u32 number = (*p)->number;
    if (number < before) return 0;
    before = number;
  }
  return 1;
}

static inline int times_stands(const Element* e) {
  return e->next == e->now && in_order(e);
}

// `on`: whether time goes on with this call
void times_step(Element* e, u32 on) {
  u32 flags = e->flags;
  int now = e->now;
  int told = (flags & (JUMPED | RUNS)) == (JUMPED | RUNS);
  if (e->line && flags & MOVES) {
    if (!times_stands(e)) {
      times_game_step(e, on);
      return;
    }
    e->flags = flags & ~JUMPED;
    if (on & 0xFF && flags & RUNS) {
      int n = e->line->pictures, next = now + 1;
      if (n == 1)
        next = 0;
      else
        next %= n;
      e->next = next;
    }
  }
  // A part may take others out when it is told something
  for (u32 i = 0; i < (u32)(e->end - e->parts); i++) {
    Element* p = e->parts[i];
    void* step = p->class->step;
    if (step == times_game.step)
      times_step(p, on);
    else if (*(const u32*)step != RETURN)
      times_call(step, p, on);
    p = e->parts[i];
    f32 b[4];
    if (p->class->box == times_game.box) {
      b[0] = placed(p->box[0], p->width, p->x);
      b[1] = placed(p->box[1], p->width, p->x);
      b[2] = placed(p->box[2], p->height, p->y);
      b[3] = placed(p->box[3], p->height, p->y);
    } else {
      times_call(p->class->box, p, (u32)b);
    }
    if (!i) {
      for (int k = 0; k < 4; k++) e->box[k] = b[k];
    } else {
      if (!(e->box[0] < b[0])) e->box[0] = b[0];
      if (!(e->box[1] > b[1])) e->box[1] = b[1];
      if (!(e->box[2] < b[2])) e->box[2] = b[2];
      if (!(e->box[3] > b[3])) e->box[3] = b[3];
    }
  }
  if (e->flags & FRESH) {
    times_call(times_game.fresh, e, 0);
    e->flags &= ~FRESH;
  }
  if (e->flags & TELLS && e->owner) {
    times_call(e->owner->class->tell, e->owner, 0);
    e->flags &= ~TELLS;
  }
  if (e->now != now || told) times_call(times_game.shown, e, e->now);
  if (!(e->flags & RUNS) && e->next == e->now) e->flags &= ~MOVES;
}
