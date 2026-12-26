// Fill Screen's menus in the versions whose menus are XUI scenes. One scene holds
// all of them, with a part for each player; one unit of it is a pixel.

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

.macro VALUES register
  lis \register, hdr_padding+0x904@ha
  addi \register, \register, hdr_padding+0x904@l
.endm

.macro ADDRESS register, name
  lis \register, \name@ha
  addi \register, \register, \name@l
.endm

.macro ENTER size
  mflr 12
  stw 12, -8(1)
  stwu 1, -\size(1)
.endm

.macro LEAVE size
  addi 1, 1, \size
  lwz 12, -8(1)
  mtlr 12
.endm

// The hotbar, hearts and crosshair of a player's view, in place of the game's call
  .globl fill_hud
fill_hud:
  ENTER 0x90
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
  ADDRESS 3, gl_object
  CALL gl_scale
  lwz 3, 0x50(1)
  lfs 1, 0x54(1)
  lfs 2, 0x58(1)
  lfs 3, 0x5C(1)
  lfs 4, 0x60(1)
  lfs 5, 0x64(1)
  lfs 6, 0x68(1)
  LEAVE 0x90
  JUMP hud_ortho

// The game clears the depth before the hand: one pixel is cleared first, and the
// app sees where the world ends
  .globl fill_world_end
fill_world_end:
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x70(1)
  stw 3, 0x50(1)
  stw 4, 0x54(1)
  stw 5, 0x58(1)
  li 0, 1
  lis 11, fill_one_pixel@ha
  stw 0, fill_one_pixel@l(11)
  li 4, 0xF
  li 5, 0
  CALL gl_clear
  lwz 3, 0x50(1)
  lwz 4, 0x54(1)
  lwz 5, 0x58(1)
  addi 1, 1, 0x70
  lwz 12, -8(1)
  mtlr 12
  JUMP gl_clear

// The menus' root is scaled and centred before it is drawn. That is done again only
// for a new root, a new screen shape or a new split: it makes the game work out the
// place of every part of the menus.
  .globl fill_menu_draw
fill_menu_draw:
  VALUES 11
  ld 9, 0(11)
  ADDRESS 10, fill_drawn
  ld 8, 0(10)
  lwz 7, 8(10)
  cmpld 9, 8
  bne 1f
  cmplw 7, 3
  bne 1f
  JUMP xui_send
1:
  std 9, 0(10)
  stw 3, 8(10)
  ENTER 0x90
  stw 3, 0x50(1)
  stw 4, 0x54(1)
  lfs 9, PICTURE_X(11)
  lfs 10, PICTURE_Y(11)
  lfs 3, ONE(11)
  lfs 5, 0(11)
  fmuls 5, 5, 9
  lfs 6, 4(11)
  fmuls 6, 6, 10
  stfs 5, 0x60(1)
  stfs 6, 0x64(1)
  stfs 3, 0x68(1)
  lfs 7, fill_half-fill_drawn(10)
  fsubs 8, 9, 5
  fmuls 8, 8, 7
  fadds 8, 8, 8
  stfs 8, 0x70(1)
  lfs 7, fill_half+4-fill_drawn(10)
  fsubs 8, 10, 6
  fmuls 8, 8, 7
  fadds 8, 8, 8
  stfs 8, 0x74(1)
  fsubs 8, 3, 3
  stfs 8, 0x78(1)
  addi 4, 1, 0x60
  CALL xui_set_scale
  lwz 3, 0x50(1)
  addi 4, 1, 0x70
  CALL xui_set_position
  bl fill_parts
  lwz 3, 0x50(1)
  lwz 4, 0x54(1)
  LEAVE 0x90
  JUMP xui_send

// The game places a player's part for a new split, with the scene in r31: the next
// draw places every part for the screen's shape
  .globl fill_menu_part
fill_menu_part:
  ADDRESS 11, fill_drawn
  li 10, 0
  stw 10, 8(11)
  stw 31, fill_scene-fill_drawn(11)
  JUMP xui_set_position

// With three players the game puts its logo into the empty quarter, every frame, by its
// corner in a scene of 1280x720. The logo has four fifths of the quarter's size: its
// middle is where the quarter's is when the corner keeps its share of the way from here
  .globl fill_logo
fill_logo:
  VALUES 11
  lfs 12, MENU_X(11)
  lfs 11, MENU_Y(11)
  ADDRESS 11, fill_logo_corner
  lfs 10, 0(11)
  lfs 0, 0(4)
  fsubs 0, 0, 10
  fdivs 0, 0, 12
  fadds 0, 0, 10
  stfs 0, 0(4)
  lfs 10, 4(11)
  lfs 0, 4(4)
  fsubs 0, 0, 10
  fdivs 0, 0, 11
  fadds 0, 0, 10
  stfs 0, 4(4)
  JUMP xui_set_position

// Each player's part keeps its middle where its view has it, as the hotbar does. The
// picture behind the menus and the pause menu's shade cover the player's view, and
// the picture keeps its shape.
fill_parts:
  mflr 12
  stw 12, -8(1)
  std 30, -0x18(1)
  std 31, -0x10(1)
  stwu 1, -0xD0(1)
  ADDRESS 11, fill_scene
  lwz 31, 0(11)
  cmpwi 31, 0
  beq 9f
  li 30, 4
