// What differs in the newest versions, in the order of land_game in land.h

  .section .data, "aw"
  .p2align 2
  .globl land_game
land_game:
  .long  all_lists_at         // lists
  .long  1                    // behind
  .long  16                   // list_of
  .long  56                   // lock
  .long  128                  // textures
  .long  32                   // texture_size
  .long  4                    // first
  .long  44                   // second
  .long  chunk_flags_tu75     // flags
  .long  384                  // centre
  .long  3                    // layers
  .long  28                   // empty
  .long  1                    // sides
  .long  4828                 // made
  .long  1                    // made_kind
  .float -10000.0             // unit
  .float 0.30000001192092896  // factor
  .long  0                    // depth
  .long  0                    // depth_a
  .long  0                    // depth_b
  .long  world_drawn_tu75     // world
  .long  list_call_tu75       // land_list
  .long  depth_offset_tu75    // land_offset
  .long  0                    // land_chunk
  .long  24                   // place
  .long  0                    // base
  .long  584                  // own
