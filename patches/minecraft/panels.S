// The menus and the HUD of the newest version. In every tick the game finds
// their elements by name again, and after each change it works out the box of
// every group above the element from all children. For both it calls a routine
// for each child. Here both are one loop without calls, with the same result.
//
// An element: 28, 40, 44 and 48 size and place, 112 box, 128 name, 228 and 232
// children. Its class: 28 find by name, 60 box.

  .section .text, "ax"
  .p2align 2

// Leaves r12 and the count register changed.
.macro FAR name
  lis 12, \name@ha
  addi 12, 12, \name@l
  mtctr 12
.endm

// r3: a group, r4: a name. Returns its child of that name or 0. A name with a
// point or the sign for any child goes the game's way.
  .globl panel_child
panel_child:
  lwz 5, 228(3)
  lwz 6, 232(3)
  lbz 0, 0(4)
  lis 10, panel_name@ha
  addi 10, 10, panel_name@l
  lis 11, panel_path@ha
  addi 11, 11, panel_path@l
  cmpwi 0, '?'
  beq 8f
  cmpwi 0, '.'
  beq 8f
1:
  cmplw 5, 6
  bge 9f
  lwz 7, 0(5)
  addi 5, 5, 4
  lwz 8, 0(7)
  lwz 8, 28(8)
  cmplw 8, 10
  cmplw 1, 8, 11
  bne 7f
2:
  lbz 8, 128(7)
  cmplw 8, 0
  bne 1b
  addi 12, 7, 128
  mr 9, 4
#ifdef PANEL_CHECK
  lis 8, panel_fault@ha
  lwz 8, panel_fault@l(8)
  cmpwi 8, 1
  beq 4f
#endif
3:
  lbz 8, 0(9)
  cmpwi 8, 0
  beq 5f
  lbzu 8, 1(9)
  cmpwi 8, '.'
  beq 8f
  mr 0, 8
  lbzu 8, 1(12)
  cmplw 8, 0
  beq 3b
  lbz 0, 0(4)
  b 1b
5:
4:
  mr 3, 7
  blr
7:
  beq 1, 2b
8:
  FAR panel_find+4
  mflr 12
  bctr
9:
  li 3, 0
  blr

// The box of the next child, as its group sees it
.macro BOX left, right, top, bottom
  lwz 7, 0(5)
  addi 5, 5, 4
  lwz 8, 0(7)
  lwz 8, 60(8)
  cmplw 8, 10
  bne 9f
  lfs 8, 28(7)
  lfs 9, 44(7)
  lfs 10, 112(7)
  lfs 11, 116(7)
  lfs 12, 40(7)
  lfs 13, 48(7)
  fmadds \left, 10, 8, 9
  fmadds \right, 11, 8, 9
  lfs 10, 120(7)
  lfs 11, 124(7)
  fmadds \top, 10, 12, 13
  fmadds \bottom, 11, 12, 13
.endm

// \is = \new, unless \is is \better. What is not a number goes as in the game
.macro KEEP better, is, new
  fcmpu 0, \is, \new
  \better 2f
  fmr \is, \new
2:
.endm

// r3: a group. Works out its box from those of its children. A child with
// another way to its box sends the whole group the game's way.
  .globl panel_group
panel_group:
  lwz 5, 228(3)
  lwz 6, 232(3)
  lis 10, panel_place@ha
  addi 10, 10, panel_place@l
  cmplw 5, 6
  bgelr
  BOX 0, 1, 2, 3
1:
  cmplw 5, 6
  bge 8f
#ifdef PANEL_CHECK
  lis 11, panel_fault@ha
  lwz 11, panel_fault@l(11)
  cmpwi 11, 2
  beq 8f                        // only the first child
#endif
  BOX 4, 5, 6, 7
  KEEP blt, 0, 4
  KEEP bgt, 1, 5
  KEEP blt, 2, 6
  KEEP bgt, 3, 7
  b 1b
8:
  stfs 0, 112(3)
  stfs 1, 116(3)
  stfs 2, 120(3)
  stfs 3, 124(3)
  blr
9:
  FAR panel_box+4
  mflr 12
  bctr
