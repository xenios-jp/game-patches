// The menus find their elements by number: a table leads to the element, and a
// chain of its classes to the part that belongs to one class. The game does
// both in functions of their own for every property of every element. Here both
// are one step.

  .section .text, "ax"
  .p2align 2

// \object = what the table has for the number in \number, or \none.
// r10: the table. Uses r7, r8, r9, r11
.macro OBJECT number, object, none
  lwz 9, 544(10)
  clrlwi. 11, \number, 16
  cmplwi 1, \number, 0
  cmplw 6, 11, 9
  beq 1, \none
  bge 6, \none
  rlwinm 7, 11, 25, 7, 29
  clrlwi 11, 11, 23
  mulli 9, 11, 12
  lwzx 11, 7, 10
  add 11, 11, 9
  lhz 9, 2(11)
  lhz 8, 0(11)
  srwi 7, \number, 16
  andi. 9, 9, 1
  cmplw 6, 8, 7
  beq \none
  bne 6, \none
  lwz \object, 4(11)
  cmplwi \object, 0
  beq \none
.endm

// \part = the data of class \class of the element \object, or \none
.macro PART object, class, part, none
  lwz 9, 24(\object)
  lwz \part, 32(\object)
  cmplw 9, \class
  beq 2f
  mr 6, \object
1:
  lwz 6, 4(6)
  cmplwi 6, 0
  beq \none
  lwz 9, 24(6)
  cmplw 9, \class
  bne 1b
  lwz 6, 0(6)
  OBJECT 6, 6, \none
  lwz \part, 32(6)
2:
  cmplwi \part, 0
  beq \none
.endm

// In place of the game's function. r3: the number, r4: the class
  .globl element_part
element_part:
  cmplwi 4, 0
  lis 10, element_table@ha
  addi 10, 10, element_table@l
  beq 9f
  OBJECT 3, 5, 9f
  PART 5, 4, 3, 9f
  blr
9:
  li 3, 0
  blr
