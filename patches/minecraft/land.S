// The way from the game into land.c and back

  .section .text, "ax"
  .p2align 2

// The app places this code behind the game, whose size is more than a branch
// reaches: calls to the game go through the count register
.macro FAR name
  lis 12, \name@ha
  addi 12, 12, \name@l
  mtctr 12
.endm

// The game keeps all 64 bits of r14 to r31 and may write above the stack
// pointer of its caller; compiled C does neither
.macro ENTER
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x180(1)
  .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  std \n, 0xE0 + (\n - 14) * 8(1)
  .endr
.endm

.macro LEAVE
  .irp n, 14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  ld \n, 0xE0 + (\n - 14) * 8(1)
  .endr
  addi 1, 1, 0x180
  lwz 12, -8(1)
  mtlr 12
.endm

.macro GAME name, target
  .globl \name
\name:
  mflr 0
  stw 0, 4(1)
  stwu 1, -0x80(1)
  FAR \target
  bctrl
  addi 1, 1, 0x80
  lwz 0, 4(1)
  mtlr 0
  blr
.endm

// Those that lie elsewhere by version, see land_game in land.h
.macro CALL name, at
  .globl \name
\name:
  mflr 0
  stw 0, 4(1)
  stwu 1, -0x80(1)
  lis 12, land_game@ha
  addi 12, 12, land_game@l
  lwz 12, \at(12)
  mtctr 12
  bctrl
  addi 1, 1, 0x80
  lwz 0, 4(1)
  mtlr 0
  blr
.endm

  GAME land_lock, lists_lock
  GAME land_unlock, lists_unlock
  GAME land_context, lists_context
  CALL land_list, 0x54
  CALL land_offset, 0x58
  GAME land_room, command_room
  GAME land_physical, memory_take
  GAME land_pages, take_pages
  CALL land_chunk, 0x5c

.macro PART name, do
  .globl \name
\name:
  ENTER
  bl \do
  LEAVE
  blr
.endm

  PART land_solid_hook, land_layer
  PART land_water_hook, land_water
  PART land_view_hook, land_view
  PART land_ready_hook, land_chunks_ready
  PART land_base_view_hook, land_base_view
  PART land_base_layer_hook, land_base_layer

// land_tile_and(tile, pitch in bytes, rows, blocks of 16 colours a row, all)
  .globl land_tile_and
land_tile_and:
  vspltisw 0, -1
  li 8, 16
  li 9, 32
  li 10, 48
1:
  mtctr 6
  mr 11, 3
2:
  lvx 1, 0, 11
  lvx 2, 8, 11
  lvx 3, 9, 11
  lvx 4, 10, 11
  vand 1, 1, 2
  vand 3, 3, 4
  vand 0, 0, 1
  vand 0, 0, 3
  addi 11, 11, 64
  bdnz 2b
  add 3, 3, 4
  addic. 5, 5, -1
  bne 1b
  stvx 0, 0, 7
  blr
