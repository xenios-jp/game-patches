// The way from the game into times.c and back

  .section .text, "ax"
  .p2align 2

// In place of the game's routine. r3: the element, r4: whether time goes on.
// The game keeps all 64 bits of r14 to r31, compiled C does not
  .globl times_hook
times_hook:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x120(1)
  .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  std \n, 0x80 + (\n - 14) * 8(1)
  .endr
  bl times_step
  .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  ld \n, 0x80 + (\n - 14) * 8(1)
  .endr
  addi 1, 1, 0x120
  lwz 12, -8(1)
  mtlr 12
  blr

// r3: a routine of the game, r4, r5: what it gets
  .globl times_call
times_call:
  mflr 0
  stw 0, 4(1)
  stwu 1, -0x80(1)
  mtctr 3
  mr 3, 4
  mr 4, 5
  bctrl
  addi 1, 1, 0x80
  lwz 0, 4(1)
  mtlr 0
  blr

  .globl times_game_step
times_game_step:
  mflr 0
  stw 0, 4(1)
  stwu 1, -0x80(1)
  bl times_first
  addi 1, 1, 0x80
  lwz 0, 4(1)
  mtlr 0
  blr

// The game's routine, whose first instruction the way to here has replaced
times_first:
  mflr 12
  lis 11, times_game@ha
  lwz 11, times_game@l(11)
  addi 11, 11, 4
  mtctr 11
  bctr

  .section .data, "aw"
  .p2align 2
  .globl times_game
times_game:
  .long element_step, panel_place, element_fresh, element_shown
