// Fill Screen's menus in the versions that draw each menu by itself, in a view
// of its own. These call the renderer through its table: r3 is the renderer.

  .section .text, "ax"
  .p2align 2

// The app places this code behind the game, whose size is more than a branch
// reaches: calls and jumps to the game go through the count register
.macro FAR name
  lis 12, \name@ha
  addi 12, 12, \name@l
  mtctr 12
.endm

.macro CALL name
  FAR \name
  bctrl
.endm

.macro JUMP name
  FAR \name
  bctr
.endm

// What the app writes for the screen's shape and the picture's size stands in the
// empty space behind the game's code, 0x904 into it, where the app can check it
.set MENU_X, 0
.set MENU_Y, 4
.set WORLD_X, 8
.set WORLD_Y, 12
.set WIDTH, 16
.set HEIGHT, 20
.set TILES, 24
.set PICTURE_X, 28
.set PICTURE_Y, 32
.set ONE, 36
.set X1280, 40
.set Y720, 44

// What fill_view_menu notes for what is cut off of the menu
.set CUT_X, 4
.set CUT_Y, 8
.set MIDDLE_X, 12
.set MIDDLE_Y, 16
.set HALF, 20

// Where the device keeps whether it cuts, see d3d_cut_on
.set CUT_ON, 0x3000

.macro VALUES register
  lis \register, hdr_padding+0x904@ha
  addi \register, \register, hdr_padding+0x904@l
.endm

.macro ADDRESS register, name
  lis \register, \name@ha
  addi \register, \register, \name@l
.endm

// The hotbar, hearts and crosshair of a player's view, in place of the game's call
  .globl fill_view_hud
fill_view_hud:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x90(1)
  stw 3, 0x50(1)
  stfs 1, 0x54(1)
  stfs 2, 0x58(1)
  stfs 3, 0x5C(1)
  stfs 4, 0x60(1)
  stfs 5, 0x64(1)
  stfs 6, 0x68(1)
  VALUES 11
  lfs 1, 0(11)
  lfs 2, 4(11)
  lfs 3, ONE(11)
  CALL gl_scale
  lwz 3, 0x50(1)
  lfs 1, 0x54(1)
  lfs 2, 0x58(1)
  lfs 3, 0x5C(1)
  lfs 4, 0x60(1)
  lfs 5, 0x64(1)
  lfs 6, 0x68(1)
  addi 1, 1, 0x90
  lwz 12, -8(1)
  mtlr 12
  JUMP gl_ortho

// The game clears the depth before the hand: one pixel is cleared first, and the
// app sees where the world ends. r11: the function the game calls
  .globl fill_view_world_end
fill_view_world_end:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x70(1)
  stw 3, 0x50(1)
  stw 4, 0x54(1)
  stw 11, 0x58(1)
  mtctr 11
  li 0, 1
  lis 11, fill_one_pixel@ha
  stw 0, fill_one_pixel@l(11)
  li 4, 3
  bctrl
  lwz 3, 0x50(1)
  lwz 4, 0x54(1)
  li 5, 0
  lwz 11, 0x58(1)
  mtctr 11
  addi 1, 1, 0x70
  lwz 12, -8(1)
  mtlr 12
  bctr

// The view a menu is drawn in: r31 has the menu's place on the screen (0x288, 0x28C)
// and f28 and f27 its width and height. The game puts every menu in the middle of
// its player's part of the screen, and there it keeps its middle.
  .globl fill_view_menu
fill_view_menu:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x90(1)
  stw 3, 0x50(1)
  stfs 1, 0x54(1)
  stfs 2, 0x58(1)
  stfs 3, 0x5C(1)
  stfs 4, 0x60(1)
  stfs 5, 0x64(1)
  stfs 6, 0x68(1)
  VALUES 11
  lfs 9, 0(11)
  lfs 10, 4(11)
  lfs 8, ONE(11)
  ADDRESS 11, fill_view_behind
  lwz 0, 0(11)
  cmplw 0, 30
  lfs 7, 0x288(31)
  fadds 7, 7, 7
  fadds 7, 7, 28
  lfs 0, 0x28C(31)
  fadds 0, 0, 0
  fadds 0, 0, 27
  stfs 7, MIDDLE_X(11)
  stfs 0, MIDDLE_Y(11)
  stfs 9, CUT_X(11)
  stfs 10, CUT_Y(11)
  bne 1f
