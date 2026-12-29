// The light map has 256 points, and for each of them the versions of 2013 ask
// three times how light the day is, which can't change in between. Here the first
// point asks and the others take its answer.

  .section .text, "ax"
  .p2align 2

// In place of the game's routine, whose answer is a number in f1
  .globl light_day_ask
light_day_ask:
  mflr 0
  stw 0, -8(1)
  stwu 1, -0x70(1)
  lis 12, day_light@ha
  addi 12, 12, day_light@l
  mtctr 12
  bctrl
  lis 12, light_answer@ha
  stfs 1, light_answer@l(12)
  addi 1, 1, 0x70
  lwz 0, -8(1)
  mtlr 0
  blr

  .section .data, "aw"
  .p2align 2
  .globl light_answer
light_answer:
  .space 4
