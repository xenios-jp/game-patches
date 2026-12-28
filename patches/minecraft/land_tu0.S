// What differs in the first versions, in the order of land_game in land.h

  .section .data, "aw"
  .p2align 2
  .globl land_game
land_game:
  .long all_lists            // lists
  .long 0                    // behind
  .long 4                    // list_of
  .long 36                   // lock
  .long 96                   // textures
  .long 68                   // texture_size
  .long 0                    // first
  .long 0                    // second
  .long chunk_flags_tu0      // flags
  .long 264                  // centre
  .long 2                    // layers
  .long 12                   // empty
  .long 0                    // sides
  .long 0                    // made
  .long 0                    // made_kind
  .long world_drawn_old      // world
  .long list_call_tu0        // land_list
  .long chunk_number_old     // land_chunk
  .long 11                   // place
  .long 1                    // base
  .long 0                    // own
