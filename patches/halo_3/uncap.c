// Halo 3 (4D5307E6, base xex, module hash 19EB90F06A070ED6): "Uncapped frame
// rate", frame pacing and tick interpolation in the way Halo 3 in MCC does them.
// Built for 32-bit big-endian PowerPC as the patch's [code] object "uncap"
// (python3 xenios/compiled.py build halo_3). stubs.S has the hook entry
// points. Guest memory is big-endian, so no byte swapping.
//
// Each piece is named after the MCC function it mirrors.
//
// Retail layout:
//   r13 -> thread block, +0 TLS array: +0x80 game_globals, +0xA8 object
//   headers, +0xBC game_time_globals (+0xC time, +0x14 leftover ticks),
//   +0x2D8 per-user camera blocks.
//   Matrix4x3 = 13 floats: scale, forward[3], left[3], up[3], position[3].

typedef unsigned int u32;
typedef int s32;
typedef unsigned short u16;
typedef short s16;
typedef unsigned char u8;

// Game addresses, found by the patcher ([symbols] in the patch file).
extern char run_engine_frames_throttle[], nt_allocate_virtual_memory[], dbg_print[], ke_delay_execution_thread[], published_state_queue[], render_loop_start[], render_loop_end[], tag_instances[], node_fixup[], object_centre[], transform_point[], object_markers[], matrix_multiply[], player_first_user[], player_facing[], unit_adjust_aim[], facing_axes[], unit_type_slot7[], head_marker_ret[], sight_ret_unit_camera[], sight_ret_observer[], sight_ret_fp_camera[], head_offset_ret[], marker_caller_1[], marker_caller_2[], marker_caller_3[], marker_caller_4[], marker_caller_5[], marker_caller_6[], marker_caller_7[], marker_caller_8[], marker_caller_9[], marker_caller_10[], marker_caller_11[], marker_caller_12[], marker_caller_13[], marker_caller_14[];

// State in the patch's own memory, zero at load (the patcher places .bss).
#define STATE_PTR (&uncap_state)
#define LAST_TB last_tb  // MCC main_time_globals+0x10
#define STARTED uncap_started
// r13 of the thread that is inside uncap_tick_nodes, else 0 (stubs.S near_camera).
#define TICK_R13 tick_r13
volatile u32 last_tb;
volatile u32 uncap_started;
volatile u32 tick_r13;
#define DISABLE_THROTTLE (*(volatile u8*)run_engine_frames_throttle)
#define NT_ALLOCATE_VIRTUAL_MEMORY ((u32)nt_allocate_virtual_memory)
#define DBG_PRINT ((u32)dbg_print)
#define KE_DELAY_EXECUTION_THREAD ((u32)ke_delay_execution_thread)

#ifdef UNCAP_STATS
#define STAT(st, n) ((st)->stats[n]++)
#else
#define STAT(st, n) ((void)0)
#endif

#define MAX_OBJECTS 2048
#define MAX_NODES 255
#define MAX_USERS 4
#define FP_MODELS 2
#define SLOTS 4
#define QUEUE_SLOTS 4
#define MATRIX 13
#define NODE_BYTES (MATRIX * 4)
#define BITMAP_WORDS (MAX_OBJECTS / 32)

// Node storage is one block of MAX_NODES matrices per entry. Entries:
// 0..2047 objects by handle index, then first person (user * 2 + model); the
// output buffers have one more for the four camera matrices.
#define ENTRY_BYTES (MAX_NODES * NODE_BYTES)
#define E_FIRST_PERSON MAX_OBJECTS
#define SLOT_ENTRIES (MAX_OBJECTS + MAX_USERS * FP_MODELS)
#define E_CAMERAS SLOT_ENTRIES
#define OUT_ENTRIES (SLOT_ENTRIES + 1)

#define PUBLISHED_STATE_QUEUE ((u32)published_state_queue)
#define RENDER_LOOP_START ((u32)render_loop_start)
#define RENDER_LOOP_END ((u32)render_loop_end)
#define TAG_INSTANCES ((u32)tag_instances)

#define NODE_FIXUP ((u32)node_fixup)
#define OBJECT_CENTRE ((u32)object_centre)    // object_get_center
#define TRANSFORM_POINT ((u32)transform_point)  // (matrix4x3, point, point out)
#define OBJECT_MARKERS ((u32)object_markers)   // (handle, marker name, markers out, max, 0)
#define MATRIX_MULTIPLY ((u32)matrix_multiply)  // (matrix4x3 a, matrix4x3 b, out)
#define PLAYER_FIRST_USER ((u32)player_first_user)  // (player) -> its first user or -1
#define PLAYER_FACING ((u32)player_facing)    // (player, yaw / pitch, vector out)
#define UNIT_ADJUST_AIM ((u32)unit_adjust_aim)  // (unit, aim in / out, 0)
#define FACING_AXES ((u32)facing_axes)      // (aim, up, forward xy out, left xy out)
#define UNIT_TYPE_SLOT7 ((u32)unit_type_slot7)  // (unit) -> bool

#define MAX_LIGHTS 400
#define LIGHT_WORDS ((MAX_LIGHTS + 31) / 32)
#define LIGHT 10  // words: handle, position, forward, up

#define CAVE2 __attribute__((section(".text.cave2"), noinline))
#define CAVE3 __attribute__((section(".text.cave3"), noinline))
#define CAVE5 __attribute__((section(".text.cave5"), noinline))
#define CAVE6 __attribute__((section(".text.cave6"), noinline))
#define CAVE7 __attribute__((section(".text.cave7"), noinline))
#define CAVE9 __attribute__((section(".text.cave9"), noinline))
#define CAVE10 __attribute__((section(".text.cave10"), noinline))
#ifdef UNCAP_DIAG
#define CAVE2_OR_DIAG __attribute__((section(".text.cave4"), noinline))
#else
#define CAVE2_OR_DIAG CAVE2
#endif

typedef struct {
  u32 valid;
  float matrix[MATRIX];
} Camera;

typedef struct {
  s32 id;
  s32 count;
} FirstPerson;

// MCC snapshot (27410164 bytes per slot), without the fields nothing reads
// (object forward/up). Node matrices are in the node storage; object_count is
// the number of nodes recorded with object_id; object_point is the object's
// position (parent-relative when attached) and its centre; fp_scalar is the
// per-user first-person value MCC keeps after the first-person nodes.
typedef struct {
  u32 valid;
  Camera cameras[MAX_USERS];
  FirstPerson first_person[MAX_USERS * FP_MODELS];
  s32 object_id[MAX_OBJECTS];
  u16 object_count[MAX_OBJECTS];
  float object_point[2][MAX_OBJECTS][3];
  u32 lights[MAX_LIGHTS][LIGHT];
  float fp_scalar[MAX_USERS];
} Snapshot;

// The parts of the scripted camera's command that place it: the field of view, axes
// and position as a matrix, the offset and distance, and the matrix they are in.
typedef struct {
  float view[MATRIX];
  float offset[4];
  float parent[MATRIX];
} ScriptedCamera;

// A consistent view of the ring for a lookup.
typedef struct {
  u8 current, previous, recording, pad;
  float fraction;
  u32 copied[BITMAP_WORDS];
  u32 light_stale[LIGHT_WORDS];
} View;
#define VIEW_WORDS (sizeof(View) / 4)

typedef struct {
  // Main thread: MCC's TLS halo_interpolation block (current, previous,
  // recording, fraction), g_object_copied and the lights' stale bitmap.
  View main;
  View published[QUEUE_SLOTS];  // per published-state queue slot
  View render_view;             // latched by the render thread at acquire
  u32 recorded[BITMAP_WORDS];   // MCC g_object_recorded
  u32 light_recorded[LIGHT_WORDS];
  u32 render_r13;               // thread block of the render thread
  s32 last_game_time;
  u8 ring;  // MCC g_halo_interpolation_ring_index
  u8 render_view_valid;
  u8 marker_force[2];  // marker lookups take blended nodes: main thread, render thread
  u32 nodes_base;  // SLOTS * SLOT_ENTRIES blocks
  u32 out_base;    // 2 * OUT_ENTRIES blocks: main thread, render thread
#ifdef UNCAP_STATS
  u32 print_tb;
  u32 stats[5];  // frames, ticks, render frames, camera+first-person / object blends
#endif
#ifdef UNCAP_DIAG
  // Render model node fetches per 2 s. Rows of 6: fetches by object type 0-5,
  // blended by type 0-5, rejected as copied by type 0-5, then: rejected by
  // state (recording, slot not valid), rejected by id, blended output that
  // differs from the last one, fetches on the render thread, fetches and
  // blends of types 6 and up. Row 4: models skinned from blended / other
  // nodes for bipeds, the same for other types, biped fix-ups that had
  // blended nodes / did not. Row 5: first-person camera blends and how many
  // moved the camera, the same for the observer camera, drawn frames with a
  // tick fraction under 0.34 / over 0.66. Row 6: sight-position origin
  // lookups not blended / blended, the same for the camera-position centre
  // and for the marker lookups that take blended nodes. Row 7: single
  // object nodes blended / not, effect nodes blended / not, first-person
  // nodes blended / not. Row 8: lights blended / not, first-person scalar
  // blended / recorded, antennas moved / drawn. Row 9: lights recorded,
  // muffin matrices rebuilt from a blended node / from the datum's, effect
  // lookups with no node, camera sight positions given the input facing,
  // fresh head offsets.
  u32 diag[60];
#endif
  Snapshot snapshots[SLOTS];
  u32 published_pending;        // a published state the render thread hasn't taken
  float period;                 // the usual time between frames
  float owed;                   // time passed that the game hasn't moved on by yet
  ScriptedCamera scripted[2];   // the scripted camera at the last two ticks
  s32 scripted_time;            // the game time, mode and parent object of the newer one
  u32 scripted_mode;
  u32 scripted_parent;
} State;

