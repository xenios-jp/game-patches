// HDR: two copies the app sees, made when the world is drawn and the hand and the
// HUD aren't yet: a corner of the depth, then the whole picture.

  .section .text, "ax"
  .p2align 2

// The app places this code behind the game, whose size is more than a branch
// reaches: calls to the game go through the count register
.macro FAR name
  lis 12, \name@ha
  addi 12, 12, \name@l
  mtctr 12
.endm

.macro CALL name
  FAR \name
  bctrl
.endm

// In place of the game's fmr f1, f31 before it draws the hand. r6: the texture the
// game copies its finished picture to, r7: the graphics device
  .globl hdr_copy
hdr_copy:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0xA0(1)
  stw 3, 0x80(1)
  stw 4, 0x84(1)
  stw 5, 0x88(1)
  stw 6, 0x8C(1)
  stw 7, 0x90(1)
  li 8, 0
  stw 8, 0x70(1)
  stw 8, 0x74(1)
  li 9, 8
  stw 9, 0x78(1)
  stw 9, 0x7C(1)
  li 4, 4
  addi 5, 1, 0x70
1:
  li 8, 0
  stw 8, 0x54(1)
  stw 8, 0x5C(1)
  stw 8, 0x64(1)
  stw 5, 0x6C(1)
  lwz 3, 0x90(1)
  lwz 6, 0x8C(1)
  li 7, 0
  li 9, 0
  li 10, 0
  CALL d3d_resolve
  lwz 5, 0x6C(1)
  cmpwi 5, 0
  li 4, 0
  li 5, 0
  bne 1b
  lwz 3, 0x80(1)
  lwz 4, 0x84(1)
  lwz 5, 0x88(1)
  addi 1, 1, 0xA0
  lwz 12, -8(1)
  mtlr 12
  fmr 1, 31
  blr
