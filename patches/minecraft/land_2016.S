// What differs in the versions of 2016, in the order of land_game in land.h

  .section .data, "aw"
  .p2align 2
  .globl land_game
land_game:
  .long  all_lists            // lists
  .long  0                    // behind
  .long  12                   // list_of
  .long  48                   // lock
  .long  120                  // textures
  .long  32                   // texture_size
  .long  0                    // first
  .long  36                   // second
  .long  chunk_flags_2016     // flags
  .long  384                  // centre
  .long  3                    // layers
  .long  28                   // empty
  .long  0                    // sides
  .long  4436                 // made
  .long  0                    // made_kind
  .float -0.152587890625      // unit
  .float -4.57763690064894e-06 // factor
  .long  shader_depth         // depth
  .float -10000.0             // depth_a
  .float -0.30000001192092896 // depth_b
  .long  world_drawn          // world
  .long  list_call            // land_list
  .long  depth_offset         // land_offset
  .long  0                    // land_chunk
  .long  24                   // place
  .long  0                    // base
  .long  0                    // own