State* volatile uncap_state;

static inline u32 L32(u32 a) { return *(volatile u32*)a; }
static inline u16 L16(u32 a) { return *(volatile u16*)a; }
static inline u8 L8(u32 a) { return *(volatile u8*)a; }
static inline u32 tb(void) {
  u32 t;
  __asm__ volatile("mftb %0" : "=r"(t));
  return t;
}

// Registers saved by the stubs: 64-bit slots indexed by register number; the
// low word of each slot holds the 32-bit value.
typedef struct {
  u32 hi, lo;
} Reg;
#define R(regs, n) ((regs)[n].lo)
// A hooked function's stack pointer, from a mid-hook's regs (stubs.S frame).
#define HOOKED_SP 0x200
#define REG_LR 32
#define REG_SCRATCH 37
#define SAVED_F1 0x138  // f1 in a mid-hook's frame, from regs (a double)
#define SAVED_F13 0x198

static __attribute__((noinline)) void copy_words(u32* d, const u32* s, u32 n) {
  while (n--) *d++ = *s++;
}

static __attribute__((noinline)) void zero_words(u32* d, u32 n) {
  while (n--) *d++ = 0;
}

static State* get_state(void) { return *STATE_PTR; }
u32 call_guest(u32 function, u32 a, u32 b, u32 c, u32 d);  // stubs.S: game code from C

static int test_bit(const u32* bitmap, u32 index) {
  return (bitmap[index >> 5] >> (index & 31)) & 1;
}

static u32 tls_global(u32 r13, u32 offset) {
  u32 tls = L32(r13);
  return tls ? L32(tls + offset) : 0;
}

static u32 slot_nodes(const State* st, u32 slot, u32 entry) {
  return st->nodes_base + (slot * SLOT_ENTRIES + entry) * ENTRY_BYTES;
}

static u32 out_nodes(const State* st, u32 r13, u32 entry) {
  return st->out_base + ((r13 == st->render_r13 ? OUT_ENTRIES : 0) + entry) * ENTRY_BYTES;
}

// --- pacing (main_time) --------------------------------------------------------

// Inlined session_is_active test of advance_frame_clock.
static int game_in_progress(u32 r13) {
  u32 g = tls_global(r13, 0x80);
  return g && L8(g + 0xF820) && !L8(g) && L8(g + 1);
}

typedef s32 (*NtAllocateVirtualMemoryFn)(u32*, u32*, u32, u32, u32);

// One allocation (~164 MB of address space; pages are touched only where
// nodes are stored): the state, the snapshot node storage and the two output
// buffers. If it fails the pacing still works and nothing is interpolated.
static void allocate_state(void) {
  u32 state_bytes = (sizeof(State) + 15) & ~15u;
  u32 base = 0;
  u32 size = state_bytes + (SLOTS * SLOT_ENTRIES + 2 * OUT_ENTRIES) * ENTRY_BYTES;
  NtAllocateVirtualMemoryFn alloc = (NtAllocateVirtualMemoryFn)NT_ALLOCATE_VIRTUAL_MEMORY;
  // MEM_COMMIT | MEM_RESERVE | MEM_NOZERO: zeroing 164 MB would touch every
  // page. Only the state needs to start zeroed; node blocks are read only under an id recorded with them.
  if (alloc(&base, &size, 0x00803000, 4, 0) < 0 || !base) {
    return;
  }
  State* st = (State*)base;
  zero_words((u32*)st, state_bytes / 4);
  st->nodes_base = base + state_bytes;
  st->out_base = st->nodes_base + SLOTS * SLOT_ENTRIES * ENTRY_BYTES;
  *STATE_PTR = st;
}

#ifdef UNCAP_DIAG
CAVE2_OR_DIAG static void diag_print(State* st) {
  u32* d = st->diag;
  for (int row = 0; row < 10; ++row, d += 6) {
    ((void (*)(const char*, ...))DBG_PRINT)("uncap d%d %d %d %d %d %d %d\n", row, d[0], d[1], d[2],
                                             d[3], d[4], d[5]);
  }
  zero_words(st->diag, 60);
}
#define DIAG(st, n) ((st)->diag[n]++)
#else
#define DIAG(st, n) ((void)0)
#endif

// Not in MCC. Frames are shown for equally long, but the main loop comes round a
// little early or late, by a fifth of a frame. Moving the game on by just that
// time makes even motion uneven, so it goes by the usual time instead, with what
// that leaves over added little by little. The game is never let further than
// three quarters of a frame from the real time, so a frame that took longer, or a
// new rate, is followed at once and nothing has to be made up for afterwards.
static float even_step(State* st, float dt) {
  float period = st->period == 0.0f ? dt : st->period;
  // One long frame hardly counts towards the usual time.
  period += 0.05f * ((dt < 2.0f * period ? dt : 2.0f * period) - period);
  float step = period + 0.08f * st->owed;
  float owed = st->owed + dt - step;
  float most = 0.75f * period;
  float over = owed > most ? owed - most : owed < -most ? owed + most : 0.0f;
  step += over;
  owed -= over;
  if (step < 0.001f) {
    owed += step - 0.001f;
    step = 0.001f;
  }
  st->period = period;
  st->owed = owed;
  return step;
}

// advance_frame_clock tail (0x820887FC), after the retail function refreshed
// main_time_globals. MCC main_time_update with no frame cap: dt
// from the time base instead of vblanks elapsed / refresh rate, at least 1 ms
// in a game, dt clamped to [0, 10]. Xenia's time base runs at 50 MHz.
float uncap_frame_dt(u32 r13, float retail_dt) {
  // MCC run_engine_frames has no vblank wait: disable_run_engine_frames_throttle
  // is held set every frame.
#ifndef UNCAP_RETAIL_DT
  DISABLE_THROTTLE = 1;
#endif
  if (!STARTED) {
    STARTED = 1;
    LAST_TB = tb();
    allocate_state();
  }
  // Not in MCC, where the main loop runs on and on: wait until the render thread
  // has taken the last frame, asleep, and for no longer than one at 30 fps. Only
  // one state can be drawn at a time, so running on costs a core, which phones
  // have two fast ones of, and keeps every other thread of this one's CPU out.
  State* waiting = get_state();
  static const u32 one_ms[2] = {0xFFFFFFFFu, (u32)-10000};
  u32 now = tb();
  const u32 wait_start = now;
  while (waiting && waiting->render_r13 &&
         ((volatile State*)waiting)->published_pending && now - wait_start < 1650000u) {
    ((s32(*)(u32, u32, const u32*))KE_DELAY_EXECUTION_THREAD)(1, 0, one_ms);
    now = tb();
  }
  if (game_in_progress(r13) && now - LAST_TB < 50000u) {
    ((s32(*)(u32, u32, const u32*))KE_DELAY_EXECUTION_THREAD)(1, 0, one_ms);
    now = tb();
  }
  float dt = (float)(now - LAST_TB) * 2.0e-8f;
  LAST_TB = now;
  if (waiting) dt = even_step(waiting, dt);
#ifdef UNCAP_RETAIL_DT
  dt = retail_dt;  // baseline test builds: retail vblank pacing, counters only
#else
  (void)retail_dt;
#endif
#ifdef UNCAP_STATS
  // Test builds: frames, ticks, render frames and blends every 2 s in the
  // Xenia log (DbgPrint).
  State* st = get_state();
  if (st) {
    STAT(st, 0);
    if (now - st->print_tb > 100000000u) {
      u32* c = st->stats;
      ((void (*)(const char*, ...))DBG_PRINT)("uncap f%d t%d r%d c%d o%d\n", c[0], c[1], c[2],
                                               c[3], c[4]);
      zero_words(c, 5);
      st->print_tb = now;
#ifdef UNCAP_DIAG
      diag_print(st);
#endif
    }
  }
#endif
  return dt > 10.0f ? 10.0f : dt;
}

// --- MCC math --------------------------------------------------------------------