// The picture behind the menus and the shade cover the player's part, and the picture
// keeps its shape: what is outside of the part is cut off
  stfs 8, CUT_X(11)
  stfs 8, CUT_Y(11)
  fsubs 0, 9, 10
  fsel 0, 0, 10, 9
  fdivs 9, 9, 0
  fdivs 10, 10, 0
1:
  lfs 7, MIDDLE_X(11)
  fdivs 7, 7, 2
  fsubs 7, 7, 8
  fsubs 0, 8, 9
  fmuls 1, 0, 7
  lfs 7, MIDDLE_Y(11)
  fdivs 7, 7, 3
  fsubs 7, 8, 7
  fsubs 0, 8, 10
  fmuls 2, 0, 7
  stfs 9, 0x6C(1)
  stfs 10, 0x70(1)
  stfs 8, 0x74(1)
  fsubs 3, 8, 8
  CALL gl_translate
  lwz 3, 0x50(1)
  lfs 1, 0x6C(1)
  lfs 2, 0x70(1)
  lfs 3, 0x74(1)
  CALL gl_scale
  lwz 3, 0x50(1)
  lfs 1, 0x54(1)
  lfs 2, 0x58(1)
  lfs 3, 0x5C(1)
  lfs 4, 0x60(1)
  lfs 5, 0x64(1)
  lfs 6, 0x68(1)
  addi 1, 1, 0x90
  lwz 12, -8(1)
  mtlr 12
  JUMP gl_ortho

// The picture behind the menus and the shade note which menu they are before they draw
.macro BEHIND name
  lwz 0, 0x20(3)
  lis 11, fill_view_behind@ha
  stw 0, fill_view_behind@l(11)
  FAR \name+4
  mflr 12
  bctr
.endm

  .globl fill_view_panorama
fill_view_panorama:
  BEHIND menu_panorama

  .globl fill_view_shade
fill_view_shade:
  BEHIND menu_shade

// A menu is drawn after the game's call that sets it up, so it stays cut until the next
// view is set: that applies the cut again, and by then it is off.
// A player's view, and what is cut off of a menu, are given in 1280x720 pixels: they
// grow with the picture. r4: their place, then either their size or their other corner.
// The view the device sets by itself is larger than any picture, and stays
.macro GROW offset, size, by
  lwz 0, \offset(4)
  lwz 11, \size(6)
  mullw 0, 0, 11
  li 11, \by
  divw 0, 0, 11
  stw 0, \offset(5)
.endm

// A menu is cut where it is drawn: the game keeps some things right outside of it.
// The middle is noted twice as large
.macro SHRINK offset, by, middle
  lwa 0, \offset(4)
  std 0, -0x10(1)
  lfd 0, -0x10(1)
  fcfid 0, 0
  lfs 12, \middle(6)
  fmuls 12, 12, 13
  lfs 11, \by(6)
  fsubs 0, 0, 12
  fmadds 0, 0, 11, 12
  fctid 0, 0
  li 11, \offset
  stfiwx 0, 5, 11
.endm

  .globl fill_view_cut
fill_view_cut:
  ADDRESS 5, fill_view_corners
  ADDRESS 6, fill_view_behind
  lfs 13, HALF(6)
  SHRINK 0, CUT_X, MIDDLE_X
  SHRINK 4, CUT_Y, MIDDLE_Y
  SHRINK 8, CUT_X, MIDDLE_X
  SHRINK 12, CUT_Y, MIDDLE_Y
  mr 4, 5
  FAR d3d_scissor
  b 1f

  .globl fill_view_part
fill_view_part:
  li 0, 0
  stw 0, CUT_ON(3)
  FAR d3d_viewport+4
  lwz 0, 8(4)
  cmplwi 6, 0, 1280
  bgt 6, 2f
  mr 5, 4
1:
  VALUES 6
  GROW 0, WIDTH, 1280
  GROW 4, HEIGHT, 720
  GROW 8, WIDTH, 1280
  GROW 12, HEIGHT, 720
  mr 4, 5
2:
  mflr 12
  bctr

  .section .data, "aw"
  .p2align 2
fill_view_behind:
  .long 0
  .float 1, 1, 0, 0, 0.5
fill_view_corners:
  .long 0, 0, 0, 0
