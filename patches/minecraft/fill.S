// Fill Screen's part that every version of the game shares: the world and hand,
// the picture sizes and the split screen's clears. Every function here is entered
// from the first instruction of one of the game's, or in place of a call; it uses
// only registers that the call may change, and keeps 32-bit words of nothing but
// pointers and floats.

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

// Replaces the first instruction of a function and goes on in it
.macro GO_ON name
  FAR \name+4
  mflr 12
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

.macro VALUES register
  lis \register, hdr_padding+0x904@ha
  addi \register, \register, hdr_padding+0x904@l
.endm

.macro ADDRESS register, name
  lis \register, \name@ha
  addi \register, \register, \name@l
.endm

// The world and the hand: the game's perspective, scaled for the screen's shape
  .globl fill_perspective
fill_perspective:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x90(1)
  stw 3, 0x50(1)
  stfs 1, 0x54(1)
  stfs 2, 0x58(1)
  stfs 3, 0x5C(1)
  stfs 4, 0x60(1)
  VALUES 11
  lfs 1, WORLD_X(11)
  lfs 2, WORLD_Y(11)
  lfs 3, ONE(11)
  CALL gl_scale
  lwz 3, 0x50(1)
  lfs 1, 0x54(1)
  lfs 2, 0x58(1)
  lfs 3, 0x5C(1)
  lfs 4, 0x60(1)
  addi 1, 1, 0x90
  lwz 12, -8(1)
  mtlr 12
  GO_ON gl_perspective

// Text, item pictures and the player in a menu draw in a 1280x720 view of their
// own, placed by the menu's pixels: that view grows with the picture. The width of
// every view is noted: the figures in a menu have one of another size
  .globl fill_ortho
fill_ortho:
  lis 11, fill_view_width@ha
  stfs 2, fill_view_width@l(11)
  VALUES 11
  lfs 0, X1280(11)
  fcmpu 6, 2, 0
  bne 6, 1f
  lfs 0, Y720(11)
  fcmpu 6, 3, 0
  bne 6, 1f
  VALUES 11
  lfs 0, PICTURE_X(11)
  fmuls 2, 2, 0
  lfs 0, PICTURE_Y(11)
  fmuls 3, 3, 0
1:
  GO_ON gl_ortho

// The game clears a player's part of the picture, and copies it, by its corners in
// 1280x720: they grow with the picture. After fill_world_end a clear is one pixel,
// without depth.
.macro GROW value, size, by
  lwz 11, \size(12)
  mullw \value, \value, 11
  li 11, \by
  divwu \value, \value, 11
.endm

.macro CORNER offset, size, by
  lwz 0, \offset(5)
  GROW 0, \size, \by
  lis 11, fill_corners+\offset@ha
  stw 0, fill_corners+\offset@l(11)
.endm

// Leaves for fill_done unless r5 is the corners of a player's part or of all of it
.macro PART
  cmplwi 6, 5, 0
  beq 6, fill_done
  lwz 0, 8(5)
  cmpwi 6, 0, 1280
  beq 6, 1f
  cmpwi 6, 0, 640
  bne 6, fill_done
1:
  lwz 0, 12(5)
  cmpwi 6, 0, 720
  beq 6, 2f
  cmpwi 6, 0, 360
  bne 6, fill_done
2:
  VALUES 12
.endm

  .globl fill_resolve
fill_resolve:
  FAR d3d_resolve+4
  PART
  cmplwi 6, 7, 0
  beq 6, fill_part
  lwz 0, 0(7)
  GROW 0, WIDTH, 1280
  lwz 7, 4(7)
  GROW 7, HEIGHT, 720
  lis 11, fill_corner@ha
  stwu 0, fill_corner@l(11)
  stw 7, 4(11)
  mr 7, 11
  b fill_part

  .globl fill_clear
fill_clear:
  FAR d3d_clear+4
  cmplwi 6, 5, 0
  beq 6, fill_done
  ADDRESS 12, fill_one_pixel
  lwz 0, 0(12)
  cmpwi 6, 0, 0
  beq 6, 1f
  li 0, 0
  stw 0, 0(12)
  addi 5, 12, fill_pixel-fill_one_pixel
  li 6, 0xF
  b fill_done
1:
  PART
fill_part:
  CORNER 0, WIDTH, 1280
  CORNER 4, HEIGHT, 720
  CORNER 8, WIDTH, 1280
  CORNER 12, HEIGHT, 720
  ADDRESS 5, fill_corners
fill_done:
  mflr 12
  bctr

// Every picture of 1280x720 the renderer makes gets the size the player picked.
// First the screen itself, whose size stands in the device's settings.
// The game also makes a device without any
  .globl fill_device
fill_device:
  cmplwi 6, 7, 0
  beq 6, 1f
  lwz 11, 0(7)
  cmpwi 6, 11, 1280
  bne 6, 1f
  lwz 11, 4(7)
  cmpwi 6, 11, 720
  bne 6, 1f
  VALUES 12
  lwz 11, WIDTH(12)
  stw 11, 0(7)
  lwz 11, HEIGHT(12)
  stw 11, 4(7)
1:
  GO_ON d3d_device

// Then its textures. Others of this size, such as a menu's picture, are not its own
  .globl fill_texture
fill_texture:
  mflr 12
  ADDRESS 11, renderer_textures
  subf 11, 11, 12
  addi 11, 11, 0x200
  cmplwi 6, 11, 0x400
  bgt 6, 1f
  cmpwi 6, 3, 1280
  bne 6, 1f
  cmpwi 6, 4, 720
  bne 6, 1f
  VALUES 11
  lwz 3, WIDTH(11)
  lwz 4, HEIGHT(11)
1:
  GO_ON d3d_texture

// Then the places in EDRAM: what the game puts behind one or two pictures of 720
// tiles moves behind the larger ones. Its small targets then share one place. The
// first versions leave the places to the device. It has no room for all the small
// targets behind the larger pictures, and saving draws in them without a check: they
// get the same one place.
  .globl fill_surface
fill_surface:
  VALUES 12
  lwz 11, TILES(12)
  cmpwi 6, 11, 720
  beq 6, 2f
  cmpwi 6, 3, 1280
  bne 6, 1f
  cmpwi 6, 4, 720
  bne 6, 1f
  lwz 3, WIDTH(12)
  lwz 4, HEIGHT(12)
1:
  cmplwi 6, 7, 0
  bne 6, 3f
  cmplwi 6, 4, 480
  bgt 6, 2f
  ADDRESS 7, fill_behind
3:
  lwz 0, 0(7)
  cmplwi 6, 0, 720
  blt 6, 2f
  li 11, 720
  divwu 0, 0, 11
  lwz 11, TILES(12)
  mullw 0, 0, 11
  ADDRESS 12, fill_place
  stw 0, 0(12)
  lwz 11, 4(7)
  stw 11, 4(12)
  lwz 11, 8(7)
  stw 11, 8(12)
  lwz 11, 12(7)
  stw 11, 12(12)
  mr 7, 12
2:
  GO_ON d3d_surface

  .p2align 2
  .globl fill_view_width
fill_view_width:
  .long 0
  .globl fill_one_pixel
fill_one_pixel:
  .long 0
fill_pixel:
  .long 0, 0, 1, 1
fill_corners:
  .long 0, 0, 0, 0
fill_corner:
  .long 0, 0
fill_place:
  .long 0, 0, 0, 0
fill_behind:
  .long 1440, 0, 0, 0