// Matrix to quaternion. m = forward, left, up (3x3, row per axis).
CAVE2 static void quaternion_from_matrix(const float* m, float* q) {
  float m11 = m[4];
  float m22 = m[8];
  float trace = m[0] + m11 + m22;
  float w;
  if (trace <= 0.0f) {
    int i = m11 > m[0] ? 1 : 0;
    if (m22 > m[4 * i]) {
      i = 2;
    }
    int j = i == 2 ? 0 : i + 1;
    int k = i == 0 ? 2 : i - 1;
    float s = __builtin_sqrtf(m[4 * i] - m[4 * j] - m[4 * k] + 1.0f) * 0.5f;
    float r = 0.25f / s;
    q[i] = s;
    q[3] = (m[3 * j + k] - m[3 * k + j]) * r;
    q[j] = (m[3 * j + i] + m[3 * i + j]) * r;
    q[k] = (m[3 * k + i] + m[3 * i + k]) * r;
    w = q[3];
  } else {
    w = __builtin_sqrtf(trace + 1.0f) * 0.5f;
    float r = 0.25f / w;
    q[3] = w;
    q[0] = (m[5] - m[7]) * r;
    q[1] = (m[6] - m[2]) * r;
    q[2] = (m[1] - m[3]) * r;
  }
  if (w < 0.0f) {
    q[3] = -w;
    q[0] = -q[0];
    q[1] = -q[1];
    q[2] = -q[2];
  }
}

// A matrix of scale 1 from its forward and up axes and its position.
CAVE2 static void axes_matrix(const float* f, const float* u, const float* position, float* m) {
  m[0] = 1.0f;
  copy_words((u32*)(m + 1), (const u32*)f, 3);
  m[4] = f[2] * u[1] - u[2] * f[1];
  m[5] = u[2] * f[0] - f[2] * u[0];
  m[6] = f[1] * u[0] - u[1] * f[0];
  copy_words((u32*)(m + 7), (const u32*)u, 3);
  copy_words((u32*)(m + 10), (const u32*)position, 3);
}

// MCC halo_interpolation_lerp_matrix: sign-corrected linear
// quaternion blend, normalise, back to a matrix; scale and position are linear.
CAVE2 static void lerp_matrix(const float* from, const float* to, float t, float* out) {
  float a[4], b[4], q[4];
  quaternion_from_matrix(from + 1, a);
  quaternion_from_matrix(to + 1, b);

  float wb = t;
  float wa = 1.0f - t;
  if (b[0] * a[0] + b[1] * a[1] + b[2] * a[2] + b[3] * a[3] < 0.0f) {
    wb = -t;
  }
  q[0] = a[0] * wa + b[0] * wb;
  q[1] = wb * b[1] + wa * a[1];
  q[2] = wb * b[2] + wa * a[2];
  q[3] = wb * b[3] + wa * a[3];

  float length_squared = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
  if (length_squared <= 0.0f) {
    q[0] = q[1] = q[2] = 0.0f;
    q[3] = 1.0f;
  } else {
    float inverse = 1.0f / __builtin_sqrtf(length_squared);
    for (int i = 0; i < 4; ++i) {
      q[i] *= inverse;
    }
  }

  float x = q[0], y = q[1], z = q[2], w = q[3];
  length_squared = x * x + y * y + z * z + w * w;
  float s = length_squared <= 0.000099999997f ? 0.0f : 2.0f / length_squared;
  float zs = z * s;
  float yy = y * (y * s);
  float xx = x * (x * s);
  float wx = w * (x * s);
  float wy = w * (y * s);
  float xy = x * (y * s);
  float zz = z * zs;
  float wz = w * zs;
  float xz = x * zs;
  float* m = out + 1;
  m[0] = 1.0f - (zz + yy);
  m[3] = xy - wz;
  m[1] = xy + wz;
  m[6] = xz + wy;
  m[5] = y * zs + wx;
  m[2] = xz - wy;
  m[4] = 1.0f - (zz + xx);
  m[7] = y * zs - wx;
  m[8] = 1.0f - (yy + xx);

  out[0] = (1.0f - t) * from[0] + t * to[0];
  out[10] = (1.0f - t) * from[10] + t * to[10];
  out[11] = (1.0f - t) * from[11] + t * to[11];
  out[12] = (1.0f - t) * from[12] + t * to[12];
}

// Blends `count` matrices of entry `entry` between the view's previous and
// current ticks into this thread's output block and returns its address.
// Objects snap per node (the current matrix, unblended) when
// the translation moved 30 world units or more; first person never snaps.
// Blends `count` nodes from `first` and returns the entry's output block.
CAVE2 static u32 blend_nodes(const State* st, const View* view, u32 r13, u32 entry, u32 first,
                             u32 count, int snap) {
  u32 current = slot_nodes(st, view->current, entry);
  u32 previous = slot_nodes(st, view->previous, entry);
  u32 destination = out_nodes(st, r13, entry);
  for (u32 node = first; node < first + count; ++node) {
    const float* c = (const float*)(current + node * NODE_BYTES);
    const float* p = (const float*)(previous + node * NODE_BYTES);
    float* o = (float*)(destination + node * NODE_BYTES);
    float dx = c[10] - p[10];
    float dy = c[11] - p[11];
    float dz = c[12] - p[12];
    if (snap && dy * dy + dx * dx + dz * dz >= 900.0f) {
      copy_words((u32*)o, (const u32*)c, MATRIX);
    } else {
      lerp_matrix(p, c, view->fraction, o);
    }
  }
  return destination;
}

// --- snapshot ring (halo_interpolation) ----------------------------------------

// MCC.
static void clear_snapshot(Snapshot* snapshot) {
  snapshot->valid = 0;
  for (int i = 0; i < MAX_USERS * FP_MODELS; ++i) {
    snapshot->first_person[i].id = -1;
    snapshot->first_person[i].count = 0;
  }
  zero_words((u32*)snapshot->cameras, sizeof(snapshot->cameras) / 4);
}

// Reset (MCC clears the snapshots on a game state load). Clearing every
// object entry is not needed; only the ids need
// it, since a lookup reads nodes only under a matching id.
static __attribute__((noinline)) void reset(State* st) {
  for (int i = 0; i < SLOTS; ++i) {
    zero_words((u32*)st->snapshots[i].object_id, MAX_OBJECTS);
    zero_words((u32*)st->snapshots[i].lights, MAX_LIGHTS * LIGHT);
    clear_snapshot(&st->snapshots[i]);
  }
  zero_words(st->recorded, BITMAP_WORDS);
  zero_words(st->main.copied, BITMAP_WORDS);
  zero_words(st->main.light_stale, LIGHT_WORDS);
  zero_words(st->light_recorded, LIGHT_WORDS);
  st->main.fraction = 0.0f;
  st->main.recording = 0;
  zero_words((u32*)st->published, QUEUE_SLOTS * VIEW_WORDS);
}

// Wrapper pre-hook on run_simulation_ticks 0x820A3918 (MCC game_update): treat game time going backwards (revert, new map) as a game
// state load.
void uncap_ticks_pre(Reg* regs) {
  State* st = get_state();
  u32 gt = tls_global(R(regs, 13), 0xBC);
  if (!st || !gt) return;
  s32 time = (s32)L32(gt + 0xC);
  if (time < st->last_game_time) {
    reset(st);
  }
  st->last_game_time = time;
}

// Wrapper post-hook on run_simulation_ticks: the tick fraction, MCC
// game_time_get_tick_fraction = clamp(leftover_ticks, 0, 1).
void uncap_ticks_post(Reg* regs) {
  State* st = get_state();
  if (!st) return;
  u32 gt = tls_global(R(regs, 13), 0xBC);
  float f = gt ? *(volatile float*)(gt + 0x14) : 0.0f;
  st->main.fraction = f < 0.0f ? 0.0f : (1.0f < f ? 1.0f : f);
}

// Before each game_tick in run_simulation_ticks: rotate the ring.
void uncap_begin_tick(void) {
  State* st = get_state();
  if (!st) return;
  st->main.recording = 1;
  st->ring = (u8)((st->ring + 1) % SLOTS);
  st->main.previous = st->main.current;
  st->main.current = st->ring;
  clear_snapshot(&st->snapshots[st->main.current]);
  zero_words(st->recorded, BITMAP_WORDS);
  zero_words(st->light_recorded, LIGHT_WORDS);
}

// The lights' half of MCC halo_interpolation_end_tick: a light not recorded
// this tick is copied forward once and marked stale, like an object.
CAVE6 static void end_tick_lights(State* st) {
  u32 current = st->main.current, previous = st->main.previous;
  for (u32 index = 0; index < MAX_LIGHTS; ++index) {
    u32 bit = 1u << (index & 31);
    if ((st->light_recorded[index >> 5] | st->main.light_stale[index >> 5]) & bit) {
      continue;
    }
    if (current != previous) {
      copy_words(st->snapshots[current].lights[index], st->snapshots[previous].lights[index],
                 LIGHT);
    }
    st->main.light_stale[index >> 5] |= bit;
  }
}

// After game_tick: MCC halo_interpolation_end_tick. An object not
// recorded this tick is copied forward once from the previous snapshot and
// marked copied, which fails its lookups until it is recorded again.
CAVE3 void uncap_end_tick(void) {
  State* st = get_state();
  if (!st) return;
  u32 current = st->main.current, previous = st->main.previous;
  Snapshot* c = &st->snapshots[current];
  const Snapshot* p = &st->snapshots[previous];
  for (u32 index = 0; index < MAX_OBJECTS; ++index) {
    u32 bit = 1u << (index & 31);
    if ((st->recorded[index >> 5] | st->main.copied[index >> 5]) & bit) {
      continue;
    }
    if (current != previous) {
      s32 id = p->object_id[index];
      u32 count = p->object_count[index];
      c->object_id[index] = id;
      c->object_count[index] = (u16)count;
      // 0 (never recorded) and -1 match no handle: their nodes are never read.
      if (id != 0 && id != -1) {
        copy_words((u32*)slot_nodes(st, current, index),
                   (const u32*)slot_nodes(st, previous, index), count * MATRIX);
        for (int which = 0; which < 2; ++which) {
          copy_words((u32*)c->object_point[which][index],
                     (const u32*)p->object_point[which][index], 3);
        }
      }
    }
    st->main.copied[index >> 5] |= bit;
  }
  end_tick_lights(st);
  st->main.recording = 0;
  c->valid = 1;
  STAT(st, 1);
}

