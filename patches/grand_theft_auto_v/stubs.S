// The hooks sit right after a call or before one whose arguments are made after it: only the registers a callee keeps have to survive, all 64 bits.
  .macro save
  stwu 1,-512(1)
  mflr 0
  std 0,256(1)
  mfcr 0
  std 0,264(1)
  std 2,272(1)
  std 3,280(1)
  .irp r,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  std \r,176+8*\r(1)
  .endr
  .endm
  .macro restore
  ld 2,272(1)
  ld 3,280(1)
  .irp r,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  ld \r,176+8*\r(1)
  .endr
  ld 0,264(1)
  mtcrf 255,0
  ld 0,256(1)
  mtlr 0
  addi 1,1,512
  .endm
  .section .text.stubs,"ax"
  .globl hook_grow, hook_record, hook_frame, hook_world
hook_grow:     // 8323F664 (was addi r9,r1,0x50): r28 width, r27 height, r3 the new object
  save
  mr 3,28
  mr 4,27
  bl grow
  srwi 4,3,16
  std 4,400(1)
  clrlwi 4,3,16
  std 4,392(1)
  restore
  addi 9,1,0x50
  b grow_back
hook_record:   // 8323F680 (was mr r31,r3): r3 object
  save
  mr 4,28
  mr 5,27
  bl record
  restore
  mr 31,3
  b record_back
hook_frame:    // 8251DBF8 (was addi r1,r1,0x80): the frame has just been shown
  save
  bl frame_end
  restore
  addi 1,1,0x80
  b frame_back
hook_world:    // 824ABDA8 (was lis r11,0x8396): the world's G-buffer is about to be drawn
  lis 12,(cave_83cd7804+0x818)@ha
  li 11,1
  stw 11,(cave_83cd7804+0x818)@l(12)
  lis 11,-0x7C6A
  b world_back