1:
  li 10, menu_split@l
  slwi 10, 10, 2
  lwzx 10, 10, 31
  cmplwi 10, 9
  bgt 7f
  cmpwi 10, 0
  beq 7f
  VALUES 6
  lfs 1, ONE(6)
  fsubs 0, 1, 1
  lfs 2, 0(6)
  fdivs 2, 1, 2
  lfs 3, 4(6)
  fdivs 3, 1, 3
  fsubs 12, 2, 3
  fsel 12, 12, 2, 3
  stfs 2, 0x80(1)
  stfs 3, 0x84(1)
  stfs 1, 0x88(1)
  stfs 12, 0xA0(1)
  stfs 12, 0xA4(1)
  stfs 1, 0xA8(1)
  stfs 0, 0x68(1)
  stfs 0, 0x78(1)
  ADDRESS 7, fill_half
  slwi 8, 10, 1
  addi 8, 8, fill_side-fill_half
  add 8, 8, 7
  addi 5, 1, 0x60
  li 9, 2
  mtctr 9
// One axis: f11 is half a view, f9 half of what this view has, f8 how far its middle is
// from the screen's, f7 the middle of the part, all in the scene's units
2:
  lfs 11, 0(7)
  fadds 10, 11, 11
  lfs 6, 0x20(5)
  fmr 9, 11
  fmuls 8, 11, 6
  lbz 9, 0(8)
  cmpwi 9, 1
  bgt 4f
  blt 3f
  fmr 9, 10
  fmr 8, 0
3:
  fneg 8, 8
4:
  fmr 7, 11
  cmpwi 10, 1
  bne 5f
  fmr 7, 10
5:
  fsubs 4, 10, 7
  fadds 4, 4, 8
  stfs 4, 0(5)
  fnmsubs 4, 9, 6, 7
  stfs 4, 0x10(5)
  fmuls 4, 9, 6
  fadds 4, 4, 4
  fdivs 4, 4, 12
  stfs 4, 0x30(5)
  addi 7, 7, 4
  addi 5, 5, 4
  addi 8, 8, 1
  bdnz 2b
  li 3, menu_parts@l
  slwi 3, 3, 2
  lwzx 3, 3, 31
  addi 4, 1, 0x60
  CALL xui_set_position
  lwz 3, menu_background@l(31)
  lfs 1, 0x90(1)
  lfs 2, 0x94(1)
  CALL xui_set_size
  lwz 3, menu_background@l(31)
  addi 4, 1, 0xA0
  CALL xui_set_scale
  lwz 3, menu_background@l(31)
  addi 4, 1, 0x70
  CALL xui_set_position
  lwz 3, menu_background@l+16(31)
  addi 4, 1, 0x80
  CALL xui_set_scale
  lwz 3, menu_background@l+16(31)
  addi 4, 1, 0x70
  CALL xui_set_position
7:
  addi 31, 31, 4
  addi 30, 30, -1
  cmpwi 30, 0
  bne 1b
9:
  addi 1, 1, 0xD0
  ld 31, -0x10(1)
  ld 30, -0x18(1)
  lwz 12, -8(1)
  mtlr 12
  blr

// The player, the book and the splash text have a size of their own in their view: it
// follows the screen's shape and the picture too. In place of the game's move to their
// place. The player and the horse stand f0 above it, so they are moved by what that
// grows; the skins' page and the horse work out their height from the menu already.
// Only a view of 1280x720 has grown with the picture. In any other, which the game
// makes smaller for its large pixels, the same is done to the place and the size.
.macro PLACE name, height, stands
  .globl \name
\name:
.if \stands == 0
  VALUES 11
  lfs 0, ONE(11)
  fsubs 0, 0, 0
.endif
  li 10, \height
.endm

PLACE fill_place_skin, 1, 0
  b 1f
PLACE fill_place_horse, 1, 1
  b 1f
PLACE fill_place_picture, 0, 0
  b 1f
PLACE fill_place_player, 0, 1
1:
  ENTER 0x90
  VALUES 11
  lfs 12, 0(11)
  lfs 13, PICTURE_X(11)
  fmuls 12, 12, 13
  lfs 11, 4(11)
  lfs 13, PICTURE_Y(11)
  fmuls 11, 11, 13
  fadds 2, 2, 0
  fmuls 0, 0, 11
  fsubs 2, 2, 0
  cmpwi 10, 0
  beq 2f
  fdivs 12, 12, 11
  lfs 11, ONE(11)
2:
  stfs 11, 0x68(1)
  lis 10, fill_view_width@ha
  lfs 0, fill_view_width@l(10)
  lfs 13, X1280(11)
  fcmpu 6, 0, 13
  beq 6, 3f
  lfs 13, PICTURE_X(11)
  fdivs 1, 1, 13
  fdivs 12, 12, 13
  lfs 13, PICTURE_Y(11)
  fdivs 2, 2, 13
  fdivs 11, 11, 13
3:
  stfs 12, 0x60(1)
  stfs 11, 0x64(1)
  ADDRESS 3, gl_object
  CALL gl_translate
  ADDRESS 3, gl_object
  lfs 1, 0x60(1)
  lfs 2, 0x64(1)
  lfs 3, 0x68(1)
  CALL gl_scale
  LEAVE 0x90
  blr

  .p2align 3
fill_drawn:
// The shape and the root of the last draw, and the scene
  .quad 0
  .long 0
  .globl fill_scene
fill_scene:
  .long 0
fill_half:
// Half of a quarter view
  .float 320.0, 180.0
fill_logo_corner:
  .float 384.0, 216.0
fill_side:
// Where a view is on each axis, by its split: 0 before the middle, 1 all of it, 2 after
  .byte 0, 0
  .byte 1, 1
  .byte 1, 0
  .byte 1, 2
  .byte 0, 1
  .byte 2, 1
  .byte 0, 0
  .byte 2, 0
  .byte 0, 2
  .byte 2, 2