// object_try_and_get: datum for a live handle, 0 otherwise.
static u32 object_datum(u32 tls, u32 handle) {
  if (!tls || handle == 0xFFFFFFFFu) return 0;
  u32 headers = L32(tls + 0xA8);
  if (!headers) return 0;
  u32 entry = L32(headers + 0x44) + 16 * (handle & 0xFFFF);
  if (L16(entry) != (handle >> 16)) return 0;
  return L32(entry + 0xC);
}

static u32 tag_definition(u32 tag_index) {
  return L32(L32(TAG_INSTANCES) + ((tag_index * 8) & 0x7FFF8) + 4);
}

static u32 node_count(u32 datum) {
  u32 count = (u32)(s32)(s16)L16(datum + 0x13A) / NODE_BYTES;
  return count < MAX_NODES ? count : MAX_NODES;
}

// MCC object_record_interpolation_state: objects with a model, or
// with a lens flare / light / effect attachment.
static __attribute__((noinline)) int should_record(u32 datum) {
  u32 definition = tag_definition(L32(datum));
  if (!definition) return 0;
  if (L32(definition + 0x40) != 0xFFFFFFFFu) return 1;
  s32 count = (s32)L32(definition + 0xBC);
  u32 attachment = L32(definition + 0xC0);
  if (!attachment) return 0;
  for (s32 i = 0; i < count; ++i, attachment += 32) {
    u32 group = L32(attachment);
    if (L32(attachment + 12) != 0xFFFFFFFFu &&
        (group == 0x6C656E73 || group == 0x6C696768 || group == 0x65666665)) {
      return 1;
    }
  }
  return 0;
}

// Wrapper post-hook on the per-object node postprocess 0x8231D560 (MCC
// halo_interpolation_record_object).
CAVE3 void uncap_record_object(Reg* regs) {
  State* st = get_state();
  if (!st || !st->main.recording) return;
  u32 handle = R(regs, 3), index = handle & 0xFFFF;
  u32 datum = object_datum(L32(R(regs, 13)), handle);
  if (!datum || !should_record(datum) || index >= MAX_OBJECTS) return;
  u32 current = st->main.current;
  Snapshot* snapshot = &st->snapshots[current];
  if (L32(datum + 4) & 1) {
    snapshot->object_id[index] = -1;
    return;
  }
  u32 count = node_count(datum);
  copy_words((u32*)slot_nodes(st, current, index),
             (const u32*)(datum + (u32)(s32)(s16)L16(datum + 0x13C)), count * MATRIX);
  // MCC object_record_interpolation_state: position and centre.
  copy_words((u32*)snapshot->object_point[0][index], (const u32*)(datum + 0x54), 3);
  call_guest(OBJECT_CENTRE, handle, (u32)snapshot->object_point[1][index], 0, 0);
  snapshot->object_id[index] = (s32)handle;
  snapshot->object_count[index] = (u16)count;
  u32 bit = 1u << (index & 31);
  st->recorded[index >> 5] |= bit;
  st->main.copied[index >> 5] &= ~bit;
}

// Mid-hook at 0x82476890 in the per-user camera parent update 0x82475CE0
//, right after it stores the block flags: r31 = block +
// 0x30 (flags), r15 = user. Records the parent matrix when flag 0x10 is set.
void uncap_record_camera(Reg* regs) {
  State* st = get_state();
  u32 flags = R(regs, 31), user = R(regs, 15);
  if (!st || !(L32(flags) & 0x10) || !st->main.recording || user >= MAX_USERS) return;
  Camera* camera = &st->snapshots[st->main.current].cameras[user];
  copy_words((u32*)camera->matrix, (const u32*)(flags + 0x1178), MATRIX);
  camera->valid = 1;
}

// Mid-hook at 0x82476970, at the end of 0x82475CE0 once the first-person node
// matrices are final: r31 = block + 0x30, r15 = user, r17 = TLS array. Block =
// TLS+0x2D8 + 0x2430 * user + 0x11BC * model; id at +0xD8, node count at
// +0x4A0, nodes at +0x4A4.
void uncap_record_first_person(Reg* regs) {
  State* st = get_state();
  u32 flags = R(regs, 31), user = R(regs, 15);
  u32 blocks = L32(R(regs, 17) + 0x2D8);
  if (!st || !blocks) return;
  u32 user_base = blocks + 0x2430 * user;
  if (flags < user_base + 0x30) return;
  u32 model = (flags - 0x30 - user_base) / 0x11BC;
  if (!st->main.recording || user >= MAX_USERS || model >= FP_MODELS) return;
  u32 k = user * FP_MODELS + model;
  u32 count = L32(flags + 0x470);
  if (count > MAX_NODES) count = MAX_NODES;
  u32 current = st->main.current;
  copy_words((u32*)slot_nodes(st, current, E_FIRST_PERSON + k), (const u32*)(flags + 0x474),
             count * MATRIX);
  FirstPerson* entry = &st->snapshots[current].first_person[k];
  entry->id = (s32)L32(flags + 0xA8);
  entry->count = (s32)count;
}

// --- lookups ---------------------------------------------------------------------

// The render thread draws the view latched at acquire; every other thread
// uses the main thread's state.
static const View* active_view(const State* st, u32 r13) {
  if (r13 == st->render_r13) {
    return st->render_view_valid ? &st->render_view : 0;
  }
  return &st->main;
}

static void set_reg(Reg* regs, int reg, u32 value) {
  regs[reg].hi = 0;
  regs[reg].lo = value;
}

// Camera mid-hooks; regs_sel = user register << 8 | matrix register (stubs.S):
//   0x82202AF8 in observer_apply_parent 0x82202A50: r4 = parent matrix, r30 =
//     user (MCC observer_apply_interpolated_parent);
//   0x8215354C in the first-person render setup 0x821534C0: r3 = camera parent
//     matrix, r24 = user.
// MCC halo_interpolation_get_camera_matrix: no distance snap.
CAVE2_OR_DIAG void uncap_camera(Reg* regs, u32 regs_sel) {
  State* st = get_state();
  u32 user = R(regs, regs_sel >> 8), r13 = R(regs, 13);
  if (!st || user >= MAX_USERS) return;
  const View* view = active_view(st, r13);
  if (!view) return;
  const Camera* previous = &st->snapshots[view->previous].cameras[user];
  const Camera* current = &st->snapshots[view->current].cameras[user];
  if (previous->valid != current->valid || !current->valid || view->recording) return;
  u32 scratch = out_nodes(st, r13, E_CAMERAS) + NODE_BYTES * user;
#ifdef UNCAP_DIAG
  u32 x = L32(scratch + 40), y = L32(scratch + 44), z = L32(scratch + 48);
#endif
  lerp_matrix(previous->matrix, current->matrix, view->fraction, (float*)scratch);
#ifdef UNCAP_DIAG
  int observer = (regs_sel & 31) == 4;
  DIAG(st, 30 + 2 * observer);
  if (x != L32(scratch + 40) || y != L32(scratch + 44) || z != L32(scratch + 48)) {
    DIAG(st, 31 + 2 * observer);
  }
#endif
  STAT(st, 3);
  set_reg(regs, regs_sel & 31, scratch);
}

// The test every MCC lookup starts with: the view to blend in, or 0 inside a
// tick or until both of its snapshots are complete.
CAVE5 static const View* pair_view(const State* st, u32 r13) {
  const View* view = active_view(st, r13);
  if (!view || view->recording || !st->snapshots[view->current].valid ||
      !st->snapshots[view->previous].valid) {
    return 0;
  }
  return view;
}

// MCC halo_interpolation_object_valid: the view to blend an
// object in, or 0 when it has no pair of recorded poses (recording, a slot
// not valid, an object carried forward unrecorded, or a different object in
// either slot).
CAVE3 static const View* object_view(const State* st, u32 r13, u32 handle) {
  u32 index = handle & 0xFFFF;
  const View* view = pair_view(st, r13);
  if (!view || index >= MAX_OBJECTS || test_bit(view->copied, index) ||
      (u32)st->snapshots[view->previous].object_id[index] != handle ||
      (u32)st->snapshots[view->current].object_id[index] != handle) {
    return 0;
  }
  return view;
}

// MCC halo_interpolation_get_object_all_nodes: the blended nodes
// of an object, or 0.
CAVE2 static u32 object_nodes(const State* st, u32 r13, u32 handle, u32 datum) {
  const View* view = object_view(st, r13, handle);
  return view ? blend_nodes(st, view, r13, handle & 0xFFFF, 0, node_count(datum), 1) : 0;
}

