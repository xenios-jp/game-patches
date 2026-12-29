// A player's skin is kept as the name of its file, and whenever the game needs
// the number in it, some times a picture for every player, it reads that through
// a text stream. The number depends on nothing but the name, so here the names
// read last are kept with their numbers.

  .section .text, "ax"
  .p2align 2

#define LONGEST 31
#define LETTERS 8

// Takes r10, the lock of the names, or goes on at \else. Nobody waits for it
.macro TAKE else
  lis 10, skin_lock@ha
  addi 10, 10, skin_lock@l
  lwarx 11, 0, 10
  cmpwi 11, 0
  bne \else
  stwcx. 10, 0, 10
  bne \else
  lwsync
.endm

.macro GIVE
  li 0, 0
  lwsync
  stw 0, 0(10)
.endm

// r3: a text of 16-bit letters: up to 7 of them or their address, at 16 how many, at
// 20 the room. r4: how many, r5: the letters, r9: the place for this name: how many
// letters, the number, the letters
.macro PLACE
  lwz 6, 20(3)
  mr 5, 3
  cmplwi 6, 8
  blt 1f
  lwz 5, 0(3)
1:
  mtctr 4
  addi 6, 5, -2
  li 7, 0
2:
  lhzu 8, 2(6)
  mulli 7, 7, 31
  add 7, 7, 8
  bdnz 2b
  srwi 8, 7, 8
  xor 7, 7, 8
  clrlwi 7, 7, 28
  mulli 7, 7, LETTERS + 2 * (LONGEST + 1)
  lis 9, skin_names@ha
  addi 9, 9, skin_names@l
  add 9, 9, 7
.endm

// In place of the game's routine. r3: the text. Returns the number
  .globl skin_number
skin_number:
  lwz 4, 16(3)
  addi 6, 4, -1
  cmplwi 6, LONGEST
  bge skin_game
  PLACE
  TAKE skin_game
  lwz 11, 0(9)
  cmpw 11, 4
  bne 4f
  mtctr 4
  addi 6, 5, -2
  addi 8, 9, LETTERS - 2
3:
  lhzu 11, 2(6)
  lhzu 12, 2(8)
  cmpw 11, 12
  bne 4f
  bdnz 3b
  lwz 9, 4(9)
  GIVE
  mr 3, 9
  blr

// A new name takes the place of the one that is there
4:
  GIVE
  mflr 0
  stw 0, -8(1)
  stwu 1, -0x70(1)
  stw 3, 0x50(1)
  bl skin_game
  stw 3, 0x54(1)
  lwz 3, 0x50(1)
  lwz 4, 16(3)
  PLACE
  TAKE 7f
  lwz 0, 0x54(1)
  stw 4, 0(9)
  stw 0, 4(9)
  mtctr 4
  addi 6, 5, -2
  addi 8, 9, LETTERS - 2
6:
  lhzu 11, 2(6)
  sthu 11, 2(8)
  bdnz 6b
  GIVE
7:
  lwz 3, 0x54(1)
  addi 1, 1, 0x70
  lwz 0, -8(1)
  mtlr 0
  blr

// The game's routine, whose first instruction the way to here has replaced
skin_game:
  mflr 12
  lis 11, skin_read@ha
  addi 11, 11, skin_read@l
  addi 11, 11, 4
  mtctr 11
  bctr

  .section .data, "aw"
  .p2align 2
skin_lock:
  .long 0
skin_names:
  .space 16 * (LETTERS + 2 * (LONGEST + 1))
