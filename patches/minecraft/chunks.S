// The thread that builds the world's chunks goes round without a pause, even
// when no chunk has changed. Here it rests until one is queued. Every version
// keeps the same things side by side in its list of chunks: the lock, 0x2C into
// it the queue of changed chunks, 0x30 into it whether any is left to build.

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

// At the end of a round, with no lock held. r3: where the list notes that chunks
// are left, r4: what it says
  .globl chunk_rest
chunk_rest:
  cmpwi 4, 0
  bnelr
  mflr 12
  stw 12, -8(1)
  std 31, -16(1)
  stwu 1, -0x70(1)
  lis 31, chunk_data@ha
  addi 31, 31, chunk_data@l
  stw 3, 0x50(1)
  lwz 3, chunk_event-chunk_data(31)
  cmpwi 3, 0
  bne 1f
  li 3, 0
  li 4, 0
  li 5, 0
  li 6, 0
  CALL create_event
  stw 3, chunk_event-chunk_data(31)
  cmpwi 3, 0
  beq 3f
1:
  lwz 11, 0x50(1)
  lwz 11, -4(11)
  stw 11, chunk_queue-chunk_data(31)
  // A chunk queued before the thread that queues it can see that this one rests
  sync
  lwz 11, 8(11)
  cmpwi 11, 0
  bne 2f
  // The round also frees what other threads no longer use: not later than this
  li 4, 10
  li 5, 0
  CALL wait_for_event
2:
  li 11, 0
  stw 11, chunk_queue-chunk_data(31)
3:
  addi 1, 1, 0x70
  ld 31, -16(1)
  lwz 12, -8(1)
  mtlr 12
  blr

// In place of the mr r3, r31 with which adding to any queue ends
  .globl chunk_queued
chunk_queued:
  mr 3, 31
  sync
  lis 11, chunk_queue@ha
  lwz 10, chunk_queue@l(11)
  cmpwi 10, 0
  beqlr
  lwz 10, 8(10)
  cmpwi 10, 0
  beqlr
  li 10, 0
  stw 10, chunk_queue@l(11)
  mflr 12
  stw 12, -8(1)
  stwu 1, -0x60(1)
  lis 11, chunk_event@ha
  lwz 3, chunk_event@l(11)
  CALL set_event
  mr 3, 31
  addi 1, 1, 0x60
  lwz 12, -8(1)
  mtlr 12
  blr

  .section .data, "aw"
  .p2align 2
chunk_data:
chunk_queue:                    // while the thread rests: its queue
  .long 0
chunk_event:
  .long 0
