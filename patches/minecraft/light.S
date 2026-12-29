// The light map has 256 points, and for each of them the game asks again what
// can't change in between: the colours of the world and the player's effects.
// Here the first point asks and the others take its answer.

  .section .text, "ax"
  .p2align 2

// In place of a call through a pointer. r10: the routine, r11: which answer * 4
  .globl light_ask
light_ask:
  mflr 0
  stw 0, -8(1)
  stwu 1, -0x70(1)
  stw 11, 0x5C(1)
  mtctr 10
  bctrl
  lwz 11, 0x5C(1)
  lis 12, light_answers@ha
  addi 12, 12, light_answers@l
  stwx 3, 12, 11
  addi 1, 1, 0x70
  lwz 0, -8(1)
  mtlr 0
  blr

  .section .data, "aw"
  .p2align 2
  .globl light_answers
light_answers:
  .space 20