// MCC halo_interpolation_get_object_node (through):
// one blended node of an object, or 0.
CAVE5 static u32 object_node(const State* st, u32 r13, u32 handle, u32 node) {
  const View* view = object_view(st, r13, handle);
  u32 index = handle & 0xFFFF;
  if (!view || node >= st->snapshots[view->current].object_count[index] ||
      node >= st->snapshots[view->previous].object_count[index]) {
    return 0;
  }
  return blend_nodes(st, view, r13, index, node, 1, 1) + node * NODE_BYTES;
}

// The blended position (which = 0) or centre (1) of a valid object, as MCC
// object_get_origin_interpolated and
// halo_interpolation_get_object_center compute it: nothing when
// the two poses are 30 world units or more apart.
CAVE3 static int blend_point(const State* st, const View* view, u32 which, u32 index,
                             float* out) {
  const float* c = st->snapshots[view->current].object_point[which][index];
  const float* p = st->snapshots[view->previous].object_point[which][index];
  float dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2];
  if (!((dy * dy + dx * dx) + dz * dz < 900.0f)) return 0;
  float t = view->fraction, s = 1.0f - t;
  for (int i = 0; i < 3; ++i) out[i] = c[i] * t + p[i] * s;
  return 1;
}

// Wrapper post-hook on the call to object_get_origin 0x8209A080 at 0x8209AA00
// in the biped sight position 0x8209A938 (which calls
// object_get_origin_interpolated there): r3 = handle, r4 = point
// out. This is where an on-foot first-person camera gets its position. The
// blended position, through the blended node of the parent when attached.
CAVE3 void uncap_origin(Reg* regs) {
  State* st = get_state();
  u32 handle = R(regs, 3), out = R(regs, 4), r13 = R(regs, 13);
  if (!st) return;
  u32 tls = L32(r13);
  u32 datum = object_datum(tls, handle);
  if (!datum) return;
  float point[3];
  const View* view = object_view(st, r13, handle);
  int blended = view && blend_point(st, view, 0, handle & 0xFFFF, point);
#ifdef UNCAP_DIAG
  DIAG(st, 36 + blended);
#endif
  u32 parent = L32(datum + 0x10);
  if (parent == 0xFFFFFFFFu) {
    if (blended) copy_words((u32*)out, (const u32*)point, 3);
    return;
  }
  u32 parent_datum = object_datum(tls, parent);
  if (!parent_datum) return;
  u32 nodes = object_nodes(st, r13, parent, parent_datum);
  if (!blended && !nodes) return;
  if (!blended) copy_words((u32*)point, (const u32*)(datum + 0x54), 3);
  if (!nodes) nodes = parent_datum + (u32)(s32)(s16)L16(parent_datum + 0x13C);
  call_guest(TRANSFORM_POINT, nodes + NODE_BYTES * (u32)(s32)(signed char)L8(datum + 0x14),
             (u32)point, out, 0);
}

// Wrapper post-hook on the call to object_get_center 0x8209FCB8 at 0x8209A7E4
// in unit_get_camera_position 0x8209A6A8 (which calls
// halo_interpolation_get_object_center there): r3 = handle, r4 =
// point out.
CAVE3 void uncap_centre(Reg* regs) {
  State* st = get_state();
  u32 handle = R(regs, 3);
  if (!st) return;
  const View* view = object_view(st, R(regs, 13), handle);
  int blended = view && blend_point(st, view, 1, handle & 0xFFFF, (float*)R(regs, 4));
  (void)blended;
#ifdef UNCAP_DIAG
  DIAG(st, 38 + blended);
#endif
}

// Mid-hook at 0x820FD014 in object_get_markers 0x820FCF30,
// once r6 = the datum's nodes (r11 = datum, r26 = handle). MCC gave the
// function a flag for blended nodes, set at some call sites; here those
// sites are recognised by the return address the function saved.
CAVE3 void uncap_marker_nodes(Reg* regs) {
  static const u32 callers[] = {
      // unit_get_camera_position 0x8209A6A8: the four lookups.
      (u32)marker_caller_1, (u32)marker_caller_2, (u32)marker_caller_3, (u32)marker_caller_4,
      // 0x82165998 and 0x82334D00.
      (u32)marker_caller_5, (u32)marker_caller_6,
      // Callers of the head marker helper 0x820ADEF0 that are MCC's blended
      // variant; its
      // other callers are MCC's plain.
      (u32)marker_caller_7, (u32)marker_caller_8, (u32)marker_caller_9, (u32)marker_caller_10, (u32)marker_caller_11, (u32)marker_caller_12, (u32)marker_caller_13,
      (u32)marker_caller_14,
  };
  State* st = get_state();
  if (!st) return;
  u32 r13 = R(regs, 13);
  if (!st->marker_force[r13 == st->render_r13]) {
    // The function's frame is 176 bytes; its entry saved LR at -8 from there.
    // The helper's frame is 208 bytes, with its LR saved the same way.
    u32 frame = (u32)regs + HOOKED_SP + 176;
    u32 lr = L32(frame - 8);
    if (lr == (u32)head_marker_ret) lr = L32(frame + 208 - 8);
    u32 i = 0;
    while (callers[i] != lr) {
      if (++i == sizeof(callers) / 4) return;
    }
  }
  u32 handle = R(regs, 26), datum = R(regs, 11);
  if (object_datum(L32(r13), handle) != datum) return;
  u32 nodes = object_nodes(st, r13, handle, datum);
#ifdef UNCAP_DIAG
  DIAG(st, 40 + (nodes != 0));
#endif
  if (nodes) set_reg(regs, 6, nodes);
}

// Node pointer mid-hooks, for code that reads one node (or the whole array)
// straight from an object's datum where MCC calls
// halo_interpolation_get_object_node (or ..._all_nodes). sel =
// pointer register | handle register << 5 | 0x400 when the handle is the word
// at 4 from that register | 0x800 for the whole array:
//   0x82345884 biped sight position, head offset 0x823456F8;
//   0x8229650C orbiting camera 0x822964A8;
//   0x822979F8, 0x82297AB0 dead camera 0x822978E0;
//   0x82165AF8 the node copy in 0x82165998;
//   0x82153818 the unit's nodes for the first-person body in 0x821534C0
//    .
CAVE5 void uncap_node(Reg* regs, u32 sel) {
  State* st = get_state();
  if (!st) return;
  u32 r13 = R(regs, 13), handle = R(regs, (sel >> 5) & 31);
  if (sel & 0x400) handle = L32(handle + 4);
  u32 datum = object_datum(L32(r13), handle);
  if (!datum) return;
  u32 offset = R(regs, sel & 31) - (datum + (u32)(s32)(s16)L16(datum + 0x13C));
  u32 nodes = 0;
  if (!(offset % NODE_BYTES)) {
    nodes = sel & 0x800 ? (offset ? 0 : object_nodes(st, r13, handle, datum))
                        : object_node(st, r13, handle, offset / NODE_BYTES);
  }
#ifdef UNCAP_DIAG
  DIAG(st, 42 + !nodes);
#endif
  if (nodes) set_reg(regs, sel & 31, nodes);
}

// Mid-hook at 0x8223B0D4 and 0x8223B150 in the effect node matrix 0x8223AFA0
// (which calls): r11 = the object's header
// entry, r9 = the header entries, r7 = node. The code goes on to load the
// datum and add its node offset and r10 = node * 52 to it; r10 is replaced
// by the distance from the datum's nodes to the blended node.
CAVE5 void uncap_effect_node(Reg* regs) {
  State* st = get_state();
  if (!st) return;
  u32 entry = R(regs, 11);
  u32 handle = (u32)L16(entry) << 16 | ((entry - R(regs, 9)) >> 4);
  u32 datum = L32(entry + 0xC);
  s32 node = (s16)R(regs, 7);
  u32 nodes = node >= 0 && datum && handle >> 16 ? object_node(st, R(regs, 13), handle, (u32)node)
                                                 : 0;
#ifdef UNCAP_DIAG
  DIAG(st, 44 + !nodes);
  if (node < 0) DIAG(st, 57);
#endif
  if (!nodes) return;
  long long distance = (long long)nodes - (long long)datum - (s16)L16(datum + 0x13C);
  regs[10].hi = (u32)(distance >> 32);
  regs[10].lo = (u32)distance;
}

// --- head offset of the first-person camera -------------------------------------
//
// MCC gave the biped sight position (retail 0x8209A938) a ninth
// argument, set only by the first-person camera update (MCC,
// retail 0x8212AF98). With it the head offset uses the player's input facing
// instead of the unit's aim of the last tick, takes a freshly computed offset
// instead of the one the tick stored in the unit, and
// leaves out the sideways term for some unit types. Retail has one call chain
// for that case, recognised by the return addresses saved in the frames of
// 0x8209A938 (432 bytes), unit_get_camera_position 0x8209A6A8 (256) and the
// observer's 0x822026E8.
CAVE10 static int camera_sight(u32 frame) {
  return L32(frame + 424) == (u32)sight_ret_unit_camera && L32(frame + 432 + 248) == (u32)sight_ret_observer &&
         L32(frame + 432 + 256 + 424) == (u32)sight_ret_fp_camera;
}

