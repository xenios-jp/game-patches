# Rules for writing patches

**One patch works on every version of the game.** Players have title updates we have never seen, and
the patch has to work there too. Never write a patch for one version, and never copy a patch per
title update.

- One `[[patch]]` per feature, without `builds`. The player sees one switch with a short, plain `desc`.
- Find every place by a `pattern` in `[symbols]`, never by a fixed address. Use `??` for the bytes
  that hold addresses or distances.
- Take what moves between versions from the game's own instructions: `ea = true` for functions and
  data, `read` for the offset of a field. No table of addresses or offsets per version.
- Give every write an `expect`, and check the game code that proves each offset, size and call you
  rely on. A version that differs is then left alone instead of being broken.
- If the game's code really changed too much for one pattern, write a variant for that generation of
  the code. It is still found by pattern, and only one variant may match a version. Say in a comment
  what changed.
- `[builds]` names the versions you tested. It is not the list of versions the patch works on.

**Before you commit**

1. `python3 patch.py check` reports 0 problems.
2. Try the patch on every version you have.
3. Take each of those versions out of the file in turn. The patch must still apply by pattern alone
   and write the same bytes to the same places.
4. Say in the commit which versions you tried and which you couldn't.

When you change an older patch that is tied to one version, make it general in the same work.
The guide to every key is in `README.md`.
