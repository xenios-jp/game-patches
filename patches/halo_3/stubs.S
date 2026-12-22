// Hook entry points for uncap.c. Guest code runs in 64-bit mode while the C is
// 32-bit SysV code, so every stub saves full 64-bit GPRs (the C would keep only
// the low halves of r14-r31) and gives callees a 0x100-byte pad above their
// stack pointer. Frame (0x300 bytes):
//   0x000-0x0FF pad for callee linkage writes
//   0x100       REGS: 38 x 8 (r0-r31, 32 LR, 33 CTR, 34 CR, 35 XER, 36 unused, 37 scratch)
//   0x230       f0-f13
//   0x2A0-0x2FF untouched (overlaps the save area of advance_frame_clock's
//               epilogue in clock_tail)
//
// The game was built with link-time code generation, so a caller may keep
// values in volatile registers across a call to a callee known not to touch
// them (update_engine_frame keeps r7 across frame_clock_requires_vblank). Every
// hook therefore returns with all registers as the original code left them:
// only what a hook edits on purpose differs.

#define FRAME 0x300
#define REGS 0x100
#define LR_SLOT (REGS + 32 * 8)
#define CTR_SLOT (REGS + 33 * 8)
#define CR_SLOT (REGS + 34 * 8)
#define XER_SLOT (REGS + 35 * 8)
#define FPRS 0x230

  .section .text.stubs, "ax"
  .p2align 2

// Saves r2-r31 (r13 included, read by the C), CTR, CR, XER and f0-f13.
// r0 and LR are saved by the caller stub. Leaves r0 changed.
save_all:
  .irp n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  std \n, REGS + \n * 8(1)
  .endr
  mfctr 0
  std 0, CTR_SLOT(1)
  mfcr 0
  std 0, CR_SLOT(1)
  mfxer 0
  std 0, XER_SLOT(1)
  .irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13
  stfd \n, FPRS + \n * 8(1)
  .endr
  blr

// Restores everything save_all saved, except r13 (never changed), then r0.
// LR is left to the stub.
restore_all:
  .irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13
  lfd \n, FPRS + \n * 8(1)
  .endr
  ld 0, CTR_SLOT(1)
  mtctr 0
  ld 0, CR_SLOT(1)
  mtcrf 0xff, 0
  ld 0, XER_SLOT(1)
  mtxer 0
  .irp n, 2,3,4,5,6,7,8,9,10,11,12,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  ld \n, REGS + \n * 8(1)
  .endr
  ld 0, REGS(1)
  blr

// Pushes a frame holding the current register state. LR is saved too.
.macro ENTER
  stwu 1, -FRAME(1)
  std 0, REGS(1)
  mflr 0
  std 0, LR_SLOT(1)
  bl save_all
.endm

// Mid-function hook: `bl name` replaces the instruction `displaced`, which runs
// after the C hook with every register restored (C may edit REGS). All
// sites are in functions that saved LR in their prologue.
.macro MID name, cfunc, displaced, arg=0
  .globl \name
\name:
  ENTER
  addi 3, 1, REGS
  li 4, \arg
  bl \cfunc
  bl restore_all
  ld 0, LR_SLOT(1)
  mtlr 0
  ld 0, REGS(1)
  addi 1, 1, FRAME
  .long \displaced
  blr
.endm

// Function wrapper: a branch to `name` replaces the first instruction of the
// function (or a `bl` to it); orig runs that instruction and branches back.
//   pre(regs, prearg): may edit argument registers in regs.
//   post(regs, after): regs = registers at the call, after = registers as the
//     original returned (after[3] is the return value).
// The caller gets back exactly the registers the original returned.
.macro WRAP name, orig, pre, post, prearg=0
  .globl \name
\name:
  ENTER
  .ifnc \pre, none
  addi 3, 1, REGS
  li 4, \prearg
  bl \pre
  bl restore_all
  .endif
  bl \orig
  .ifnc \post, none
  stwu 1, -FRAME(1)
  std 0, REGS(1)
  bl save_all
  addi 3, 1, FRAME + REGS
  addi 4, 1, REGS
  bl \post
  bl restore_all
  addi 1, 1, FRAME
  .endif
  std 0, REGS(1)
  ld 0, LR_SLOT(1)
  mtlr 0
  ld 0, REGS(1)
  addi 1, 1, FRAME
  blr
.endm