// The same from inside the head offset 0x823456F8 (frame 224), called from
// the sight position at 0x8209ACF0.
CAVE10 static int camera_head_offset(u32 frame) {
  return L32(frame + 216) == (u32)head_offset_ret && camera_sight(frame + 224);
}

// MCC's player facing (unit, aim): the facing of the user playing the
// unit, from the look angles of this frame. Retail has both inlined (the
// camera update does it at 0x8212B0EC).
CAVE10 static void input_facing(u32 r13, u32 datum, u32* aim) {
  u32 player = L32(datum + 380);
  if (player == 0xFFFFFFFFu) return;
  u32 user = call_guest(PLAYER_FIRST_USER, player, 0, 0, 0);
  if (user >= MAX_USERS) return;
  u32 tls = L32(r13);
  call_guest(PLAYER_FACING, L32(L32(tls + 216) + 184 + 4 * user),
             L32(tls + 120) + 972 + 108 * user, (u32)aim, 0);
}

// Mid-hook at 0x8209AC68 in the sight position, on the store of the last word
// of the aim vector it copied from the unit (sp + 96; r11 = z, r30 = datum).
CAVE10 void uncap_sight_aim(Reg* regs) {
  u32 sp = (u32)regs + HOOKED_SP;
  if (!camera_sight(sp)) return;
  u32 aim[3];
  aim[0] = L32(sp + 96);
  aim[1] = L32(sp + 100);
  aim[2] = R(regs, 11);
  input_facing(R(regs, 13), R(regs, 30), aim);
  copy_words((u32*)(sp + 96), aim, 2);
  set_reg(regs, 11, aim[2]);
#ifdef UNCAP_DIAG
  State* st = get_state();
  if (st) DIAG(st, 58);
#endif
}

// Mid-hook at 0x8234582C in the head offset, after r10 = the offset stored
// in the unit (r23 = unit, r28 = datum): r10 = a fresh offset (as MCC
// does with its flag set), built in the three words of the frame the
// code is about to copy the offset to. The head marker (from blended nodes)
// relative to the blended root node, in the axes of the input facing.
CAVE10 void uncap_head_offset(Reg* regs) {
  u32 sp = (u32)regs + HOOKED_SP;
  if (!camera_head_offset(sp)) return;
  State* st = get_state();
  u32 r13 = R(regs, 13), unit = R(regs, 23), datum = R(regs, 28);
  float* fresh = (float*)(sp + 104);
  set_reg(regs, 10, (u32)fresh);
  zero_words((u32*)fresh, 3);
  if (L32(datum + 380) == 0xFFFFFFFFu) return;
  float marker[28], forward[2], left[2];
  u32 aim[3];
  u8 unused;
  u8* force = st ? &st->marker_force[r13 == st->render_r13] : &unused;
  *force = 1;
  if (!(call_guest(OBJECT_MARKERS, unit, 204, (u32)marker, 1) & 0xFFFF)) {
    call_guest(OBJECT_MARKERS, unit, 157, (u32)marker, 1);
  }
  *force = 0;
  u32 node = st ? object_node(st, r13, unit, 0) : 0;
#ifdef UNCAP_DIAG
  if (st) DIAG(st, 59);
#endif
  if (!node) node = datum + (u32)(s32)(s16)L16(datum + 0x13C);
  const float* n = (const float*)node;
  float dx = marker[24] - n[10], dy = marker[25] - n[11], dz = marker[26] - n[12];
  copy_words(aim, (const u32*)(datum + 424), 3);
  input_facing(r13, datum, aim);
  call_guest(UNIT_ADJUST_AIM, unit, (u32)aim, 0, 0);
  call_guest(FACING_AXES, (u32)aim, datum + 108, (u32)forward, (u32)left);
  fresh[0] = dx * forward[0] + dy * forward[1];
  fresh[1] = dx * left[0] + dy * left[1];
  fresh[2] = dz;
}

// Mid-hook at 0x823458F0 in the head offset, where f13 = the sideways term:
// MCC adds it for the camera only when the unit type's slot 7 says no.
CAVE10 void uncap_head_sideways(Reg* regs) {
  if (!camera_head_offset((u32)regs + HOOKED_SP)) return;
  if (call_guest(UNIT_TYPE_SLOT7, R(regs, 23), 0, 0, 0) & 0xFF) {
    *(volatile double*)((u32)regs + SAVED_F13) = 0.0;
  }
}

// Mid-hook at 0x822928FC, the end of the scripted camera update 0x82291B40, where
// r11 = the scripted camera's globals (+1 "camera changed", +2 mode) and r31 = the
// command it built for the observer. On a cut MCC empties the snapshot store as its
// reset does, so nothing is blended across the cut. The code then clears the byte.
//
// Not in MCC: the command is blended too. Cutscenes and scripted cameras hold a new
// place for each tick only, so with everything else blended, whatever flies along
// with the camera shook by a tick's travel, such as the Pelican the player rides at
// the start of The Covenant. Mode 4 follows a unit and moves every frame already.
CAVE7 void uncap_scripted_camera(Reg* regs) {
  State* st = get_state();
  if (!st) return;
  u32 globals = R(regs, 11), r13 = R(regs, 13);
  float* command = (float*)R(regs, 31);
  int cut = L8(globals + 1);
  if (cut) reset(st);
  u32 mode = L16(globals + 2), parent = L32((u32)command + 132);
  u32 gt = tls_global(r13, 0xBC);
  s32 time = gt ? (s32)L32(gt + 0xC) : 0, ticks = time - st->scripted_time;
  int same = !cut && mode == st->scripted_mode && parent == st->scripted_parent;
  st->scripted_mode = mode;
  st->scripted_parent = parent;
  st->scripted_time = time;
  if (mode == 4) return;

  ScriptedCamera now, out;
  ScriptedCamera* previous = &st->scripted[0];
  ScriptedCamera* current = &st->scripted[1];
  axes_matrix(command + 11, command + 14, command + 1, now.view);
  now.view[0] = command[10];  // field of view
  copy_words((u32*)now.offset, (const u32*)(command + 4), 3);
  now.offset[3] = command[9];  // distance
  copy_words((u32*)now.parent, (const u32*)(command + 20), MATRIX);
  if (!same || ticks < 0 || ticks > 4) {
    copy_words((u32*)current, (const u32*)&now, sizeof(now) / 4);
    ticks = 1;
  }
  if (ticks) {
    // After a frame of several ticks: where it was about one tick ago.
    for (u32 i = 0; i < sizeof(now) / 4; ++i) {
      float n = ((const float*)&now)[i];
      ((float*)previous)[i] = n + (((const float*)current)[i] - n) / (float)ticks;
    }
  }
  copy_words((u32*)current, (const u32*)&now, sizeof(now) / 4);

  const View* view = pair_view(st, r13);
  if (!view) return;
  const float* p = previous->view;
  const float* c = now.view;
  float dx = c[10] - p[10], dy = c[11] - p[11], dz = c[12] - p[12];
  if (!(dx * dx + dy * dy + dz * dz < 900.0f) ||
      !(c[1] * p[1] + c[2] * p[2] + c[3] * p[3] > 0.5f)) {
    return;
  }
  float t = view->fraction;
  lerp_matrix(p, c, t, out.view);
  command[10] = out.view[0];
  copy_words((u32*)(command + 11), (const u32*)(out.view + 1), 3);
  copy_words((u32*)(command + 14), (const u32*)(out.view + 7), 3);
  copy_words((u32*)(command + 1), (const u32*)(out.view + 10), 3);
  for (int i = 0; i < 4; ++i) {
    float value = previous->offset[i] + (now.offset[i] - previous->offset[i]) * t;
    command[i < 3 ? 4 + i : 9] = value;
  }
  if (L32((u32)command) & 0x100) {
    lerp_matrix(previous->parent, now.parent, t, command + 20);
  }
}

// MCC: unit length, unless the vector is shorter than 0.0001.
CAVE9 static void normalize(float* v) {
  float x = v[0], y = v[1], z = v[2];
  float length = __builtin_sqrtf((x * x + y * y) + z * z);
  if (__builtin_fabsf(length - 0.0f) < 0.0001f) return;
  float scale = 1.0f / length;
  v[0] = x * scale;
  v[1] = y * scale;
  v[2] = z * scale;
}

// MCC on a matrix's forward, left, up: unit forward, up made
// perpendicular to it, left = up x forward.
CAVE9 static void orthonormalize(float* a) {
  normalize(a);
  normalize(a + 6);
  float d = (a[1] * a[7] + a[0] * a[6]) + a[2] * a[8];
  a[6] = a[6] - a[0] * d;
  a[7] = a[7] - a[1] * d;
  a[8] = a[8] - a[2] * d;
  normalize(a + 6);
  a[3] = a[2] * a[7] - a[1] * a[8];
  a[4] = a[8] * a[0] - a[2] * a[6];
  a[5] = a[1] * a[6] - a[7] * a[0];
  normalize(a + 3);
}

// MCC: inverse of a scale, rotation, translation matrix.
CAVE9 static void matrix_inverse(const float* a, float* o) {
  float s = a[0], inverse = 1.0f;
  float x = -a[10], y = -a[11], z = -a[12];
  if (s != 1.0f) {
    if (s < 0.0f) {
      s = s < -0.0001f ? s : -0.0001f;
    } else {
      s = s > 0.0001f ? s : 0.0001f;
    }
    inverse = 1.0f / s;
    x = x * inverse;
    y = y * inverse;
    z = z * inverse;
  }
  o[0] = inverse;
  o[1] = a[1];
  o[5] = a[5];
  o[9] = a[9];
  o[4] = a[2];
  o[2] = a[4];
  o[3] = a[7];
  o[7] = a[3];
  o[6] = a[8];
  o[8] = a[6];
  o[10] = (a[2] * y + a[1] * x) + a[3] * z;
  o[11] = (a[5] * y + a[4] * x) + a[6] * z;
  o[12] = (a[7] * x + a[8] * y) + a[9] * z;
}

// Mid-hooks at 0x8236C2D0 and 0x8236C2F8 in the muffin draw 0x8236C1B0 (as in
// MCC), where `reg` was just pointed at a muffin's two matrices
// (entry + 92, entry + 144; r29 = entry, r23 = the muffin datum, object
// handle at +6280). Retail draws the matrices the tick stored: the first is
// the object's node (entry byte 2) times a local matrix (entry + 40), the
// second hangs off the first. MCC rebuilds both here from the node it gets
// through, blended when it can be: first = node x local, second =
// (old second x inverse(old first)) x first, both orthonormalised. The second
// site is a loop head, entered with r31 = 16 the first time.
CAVE9 void uncap_muffin(Reg* regs, u32 reg) {
  State* st = get_state();
  if (!st || (reg == 30 && R(regs, 31) != 16)) return;
  u32 r13 = R(regs, 13), entry = R(regs, 29), handle = L32(R(regs, 23) + 6280);
  u32 datum = object_datum(L32(r13), handle);
  if (!datum) return;
  u32 node = L8(entry + 2);
  u32 nodes = object_node(st, r13, handle, node);
#ifdef UNCAP_DIAG
  DIAG(st, 55 + !nodes);
#endif
  if (!nodes) nodes = datum + (u32)(s32)(s16)L16(datum + 0x13C) + node * NODE_BYTES;
  float inverse[MATRIX], relative[MATRIX];
  float* out = (float*)(out_nodes(st, r13, E_CAMERAS) + NODE_BYTES * (MAX_USERS + 1));
  matrix_inverse((const float*)(entry + 92), inverse);
  call_guest(MATRIX_MULTIPLY, entry + 144, (u32)inverse, (u32)relative, 0);
  call_guest(MATRIX_MULTIPLY, nodes, entry + 40, (u32)out, 0);
  call_guest(MATRIX_MULTIPLY, (u32)relative, (u32)out, (u32)(out + MATRIX), 0);
  orthonormalize(out + 1);
  orthonormalize(out + MATRIX + 1);
  set_reg(regs, (int)reg, (u32)out);
}

// MCC light record, inlined at the end of. Mid-hook at 0x8210DD58
// in light_update 0x8210DCC8, after the light's position
// update 0x823349B0: r21 = light handle, r30 = light datum (position +0x7C,
// forward +0xA4, up +0xB0). The path is only taken with datum flag 2 set,
// which is MCC's condition for recording.
CAVE6 void uncap_record_light(Reg* regs) {
  State* st = get_state();
  u32 handle = R(regs, 21), index = handle & 0xFFFF, datum = R(regs, 30);
  if (!st || !st->main.recording || index >= MAX_LIGHTS) return;
  u32* light = st->snapshots[st->main.current].lights[index];
  light[0] = handle;
  copy_words(light + 1, (const u32*)(datum + 0x7C), 3);
  copy_words(light + 4, (const u32*)(datum + 0xA4), 6);
  u32 bit = 1u << (index & 31);
  st->light_recorded[index >> 5] |= bit;
  st->main.light_stale[index >> 5] &= ~bit;
#ifdef UNCAP_DIAG
  DIAG(st, 54);
#endif
}

// MCC: scale 1, forward, left = up x forward, up, position.
CAVE6 static void light_matrix(const u32* light, float* m) {
  axes_matrix((const float*)(light + 4), (const float*)(light + 7), (const float*)(light + 1), m);
}

// Mid-hook at 0x8245D658 in the view's light callback 0x8245D5B8 (MCC
// uses halo_interpolation_get_light_matrix there): r3 =
// light handle, r10 = light tag, r5 / r6 = the datum's position / forward,
// read once just after. Lights whose tag has flag 4 are not blended; nothing
// is blended when the light moved 30 world units or more.
CAVE6 void uncap_light(Reg* regs) {
  State* st = get_state();
  u32 r13 = R(regs, 13), handle = R(regs, 3), index = handle & 0xFFFF;
  if (!st || index >= MAX_LIGHTS || (L32(R(regs, 10)) & 4)) return;
  const View* view = pair_view(st, r13);
#ifdef UNCAP_DIAG
  DIAG(st, 49);
#endif
  if (!view || test_bit(view->light_stale, index)) return;
  const u32* c = st->snapshots[view->current].lights[index];
  const u32* p = st->snapshots[view->previous].lights[index];
  if (c[0] != handle || p[0] != handle) return;
  float from[MATRIX], to[MATRIX];
  light_matrix(p, from);
  light_matrix(c, to);
  float dx = to[10] - from[10], dy = to[11] - from[11], dz = to[12] - from[12];
  if (!((dy * dy + dx * dx) + dz * dz < 900.0f)) return;
  float* out = (float*)(out_nodes(st, r13, E_CAMERAS) + NODE_BYTES * MAX_USERS);
  lerp_matrix(from, to, view->fraction, out);
  set_reg(regs, 5, (u32)(out + 10));
  set_reg(regs, 6, (u32)(out + 1));
#ifdef UNCAP_DIAG
  st->diag[49]--;
  DIAG(st, 48);
#endif
}

// MCC records the first-person scalar at the end of the per-user
// first-person update (retail 0x82474FF0), on every path but the
// early return: (s16 at block + 0x23B4) / 8192. Wrapper post-hook on the
// three calls to 0x820D7278 that end those paths: r21 = user, r24 = block.
CAVE7 void uncap_record_scalar(Reg* regs) {
  State* st = get_state();
  u32 user = R(regs, 21);
  if (!st || !st->main.recording || user >= MAX_USERS) return;
  st->snapshots[st->main.current].fp_scalar[user] =
      (float)(s16)L16(R(regs, 24) + 0x23B4) * 0.0001220703125f;
#ifdef UNCAP_DIAG
  DIAG(st, 51);
#endif
}

// Mid-hook at 0x824776CC in 0x82477600, where f1 = the
// scalar converted from the user's block (r31): MCC replaces it with
// halo_interpolation_get_first_person_scalar, which has no key
// and no snap. The stub restores f1 from its frame.
CAVE7 void uncap_scalar(Reg* regs) {
  State* st = get_state();
  u32 r13 = R(regs, 13), blocks = tls_global(r13, 0x2D8);
  if (!st || !blocks) return;
  u32 user = (R(regs, 31) - blocks) / 0x2430;
  const View* view = pair_view(st, r13);
  if (!view || user >= MAX_USERS) return;
  float t = view->fraction;
  float value = (1.0f - t) * st->snapshots[view->previous].fp_scalar[user] +
                t * st->snapshots[view->current].fp_scalar[user];
  *(volatile double*)((u32)regs + SAVED_F1) = value;
#ifdef UNCAP_DIAG
  DIAG(st, 50);
#endif
}

// Wrapper post-hook on the call at 0x82367E8C to the antenna end points
// 0x82367C28: r3 = antenna, r4 / r5 = the two points,
// r6 / r7 = the two tangents. Retail takes the points the tick stored. MCC
// moves both by how far the antenna's marker is from where the tick had it
// (the marker from blended nodes minus the marker from the datum's) and
// computes the second tangent from the moved points.
CAVE7 void uncap_antenna(Reg* regs) {
  State* st = get_state();
  if (!st) return;
  u32 antenna = R(regs, 3);
  float* a = (float*)R(regs, 4);
  float* b = (float*)R(regs, 5);
  float* tangent = (float*)R(regs, 7);
  const float* tag = (const float*)tag_definition(L32(antenna + 8));
  u32 handle = L32(antenna + 12), name = L32((u32)tag);
  float blended[28], raw[28];
  u8* force = &st->marker_force[R(regs, 13) == st->render_r13];
  *force = 1;
  u32 found = call_guest(OBJECT_MARKERS, handle, name, (u32)blended, 1);
  *force = 0;
#ifdef UNCAP_DIAG
  DIAG(st, 53);
#endif
  if (!(found & 0xFFFF) || !(call_guest(OBJECT_MARKERS, handle, name, (u32)raw, 1) & 0xFFFF)) {
    return;
  }
  float k = tag[15] * tag[12];
  const float* direction = (const float*)(antenna + 88);
#ifdef UNCAP_DIAG
  if (blended[24] != raw[24] || blended[25] != raw[25] || blended[26] != raw[26]) DIAG(st, 52);
#endif
  for (int i = 0; i < 3; ++i) {
    float d = blended[24 + i] - raw[24 + i];
    float p = d + a[i], q = d + b[i];
    a[i] = p;
    b[i] = q;
    tangent[i] = (q - (k * direction[i] + p)) * tag[14];
  }
}