// Call-site hook: `bl name` replaces a `bl target`. The C hook runs first and
// may edit the argument registers; then the target is entered as the site
// would have entered it, and returns straight to the site.
.macro PRE name, cfunc, target, arg=0
  .globl \name
\name:
  ENTER
  addi 3, 1, REGS
  li 4, \arg
  bl \cfunc
  bl restore_all
  ld 0, LR_SLOT(1)
  mtlr 0
  ld 0, REGS(1)
  addi 1, 1, FRAME
  b \target
.endm

.macro ORIG name, first, resume
\name:
  .long \first
  b \resume
.endm

  MID mid_camera_record, uncap_record_camera, 0x396002cc
  MID mid_first_person_record, uncap_record_first_person, 0x386100a0
  MID mid_first_person_camera, uncap_camera, 0x38810090, 0x1803
  MID mid_observer_camera, uncap_camera, 0x38a100b0, 0x1E04
  MID mid_publish, uncap_publish, 0x7c2004ac
  MID mid_biped_nodes, uncap_biped_nodes, 0x7e83a378

  WRAP wrap_object_postprocess, orig_object_postprocess, none, uncap_record_object
  WRAP wrap_render_model_nodes, orig_render_model_nodes, none, uncap_render_model_nodes
  WRAP wrap_first_person_render, orig_first_person_render, uncap_fp_node, none, 8 | 0x20
  WRAP wrap_queue_acquire, orig_queue_acquire, uncap_acquire_pre, uncap_acquire_post
  WRAP wrap_simulation_ticks, orig_simulation_ticks, uncap_ticks_pre, uncap_ticks_post
// `bl tick_stub` replaces `bl game_tick` at 0x820A3960 in run_simulation_ticks.
  WRAP tick_stub, game_tick, uncap_begin_tick, uncap_end_tick
  WRAP wrap_tick_nodes, orig_tick_nodes, none, uncap_tick_nodes

// u32 call_guest(u32 function, u32 a, u32 b, u32 c, u32 d): calls game code
// from C with up to four arguments (the fifth is 0). The frame gives the
// callee the parameter save area its ABI expects above its caller's stack
// pointer.
  .globl call_guest
call_guest:
  mflr 0
  stw 0, 4(1)
  stwu 1, -0x80(1)
  mtctr 3
  mr 3, 4
  mr 4, 5
  mr 5, 6
  mr 6, 7
  li 7, 0
  bctrl
  addi 1, 1, 0x80
  lwz 0, 4(1)
  mtlr 0
  blr

// Stubs in the second unused function.
  .section .text.cave3, "ax"
  .p2align 2
// `bl wrap_origin` / `bl wrap_centre` replace one call each to the game's
// object origin and centre getters; `bl mid_marker_nodes` replaces
// `srwi r30, r9, 4` in the marker lookup.
  WRAP wrap_origin, object_origin, none, uncap_origin
  WRAP wrap_centre, object_centre, none, uncap_centre
  MID mid_marker_nodes, uncap_marker_nodes, 0x553ee13e
  .section .text.stubs, "ax"

// Stubs in a fourth unused function, for the MCC consumers of blended data
// that read a pointer or a value in place (sites in uncap.c and
// make_patch.py). sel values: uncap_node, uncap_fp_node.
  .section .text.cave8, "ax"
  .p2align 2
  MID mid_node_head_offset, uncap_node, 0xc1ab0028, 11 | 23 << 5
  MID mid_node_camera, uncap_node, 0x396b0028, 11 | 31 << 5 | 0x400
  MID mid_node_dead_camera, uncap_node, 0xc1ab0028, 11 | 31 << 5 | 0x400
  PRE pre_node_copy, uncap_node, guest_memcpy, 4 | 28 << 5
  PRE pre_body_nodes, uncap_node, guest_memcpy, 4 | 22 << 5 | 0x800
  MID mid_effect_node, uncap_effect_node, 0x816b000c
  PRE pre_fp_node_copy, uncap_fp_node, guest_memcpy, 4
  PRE pre_fp_node_multiply, uncap_fp_node, matrix_multiply, 4
  MID mid_fp_marker_nodes, uncap_fp_node, 0x39000040, 9 | 0x20
  MID mid_light_record, uncap_record_light, 0x546b063e
  MID mid_light, uncap_light, 0x81281034
  WRAP wrap_fp_scalar, fp_scalar_update, none, uncap_record_scalar
  MID mid_fp_scalar, uncap_scalar, 0x815b0084
  WRAP wrap_antenna, antenna_points, none, uncap_antenna
  MID mid_muffin_locked, uncap_muffin, 0x39400002, 4
  MID mid_muffin_constants, uncap_muffin, 0x7fc4f378, 30
  MID mid_sight_aim, uncap_sight_aim, 0x91610068
  MID mid_head_offset, uncap_head_offset, 0xc01f0000
  MID mid_head_sideways, uncap_head_sideways, 0xed290032
  MID mid_scripted_camera, uncap_scripted_camera, 0x39400003
  .section .text.stubs, "ax"

#ifdef UNCAP_DIAG
// Test builds: `bl wrap_palette_nodes` replaces the palette build's call to the
// biped node fix-up (0x8215AF1C).
  .section .text.cave4, "ax"
  .p2align 2
  WRAP wrap_palette_nodes, node_fixup, none, uncap_diag_palette
  .section .text.stubs, "ax"
#endif

// `b clock_tail` replaces advance_frame_clock's tail branch to the register
// restore helper (0x820887FC); r1 is already the caller's, with the saved
// registers just below it. Returns the time-base dt in f1. The function calls
// kernel imports, so its callers expect every volatile register clobbered.
  .globl clock_tail
clock_tail:
  stwu 1, -FRAME(1)
  std 0, REGS(1)
  bl save_all
  mr 3, 13
  bl uncap_frame_dt
  stfd 1, FPRS + 8(1)
  bl restore_all
  addi 1, 1, FRAME
  b restgprlr_22

  ORIG orig_object_postprocess, 0x7d8802a6, object_postprocess_resume
  ORIG orig_render_model_nodes, 0xfbc1fff0, render_model_nodes_resume
  ORIG orig_first_person_render, 0x7d8802a6, first_person_render_resume
  ORIG orig_queue_acquire, 0x7d8802a6, queue_acquire_resume
  ORIG orig_simulation_ticks, 0x7d8802a6, simulation_ticks_resume
  ORIG orig_tick_nodes, 0x7d8802a6, tick_nodes_resume

// Small leaf pieces go in the zero padding at the end of .text
// (0x8270E554-0x8270E600).
  .section .text.tail, "ax"
  .p2align 2

// `b reset_tail` replaces main_time_reset's blr (0x821A823C): restart the
// time-base timestamp (MCC writes a fresh QPC value). main_time_reset already
// clobbers r11 and r12.
  .globl reset_tail
reset_tail:
  lis 11, last_tb@ha
  mftb 12
  stw 12, last_tb@l(11)
  blr

// `bl min_frame_time` replaces `lfs f13, 0(r9)` (1/40) at 0x821A94DC in
// update_engine_frame: MCC uses 1/120. r11 is dead there (reloaded on both
// paths before its next use).
  .globl min_frame_time
min_frame_time:
  lis 11, one_over_120@ha
  lfs 13, one_over_120@l(11)
  blr
one_over_120:
  .long 0x3C088889

// `bl near_camera` replaces the node fix-up's call to its camera distance test
// 0x82449550 (0x8215B28C; r6 = float* weight). True at weight 1 inside
// uncap_tick_nodes, false otherwise: the late node animation runs in the
// tick for every object and never while drawing. The call site reloads
// everything but r3 after the call and sets cr6 itself.
  .globl near_camera
near_camera:
  lis 11, tick_r13@ha
  lwz 11, tick_r13@l(11)
  li 3, 0
  cmplw 6, 11, 13
  bnelr 6
  lis 11, 0x3F80
  stw 11, 0(6)
  li 3, 1
  blr

// `bl publish_after_frame` replaces run_engine_frames' second call to
// try_publish_frame_state (0x821A989C, after update_engine_frame). MCC publishes
// there in render-thread mode without testing the publishing flags, so this
// enters the original after its flag test (0x820802B8) with its prologue done.
  .globl publish_after_frame
publish_after_frame:
  lis 11, render_thread_enabled@ha
  lwz 11, render_thread_enabled@l(11)
  cmpwi 6, 11, 1
  bclr 4, 26
  mflr 12
  stw 12, -8(1)
  std 30, -24(1)
  std 31, -16(1)
  stwu 1, -112(1)
  lwz 30, 0(13)
  li 31, 208
  b try_publish_after_flag_test