// Wrapper post-hook on object_get_render_model_nodes 0x8215ABE8 (as in
// MCC): r3 = handle, r6 = real_matrix4x3** out. Objects with a model
// take the blended nodes.
CAVE2_OR_DIAG void uncap_render_model_nodes(Reg* regs) {
  State* st = get_state();
  u32 handle = R(regs, 3), out = R(regs, 6), r13 = R(regs, 13);
  if (!st) return;
  u32 tls = L32(r13);
  u32 datum = object_datum(tls, handle);
  if (!datum || !out) return;
  u32 definition = tag_definition(L32(datum));
  if (!definition || L32(definition + 0x40) == 0xFFFFFFFFu) return;
#ifdef UNCAP_DIAG
  u32 index = handle & 0xFFFF;
  const View* view = active_view(st, r13);
  u32 type = L8(L32(L32(tls + 0xA8) + 0x44) + 16 * index + 3);
  int high = type > 5;
  DIAG(st, high ? 22 : type);
  if (r13 == st->render_r13) DIAG(st, 21);
  if (!view || view->recording || !st->snapshots[view->current].valid ||
      !st->snapshots[view->previous].valid) {
    DIAG(st, 18);
  } else if (index < MAX_OBJECTS && test_bit(view->copied, index)) {
    if (!high) DIAG(st, 12 + type);
  } else if (index < MAX_OBJECTS && ((u32)st->snapshots[view->previous].object_id[index] != handle ||
                                     (u32)st->snapshots[view->current].object_id[index] != handle)) {
    DIAG(st, 19);
  }
  u32 probe = out_nodes(st, r13, index < MAX_OBJECTS ? index : 0) +
              (node_count(datum) - 1) * NODE_BYTES + 40;
  u32 before = L32(probe);
#endif
  u32 nodes = object_nodes(st, r13, handle, datum);
  if (!nodes) return;
  *(volatile u32*)out = nodes;
#ifdef UNCAP_DIAG
  DIAG(st, high ? 23 : 6 + type);
  if (L32(probe) != before) DIAG(st, 20);
#endif
  STAT(st, 4);
}

// Wrapper post-hook on the tick's node computation 0x8231D8D0 (as in
// MCC): r3 = handle. Retail animates a model's render-only nodes and
// its animation overlays later, while drawing, for objects near a camera
// (0x8215B0E8 from the skinning palette build): it writes them into the
// datum's nodes and skins that frame from them, unblended, once after every
// tick. MCC does all of it here, in the tick, for every object, so the
// recorded poses are complete and every drawn frame is blended. This runs the
// retail routine now; near_camera (stubs.S) makes its camera distance test
// pass at full weight for this call and fail while drawing.
void uncap_tick_nodes(Reg* regs) {
  TICK_R13 = R(regs, 13);
  call_guest(NODE_FIXUP, R(regs, 3), 0, 0, 0);
  TICK_R13 = 0;
}

// Mid-hook at 0x8215B244 in the node fix-up 0x8215B0E8,
// which the skinning palette build calls with the nodes it was given. For a
// biped not fixed up since its pose was computed (datum flag 0x4000 clear)
// retail fixes up the datum's own nodes and returns those; MCC fixes up and
// returns the blended nodes. uncap_tick_nodes normally sets the flag in the
// tick, so this is the fallback for a pose computed some other way. Here
// r20 = handle, r31 = datum, r30 = the datum's nodes (argument and result).
CAVE2_OR_DIAG void uncap_biped_nodes(Reg* regs) {
  State* st = get_state();
  if (!st) return;
  u32 nodes = object_nodes(st, R(regs, 13), R(regs, 20), R(regs, 31));
#ifdef UNCAP_DIAG
  DIAG(st, nodes ? 28 : 29);
#endif
  if (nodes) set_reg(regs, 30, nodes);
}

#ifdef UNCAP_DIAG
// Test builds: wrapper post-hook on the palette build's call to the biped node
// fix-up (0x8215AF1C): which nodes each model is skinned from.
CAVE2_OR_DIAG void uncap_diag_palette(Reg* regs, Reg* after) {
  State* st = get_state();
  if (!st) return;
  u32 r13 = R(regs, 13), index = R(regs, 3) & 0xFFFF;
  u32 type = L8(L32(L32(L32(r13) + 0xA8) + 0x44) + 16 * index + 3);
  int blended = index < MAX_OBJECTS && R(after, 3) == out_nodes(st, r13, index);
  DIAG(st, (type ? 26 : 24) + !blended);
}
#endif

// MCC halo_interpolation_get_first_person_nodes for a pointer
// into a user's first-person model nodes (per-user camera block + 0x4A4 +
// 0x11BC * model + 52 * node): the same node in the blended nodes, or 0. Blends
// that node only, or every node of the model.
CAVE5 static u32 first_person_nodes(const State* st, u32 r13, u32 pointer, int all) {
  u32 blocks = tls_global(r13, 0x2D8);
  if (!blocks || pointer < blocks + 0x4A4) return 0;
  u32 offset = pointer - blocks;
  u32 user = offset / 0x2430, in_user = offset % 0x2430 - 0x4A4;
  u32 model = in_user / 0x11BC, in_nodes = in_user % 0x11BC;
  u32 node = in_nodes / NODE_BYTES;
  if (user >= MAX_USERS || model >= FP_MODELS || in_nodes % NODE_BYTES) return 0;
  u32 id = L32(pointer - in_nodes - 0x4A4 + 0xD8);
  const View* view = pair_view(st, r13);
  if (!view) return 0;
  u32 k = user * FP_MODELS + model;
  const FirstPerson* current = &st->snapshots[view->current].first_person[k];
  const FirstPerson* previous = &st->snapshots[view->previous].first_person[k];
  if ((u32)current->id != id || previous->id != current->id || !current->count ||
      current->count != previous->count || node >= (u32)current->count) {
    return 0;
  }
  return blend_nodes(st, view, r13, E_FIRST_PERSON + k, all ? 0 : node,
                     all ? (u32)current->count : 1, 0) +
         node * NODE_BYTES;
}

// First-person node pointer hooks; sel = pointer register | 0x20 for the
// whole array:
//   0x82477868 the first-person model render, wrapper
//     pre-hook: r8 = the model's nodes;
//   0x82236208, 0x8223B020 one node for an effect or attachment on the
//     first-person model: r4;
//   0x824734E0, 0x82473548 the first-person marker lookup 0x82473418:
//     r9 = the model's nodes.
CAVE5 void uncap_fp_node(Reg* regs, u32 sel) {
  State* st = get_state();
  if (!st) return;
  u32 nodes = first_person_nodes(st, R(regs, 13), R(regs, sel & 31), sel >> 5);
#ifdef UNCAP_DIAG
  if (sel != (8 | 0x20)) DIAG(st, 46 + !nodes);
#endif
  if (!nodes) return;
  set_reg(regs, sel & 31, nodes);
  if (sel == (8 | 0x20)) STAT(st, 3);
}

// Mid-hook at 0x821D59B4 in the published-state queue publish 0x821D5888,
// after the copy and before the slot is marked full: r31 = queue, r27 = queue
// + 16 * write slot. Hands the ring view to the render thread.
void uncap_publish(Reg* regs) {
  State* st = get_state();
  u32 q = R(regs, 31);
  if (!st || q != PUBLISHED_STATE_QUEUE) return;
  u32 slot = (R(regs, 27) - q) >> 4;
  if (slot < QUEUE_SLOTS) {
    copy_words((u32*)&st->published[slot], (const u32*)&st->main, VIEW_WORDS);
    st->published_pending = 1;
  }
}

// Wrapper on the queue acquire 0x821D5A08. The pre-hook notes the read slot.
void uncap_acquire_pre(Reg* regs) {
  u32 q = R(regs, 3);
  s32 count = (s32)L32(q + 0x6C);
  R(regs, REG_SCRATCH) = count > 0 ? (u32)((s32)L32(q + 0x4C) % count) : 0xFFFFFFFFu;
}

// The post-hook latches that slot's view when the render thread loop
// (0x821A8500) took a published state.
CAVE2_OR_DIAG void uncap_acquire_post(Reg* regs, Reg* after) {
  State* st = get_state();
  u32 lr = R(regs, REG_LR);
  if (!st || R(regs, 3) != PUBLISHED_STATE_QUEUE || !R(after, 3) || lr < RENDER_LOOP_START ||
      lr >= RENDER_LOOP_END) {
    return;
  }
  u32 slot = R(regs, REG_SCRATCH);
  st->render_r13 = R(regs, 13);
  st->published_pending = 0;
  st->render_view_valid = 0;
  if (slot < QUEUE_SLOTS) {
    copy_words((u32*)&st->render_view, (const u32*)&st->published[slot], VIEW_WORDS);
    st->render_view_valid = 1;
    STAT(st, 2);
#ifdef UNCAP_DIAG
    if (st->render_view.fraction < 0.34f) DIAG(st, 34);
    if (st->render_view.fraction > 0.66f) DIAG(st, 35);
#endif
  }
}
