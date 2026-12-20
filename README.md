# XeniOS game patches

A patch changes a game while it runs: a number, an instruction, or code of your own. With a few such
changes a game fills any screen, draws sharper or runs above 30 frames a second. XeniOS ships every
file in `patches/`, and you can change any of them, or write one, without building anything.

```toml
[[patch]]                         # one switch on the game's Patches screen
    name = "Uncapped frame rate"  # what the switch is called
    [[patch.be32]]                # write a 32-bit number into the game's memory
        address = 0x837ca13c      # here
        expect = 0x00000002       # but only if this is there now (otherwise the patch is left out)
        value = 0x00000000        # this
```

That is the first change of Grand Theft Auto V's frame rate patch: the game waited 2 screen
refreshes before showing each frame, and now waits none.

## Use a patch

Use the patches bundled with your app when running XeniOS 2.4.4 or earlier.
Older versions may ignore `read` and `null_terminated` or reject relative symbols.
Copying newer files into those versions can write the wrong value.

Each game has a folder in the app's **patches folder**, named like its folder here
(`patches/halo_3/`), holding its patch file (`halo_3.patch.toml`).

| Device | The patches folder |
| --- | --- |
| iPhone, iPad | The **Files** app: **On My iPhone** (or iPad) › **XeniOS** › **patches** |
| Mac | `~/.local/share/Xenia/xenios-patches` (Finder: **Go › Go to Folder**) |

To turn a patch on or off: open the game's page, then **Patches**, and use the switch. The app keeps
your switches in `switches.toml` in that folder, so they survive a newer patch file. A game file you
put in the folder is used whole, in place of the one the app carries.

**Contents:** [Your first change](#your-first-change-in-five-minutes) ·
[The ladder](#the-ladder) · [Finding where to patch](#finding-where-to-patch) ·
[Check and share](#check-and-share) · [Every key](#every-key) ·
[When it doesn't work](#when-it-doesnt-work)

## Your first change in five minutes

You need Halo 3 and nothing else. Its **16x anisotropic filtering** patch, on by default, keeps
floors and walls sharp when you see them at a slant. You will turn it down to see what it does.

1. Download [patches/halo_3/halo_3.patch.toml](patches/halo_3/halo_3.patch.toml) (**Raw**, then
   save) and open it in any text editor.
2. Find `name = "16x anisotropic filtering"`. A few lines below it is:

   ```toml
                   li      r5, 0x10                    # the level for textures the game filters anisotropically: 16 (was addi r5, r29, -2: the game's own level)
   ```

   `0x10` is 16 written in hex. Change it to `1`.
3. In the patches folder, make a folder `halo_3` and save the file in it as `halo_3.patch.toml`.
4. Start Halo 3. The ground in front of you turns blurry a few steps ahead. Change `1` back to
   `0x10` (or delete your file) and it is sharp again.

That is the whole loop: change the file, put it in the folder, start the game. Everything below
is the same loop with bigger changes.

## The ladder

Each rung is a complete example from a file in this repository. Take only the rungs you need.

### Change a number

When the game keeps a setting in memory: a frame wait, a size, a distance. From GTA V's
**Uncapped frame rate**:

```toml
    [[patch.be32]]
        address = 0x837ca13c
        value = 0x00000000
        expect = 0x00000002
```

- `be32` is a 32-bit whole number. `be8`, `be16` and `be64` are smaller and larger ones, `f32` and
  `f64` numbers with a point (`value = 1.7777778`), `string` text, `array` bytes in hex.
- `expect` is what must be there. On a version where it isn't, the patch is left out instead of
  breaking the game.

**Try it:** in GTA V's file, change `expect = 0x00000002` to `0x00000003`. The Patches screen now
shows the patch as not applied, and the log says what was there: that is `expect` at work.

### Replace one instruction

The game's code is instructions for its processor, one per four bytes. Halo 3's **No motion
blur** puts one of its own in place of the one that reads the blur switch:

```toml
[[patch]]
    name = "No motion blur"
    desc = "Turns off the blur when the camera turns, as Halo 3 in MCC can. It costs about a tenth of the graphics work at the larger picture sizes."
    author = "xenios-jp"
    is_enabled = false

    [[patch.asm]]
        at = "code_8215333c"
        expect = "lbz r11, 0(r11)"
        code = '''
                li      r11, 0                      # the per-view motion blur switch reads as off (was lbz r11, 0(r11))
        '''
```

- `at` is where it goes: an address, or a name from the file's `[symbols]` (two rungs down).
- `expect` is the instruction there now; `code` is what replaces it. `li r11, 0` means "put 0 in
  register 11", the register the game was about to load the switch into.
- The processor is a PowerPC; every instruction `code` can use is in the table at the top of
  [patch.py](patch.py), and any PowerPC manual explains them.

**Try it:** turn **No motion blur** on in the app and turn the camera fast.

### Several instructions, with labels

When the change needs new code, it goes somewhere the game doesn't use (a "cave"): memory that is
all zeros, or a function the game never calls. Halo 3's **Fill Screen** applies the picture size
the player picks:

```toml
    [[patch.asm]]
        at = "cave+0x770"
        code = '''
                lis     r11, ha(cave+0x7b0)       # picture size cave: write the list in the size request, if there is one, then the resize cave
                lwz     r10, lo(cave+0x7b0)(r11)
                cmpwi   r10, 0
                beq     cave+0x170
                lwz     r9, 0(r10)
                mtctr   r9
        l1:     lwz     r8, 4(r10)
                lwzu    r7, 8(r10)
                stw     r7, 0(r8)
                bdnz    l1
                li      r9, 0
                stw     r9, lo(cave+0x7b0)(r11)
                b       cave+0x170
        '''
```

- One instruction a line, `#` starts a comment, `l1:` names a line to branch to.
- A branch goes to a label, an address, or a name plus an offset (`b cave+0x170`).
- `ha(place)` and `lo(place)` are the two halves of a place's address, for `lis` with `lwz`,
  `stw` or `addi`. The app fills them in when the game loads, wherever `cave` turned out to be.
- `.long 0x3F800000` and `.float 1.0` put a word of data in the block.
- Before writing over a function, check what is there: `[[patch.expect_hash]]`
  ([Every key](#patchexpect_hash)) holds its SHA-256, so the file doesn't carry the game's code.

**Try it:** `python3 patch.py check patches/halo_3/halo_3.patch.toml`. Misspell an instruction and
run it again: it names the line and what is wrong.

### A value that follows the screen's shape

The app knows the screen's shape, its width over its height: 1.78 for 16:9, about 2.17 for an
iPhone on its side, 1.33 for an iPad, 0.46 for an iPhone upright. From GTA V's **Fill Screen**:

```toml
[[patch]]
    name = "Fill Screen"
    code = "live"
    size_request = 0x83cd8000
    desc = "Fits the picture, HUD and menus to the screen's shape, wider, narrower or upright, and follows it when the device is turned, folded or unfolded. With the larger EDRAM the game draws 1600x896 instead of 1280x720. Turns on by itself."
    author = "xenios-jp"
    is_enabled = false
    builds = ["disc"]
    aspect_auto = true
    aspect_min = 0.45
    aspect_max = 2.4

    # The game's own wide screen ratio: cameras and the HUD's layout
    [[patch.f32]]
        address = 0x82000ec8
        value = 1.7777778
        aspect_side = "fit"
        aspect = "ratio"
        expect = 0x3FE38E39
```

- `aspect_auto = true`: the app turns the patch on whenever the screen isn't 16:9, and rewrites
  every `aspect` entry each time the shape changes. `is_enabled = false` beside it keeps the patch
  off in other emulators.
- `aspect = "ratio"` writes the shape itself. `"scale"` multiplies `value` by how much wider than
  16:9 the screen is (1280 becomes 1568 at 2.17); `"inverse"` divides by it.
- On a 16:9 screen nothing is written: the game is exactly as it was.

**Try it:** run GTA V on an iPhone and turn it from side to upright.

### A picture size the player picks

Every game with a Fill Screen has one **Picture** setting: the player picks the Screen (Fill or
16:9), the Quality (Original, Medium, High or Auto) and MetalFX, for that game. The file says what
each choice does, in one block. Midnight Club: Los Angeles's:

```toml
[picture_setting]
screen = "Fill Screen"                   # Screen: Fill. This patch is part of the setting, not a switch
levels = ["original", "medium", "high"]  # the Quality levels its sized entries have
edram = ["medium", "high"]               # the levels that need 40 MB of EDRAM; never original
metalfx = true                           # MetalFX may enlarge the picture, with the file's [scene]
alternatives = ["1920x1080 Resolution"]  # patches that set the size themselves: never on with ours
```

The app takes 40 MB of EDRAM only at a level that needs it, so Original is always the console's own
picture with the console's own memory. Auto is Original on an iPhone and Medium on an iPad; on a Mac
High, or Medium where High would draw more than the Mac's GPU holds at full speed; never a level
that needs more memory than the device has free. The player sees what each level gives and costs in
plain words, never these keys. No switch may change the size, the EDRAM or MetalFX by itself:
`patch.py check` refuses one.

An entry with three values is the picture's size at Quality High, Medium and Original. From GTA
V's **Fill Screen**:

```toml
    [[patch.be32]]
        address = 0x83cd8008
        value = 0x00000640  # width wanted
        edram = "extended"
        value_medium = 1360
        value_original = 1280
        expect = 0x00000000
```

To change size while the game runs, the patch names a word, `size_request = 0x83cd8000`. When the
player picks another size, the app writes there the address of a list: a count, then that many
pairs of address and value. The patch's own code (Halo 3's is the block two rungs up) writes the
values, clears the word, and has the game make its pictures again.

**Try it:** in GTA V, change **Picture** > **Quality** while the game runs.

### No frame rate limit

Remove what holds the game to 30 or 60, then fix what ran by the frame. GTA V's begins:

```toml
[[patch]]
    name = "Uncapped frame rate"
    desc = "No frame rate limit, for screens above 60 Hz. The game keeps its speed, and loads in about half the time."
    author = "xenios-jp"
    is_enabled = true
    builds = ["disc"]
    refresh_cap = false

    [[patch.be32]]
        address = 0x837ca13c
        value = 0x00000000
        expect = 0x00000002

    [[patch.asm]]
        at = 0x829895ac
        expect = "li r3, 2"
        code = '''
                li      r3, 0
        '''
```

`refresh_cap = false` tells the app the game no longer needs 60 screen refreshes a second to keep
time. The rest of the patch fixes the sound wait and the clocks that ran slow without the limit.
A game that runs a fixed number of steps a second (Halo 3) keeps them, and its C code draws the
frames in between.

**Try it:** turn it off and on in GTA V on a 120 Hz screen.

### Your own code in C

When a change is more than a few dozen instructions, write it in C. The sources sit in the game's
folder, with the code file built from them beside the patch file:

```
patches/halo_3/halo_3.patch.toml
patches/halo_3/stubs.S          assembly the game's code jumps into
patches/halo_3/uncap.c          the C
patches/halo_3/uncap.code.toml  built from them by patch.py; the app reads this
```

Halo 3 names the code and jumps into it:

```toml
[code]
uncap = { file = "uncap.code.toml", sources = ["stubs.S", "uncap.c"] }
```

```toml
    [[patch.asm]]
        at = "at_wrap_simulation_ticks"
        expect = "mflr r12"
        code = '''
                b       wrap_simulation_ticks
        '''
```

- A patch with `code = "uncap"` places the code; its functions' names (`wrap_simulation_ticks`) work
  in any block, as branch targets and in `ha()`/`lo()`.
- After changing the C, run `python3 patch.py build halo_3`. It needs LLVM (clang with the PowerPC
  target, ld.lld, llvm-strip: `brew install llvm lld` on a Mac). `check` fails when the code file is
  older than its sources.
- Drop the patch file and the `.code.toml` into the game's folder together. The app never sees C.

**Try it:** `python3 patch.py build halo_3` rebuilds `uncap.code.toml`. With the LLVM it was built with
(clang 23, ld.lld 17), `git diff` shows no change.

### One patch for every version, and calling the game

An address is right for one version of a game. A **pattern** finds the place by its bytes, so the
same patch works on every version that has them. From Halo 3's `[symbols]`:

```toml
fill_82195e88 = { pattern = "7D 88 02 A6  ?? ?? ?? ??  94 21 ?? ??  7C 7F 1B 78  7C 9E 23 78  7C BD 2B 78  3D 80 ?? ??  39 8C" }  # 82195E88
nt_allocate_virtual_memory = { pattern = "2C 03 00 00  41 80 ?? ??  38 E0 00 03  80 78 ?? ??  38 C0 ?? ??  38 A1 00 80  38 81 00 68", at = -4, ea = true }  # 8270D6B4
```

- `??` is any byte: use it for every byte that holds an address or a distance. The pattern must be
  found exactly once.
- `at` moves from where the bytes start. `ea = true` takes the place the instruction there points
  to: the function a `bl` calls, or the address a `lis` and a load build.
- A patch file's names work in blocks (`at = "fill_82195e88+0x150"`) and in C: Halo 3's `uncap.c`
  declares `extern char nt_allocate_virtual_memory[];` and calls the game's own function through
  its stubs.
- On a version the file doesn't list, the app tries a patch only if every place is found by
  pattern and every write has `expect`; then it checks each one.

**Try it:** Halo 3's file lists two versions, Games on Demand and the disc, and its patches name
neither: every one applies to both, from the same lines.

### What a file can ask of the app

These are keys of the file or of a patch; the app does the work.

- `[picture_setting]` `edram`: 40 MB of the console's fast picture memory instead of 10, for larger
  pictures, at the levels it lists. Mark the entries that need it with `edram = "extended"` and the
  ones that don't with `edram = "standard"`; widths are multiples of 80.
- `[picture_setting]` `metalfx = true` and `[scene]`: MetalFX enlarges the picture over time when the
  player turns it on.
  `[scene]` says where the game keeps its camera. Halo 3's:

  ```toml
  [scene]
      camera = 0             # vertex constant of the world to screen matrix
      near = 0.0078125       # its near plane
      held_near = 0.025      # near plane of the gun and hands
      held_depth = 0.04      # nothing else is drawn this close
      held_place = 16        # vertex constant of the matrix placing them
      cut_distance = 1.5
  ```

- `[[picture]]`, `[[effect]]` and a patch's `effect = "hdr"`: effects drawn on the game's picture in
  Metal shader code, such as Halo 3's **Sun Shafts**, **Water Reflections** and **HDR** (an effect
  with `hdr = "hdr_gain"` makes the picture brighter than white on a screen that can show it).
- `[hud]`: where the HUD is, so the frame rate counter keeps out of it.

[Every key](#every-key) has each table in full. Halo 3's file is the worked example of all of them.

## Finding where to patch

To find a new place you need three things, and none comes from this repository:

1. **The game's executable**, `default.xex`, from your own copy of the game.
2. **A disassembler** that reads Xbox 360 executables, to read its code. Search the game's code for
   what you are after: the number 1280 for a picture width, the float 1.7777778 (`3F E3 8E 39`) for
   16:9, a call that waits for the screen.
3. **Patience**, or an agent: an assistant program that can run a disassembler for you. Give it this README as its only
   instructions, and ask in one message:

   > Here is README.md of the XeniOS game patches repository, and the game's default.xex. Make a patch
   > for this game that [fills any screen shape / removes the frame rate limit / turns off motion
   > blur]. Write it as `patches/<game>/<game>.patch.toml`, find places by pattern where you can, give
   > every write an `expect`, and run `python3 patch.py check` until it reports 0 problems.

Then run the game with your file in the patches folder and look: on a 16:9 screen it must look
exactly as without the patch.

Nothing taken from a game goes in this repository beyond what a patch needs: no executables,
disassembly, function lists or captures.

## Check and share

```sh
python3 patch.py check                                       # every file: do this before a pull request
python3 patch.py check patches/my_game/my_game.patch.toml    # one file, and notes on writes without expect
python3 patch.py new my_game                                 # start a new game's file
python3 patch.py test                                        # the tool's own tests
```

It needs Python 3.11 or later and nothing else. Each message names the file, line and patch, and
says what to write instead. To share a patch:

1. Fork this repository on GitHub and add or change `patches/<game>/` in it.
2. `python3 patch.py check` reports 0 problems.
3. Open a pull request: say which versions of the game you ran it on, on which screens, and what you
   couldn't try. Put your name in the patch's `author`.

**Upgrading an old patch.** Older files write instructions as numbers at a fixed address. Halo 3's
16x anisotropic filtering, written that way, for one version only:

```toml
    [[patch.be32]]
        address = 0x82195fd8
        value = 0x38A00010
```

The same change as Halo 3 ships it: the function found by a pattern (`fill_82195e88` above), the
instruction written out, and what must be there first:

```toml
    [[patch.asm]]
        at = "fill_82195e88+0x150"
        expect = "addi r5, r29, -2"
        code = '''
                li      r5, 0x10                    # the level for textures the game filters anisotropically: 16 (was addi r5, r29, -2: the game's own level)
        '''
```

The two give the same word: `python3 -c "import patch; print(hex(patch.assemble('li r5, 0x10', '0')[0][0]))"`.

## Every key

A file is `patches/<game>/<game>.patch.toml`, the folder named after the title in lowercase
snake_case (`call_of_duty_world_at_war`). The app reads nothing that isn't listed here.

### The top of the file

| Key | Type | Default | Example |
| --- | --- | --- | --- |
| `title_name` | text, required | | `title_name = "Halo 3"` |
| `title_ids` | list, required | | `title_ids = ["4D5307E6"]`: every title ID the game shipped under |
| `[builds]` | table, required | | every version the file knows, by its Game version (below) |
| `[symbols]` | table | | named places (below) |
| `[code]` | table | | compiled code (below) |
| `[picture_setting]` | table | | the game's Picture setting: Screen, Quality, MetalFX (below) |
| `[scene]`, `[hud]` | table | | the camera and the HUD (below) |
| `[[picture]]`, `[[effect]]` | list | | frame effects (below) |
| `[[patch]]` | list | | one per switch on the Patches screen |

### `[builds]`

| Form | Meaning |
| --- | --- |
| `stock = { hash = "19EB90F06A070ED6" }` | A version: its Game version, the "module hash". The name (`stock`, `disc`, `tu10`) is yours. |
| `stock = { hashes = ["19EB...", "3FE7..."] }` | One version that shipped as several. |
| `engine = { hash = "...", module = "bin/engine_360.dll" }` | A secondary module. Use its path from the game folder so the copy check can find it. |

When several modules share a filename, include the game directory, as in
`hl2/bin/Client_360.dll` and `portal/bin/Client_360.dll`. Give each patch its
`builds` list. A file for just one secondary build can omit that list.

A listed hash still identifies its build. For an unlisted secondary module, the
loader matches the title and trailing path components, ignoring case and slash
direction. Each write needs a unique pattern and an `expect` or `expect_hash`
check. If two variants of the same switch match, the loader skips both.

### `[symbols]`

| Form | Meaning |
| --- | --- |
| `name = { pattern = "7D 88 ?? ??  39 60", at = 8 }` | Where the bytes are, plus `at` (default 0). `??` is any byte; spaces don't count. Starts and ends with a fixed byte; found exactly once. |
| `name = { pattern = "...", tu1 = 0x82123456 }` | On build `tu1`, this address; the pattern must still match there. |
| `name = { stock = 0x82123456, tu1 = 0x82123500 }` | An address per build, where no pattern is safe. |
| `name = { pattern = "...", at = 4, ea = true }` | The place the instruction there refers to: a `b`/`bl` target, or the address a `lis` and a load, store or `addi` make. |

### Reading a field at load time

A symbol with `read` captures a value from the original module before any patch writes.
For example, a PowerPC `lwz` instruction can keep the same registers across title updates
while its signed displacement changes. Match the surrounding bytes and read the displacement.

```toml
[symbols]
player_function = { pattern = "80 7F ?? ?? 2F 83 00 00" }
health_offset = { base = "player_function", at = 2, read = "s16" }

[[patch]]
name = "Use the current field"
    [[patch.asm]]
    at = "player_function+8"
    expect = "nop"
    code = "lwz r4, lo(health_offset)(r31)"
```

This is a synthetic example. Verify the pattern, registers and instruction being replaced for
your game. The displacement is the last two bytes of the first instruction. A load of
`0x0128(r31)` produces `0x0128`, and `0xFFFC(r31)` produces `-4`.

* All reads are big-endian. Use `be8`, `be16`, `be32`, `be64` for unsigned integers,
  `s8`, `s16`, `s32`, `s64` for signed integers, or `f32`, `f64` for floating point.
* Use `base` with an address symbol, put `read` on the pattern itself, or supply the exact
  read address per build, e.g. `speed = { stock = 0x82001000, read = "f32" }`.
  `at` offsets the base or match. Per-build addresses already include that offset.
  Keep `ea` on a separate address symbol. A capture cannot serve as another read's base.
* Use `value = "health_offset"` in an integer entry, `value = "health_offset+4"` for the
  next field, or `address = "data+health_offset"` to offset a known address. Integer
  terms must fit a signed or unsigned 32-bit word. A direct `be64` copy preserves all
  64 bits. A float goes in a matching float entry, e.g. `value = "speed"` in `patch.f32`.
  Symbolic values cannot also have relocations, aspect scaling or picture-size overrides.
* The whole dependent patch is skipped for missing or ambiguous matches, reads outside
  the module, incompatible types and out-of-range writes. Captures stay fixed for that
  module load. They do not follow pointers or track live game state.

### `[[patch]]`

| Key | Type | Default | Example and meaning |
| --- | --- | --- | --- |
| `name` | text | | `name = "Fill Screen"`. Two patches share a name only with `builds` that don't overlap. Names: `Fill Screen`, `Uncapped frame rate`, `No motion blur`, `No depth of field`, `No bloom`, `No MSAA`, `No FXAA`, `No lens flares`, `16x anisotropic filtering`, `1280x720 resolution`; `60 FPS` only where more breaks the game. |
| `desc` | text | | what the player gets, in a sentence or two |
| `author` | text | | `author = "you"` |
| `is_enabled` | true/false | `false` | on until the player turns it off. Options that change the look stay off. |
| `builds` | list | all | `builds = ["disc"]` |
| `aspect_auto` | true/false | `false` | Fill Screen: on whenever the screen isn't the game's shape. Keep `is_enabled = false` beside it. |
| `aspect_base` | number | `1.7777778` | the shape the game draws at without the patch |
| `aspect_min`, `aspect_max` | number | none | `aspect_min = 0.45`: the screen's shape is held within these |
| `aspect_fit_base` | number | `aspect_base` | the shape the fit side's values are for: `1.3333334` for a 4:3 mode |
| `aspect_native_min` | number | just above `aspect_base` | `1.85`: the native side only from this shape up |
| `size_request` | place | none | `size_request = "cave+0x7b0"`: the word the app writes picture size lists to. The Picture setting's screen patch only |
| `edram` | text | | `"extended"`: 40 MB of EDRAM where the device allows. Only on an alternative of `[picture_setting]` |
| `refresh_cap` | true/false | `true` | `false`: the game keeps time without 60 refreshes a second |
| `effect` | text or list | | `effect = "hdr"`: the file's `[[effect]]`s the patch turns on |
| `effect_requires` | list | | For a host effect with no guest writes, `["light", "postprocess"]` lets an unlisted build use it only if every named pattern in `[symbols]` resolves uniquely. Listed builds keep their usual checks. Older loaders ignore this key and leave the effect off on unlisted builds. |
| `code` | text or list | | `code = "uncap"`: the `[code]` the patch places |
| `replaces` | list | | names of older patches this one does the same as (read by people, not the app) |

A patch applies whole or not at all. A Fill Screen that the app turned on by itself gets
everything but `effect`.

### Entries: `[[patch.be8]]` `be16` `be32` `be64` `f32` `f64` `string` `u16string` `array`

| Key | Type | Example and meaning |
| --- | --- | --- |
| `address` | place | `0x82000ec8`, `"cave"`, `"cave+0x7b0"` |
| `value` | per type | `value = 0`, `1.7777778`, `"text"`, `"60000000"` (array: hex). A table is one value per build: `value = { stock = 1, tu1 = 2 }`. Required also with `b`/`bl`/`ha`/`lo`. |
| `null_terminated` | boolean | For `string` and `u16string`, `true` appends a zero byte or UTF-16 zero code unit unless already present. Off by default. Include the terminator in any `expect` and reserve space for it. |
| `expect` | number or hex | `expect = 2`, `expect = "39 60 00 01"`; `??` is a byte that may be anything (not only `??`) |
| `builds` | list | the entry only for these builds |
| `b`, `bl` | place | the word becomes a branch (and link) from here to there |
| `ha`, `lo` | place | the low 16 bits of `value` become the high (adjusted) or low half of its address; `lo = "a-b"`, the distance. 2- and 4-byte entries. |
| `aspect` | `"ratio"`, `"scale"`, `"inverse"` | follows the screen's shape R: R, `value` × k, `value` / k, with k = R / `aspect_base` (R / `aspect_fit_base` on the fit side); whole numbers rounded. `f32`, `f64`, `be16`, `be32`. |
| `aspect_add` | number | added after scaling: a margin that keeps its size |
| `aspect_lo`, `aspect_hi` | number | the shape this entry uses is held within these |
| `aspect_at` | `"start"` | written once for the screen the game started on |
| `aspect_side` | `"native"`, `"fit"` | the native side is the game's own wide mode on the screen it started on, at least `aspect_native_min`; the fit side (usually its 4:3 mode) is for every other shape, and stays until the screen is back at the game's shape. Plain entries with a side are written while that side is in use. |
| `value_medium`, `value_original` | number | the Medium and Original picture sizes; `value` is High. `be32` and `f32`, not with `aspect`. |
| `edram` | `"standard"`, `"extended"` | the entry only with 10 MB, or only with 40 MB |

### `[[patch.asm]]`

| Key | Type | Example and meaning |
| --- | --- | --- |
| `at` | place | `at = "cave+0x770"` or `at = 0x83768810`: where the first instruction goes |
| `code` | text | one instruction a line; `label:`; `#` comments; `.long` and `.float` for data |
| `expect` | text or number | `"zeros"`; hex bytes of the whole block (`"7D 88 02 A6  91 81 ?? ??"`); for one instruction, the instruction (`"mflr r12"`) or a number |
| `builds`, `edram` | | as on an entry |

Registers are `r0`–`r31`, `f0`–`f31`, `cr0`–`cr7`. Numbers are decimal or `0x` hex, may be negative,
and must fit where they go. A branch to another name than the block's own is filled in when the game
loads (only `b` and `bl`); a conditional branch stays on the block's own name. `ba`/`bla` take an
address within 32 MB of 0. Code is ASCII; comments may hold anything. Any other key leaves the patch
out.

A patch's blocks are written after its own `be32` entries, each in the file's order. To change one
word of a block for some builds or one EDRAM size, write a second block below it, not a `be32` entry.

### `[[patch.expect_hash]]`

| Key | Type | Example and meaning |
| --- | --- | --- |
| `at` | place | `at = "cave"` |
| `size` | number | `size = 352`: bytes |
| `sha256` | text or list | the range's SHA-256 on each known version; nothing is written unless one matches |
| `builds` | list | as on an entry |

Every entry and block inside the range counts as checked. It is also the check for a few bytes that
differ by version, such as a branch: each version's exact bytes, where `"48 ?? ?? ??"` would pass any
branch.

### `[code]` and the code file

| Form | Meaning |
| --- | --- |
| `uncap = { file = "uncap.code.toml", sources = ["stubs.S", "uncap.c"] }` | The code's name, the file `python3 patch.py build` writes, and its sources in order (assembly first). |

The code file is generated; don't edit it. It holds `sources_sha256` (of the sources it was built
from), `size` (the memory the code takes, up to 16 MB), `[symbols]` (the offsets of its functions)
and entries at `name+offset`: `[[array]]` with the bytes, and `[[be32]]` with `b`, `bl`, `ha`, `lo`
or `addr32` for words that depend on where things land. The app places the block after the game's
image, before the patch's own entries. Its names can't repeat a `[symbols]` name. The build compiles
for the Xbox 360's 32-bit big-endian PowerPC without its vector unit, no position-independent code,
`-Os` for C; the flags are in patch.py.

### `[picture_setting]`

| Key | Type | Default | Example and meaning |
| --- | --- | --- | --- |
| `screen` | text | | `screen = "Fill Screen"`: the patch that is the setting's Screen: Fill. The player sees no switch for it |
| `levels` | list | | `["original", "medium", "high"]`: the Quality levels; `original` always, `medium` where entries have `value_medium` |
| `edram` | list | none | `["medium", "high"]`: the levels that need 40 MB of EDRAM. Never `original` |
| `metalfx` | true/false | `false` | MetalFX may enlarge the picture, with the file's `[scene]` |
| `alternatives` | list | none | patches that set the picture's size themselves (Canary's `1920x1080 Resolution`): off by default, and never on with the screen patch |

`patch.py check` fails a file where any other patch has `edram`, `metalfx`, `size_request` or sized
entries, or a resolution patch isn't an alternative.

### `[scene]`

| Key | Type | Meaning |
| --- | --- | --- |
| `camera` | number or list | the first vertex shader constant of the world-to-screen matrix |
| `camera_columns` | true/false | the matrix is stored by columns |
| `view`, `view_columns` | number, true/false | if `camera` is only the projection: the view matrix |
| `place`, `place_columns` | number, true/false | if `camera` goes from each object to the screen: the matrix placing the object |
| `near` | number | the near plane |
| `held_near`, `held_depth`, `held_place` | number | a gun or cockpit drawn with its own projection: its near plane, the depth only it is drawn at, its placing matrix |
| `cut_distance` | number | how far the camera may move in a frame without counting as a cut |

Find them in a capture of a frame (the game's menu: **Capture Frame for GPU Lab**), and keep the
capture out of this repository: it holds the game's shaders and textures.

### `[hud]`

`top_left`, `top_right`, `bottom_left`, `bottom_right`: each `[width, height]` in parts of the
picture's height. `top_left = [0.28, 0.11]`.

### `[[picture]]` and `[[effect]]`

| Key | Meaning |
| --- | --- |
| `[[picture]]` `name`, `from` | a copy the game makes of its picture as it draws: `from = "color0"`, `"color1"` or `"depth"` |
| `follows` | the game makes no other copy between the one before and this |
| `divisor` | this many times smaller than the first (1 to 16) |
| `[[effect]]` `name` | what a patch's `effect` names |
| `source` | Metal shader code |
| `[effect.values]` | `shaft_strength = 1.8`: constants of the source |
| `[effect.vertex_constants]`, `[effect.pixel_constants]` | `h3_sun = 233`: a constant of the game's shaders, read when a step runs |
| `hdr` | `hdr = "hdr_gain"`: the texture that says how much brighter than white each pixel shows; its steps run only on such a screen |
| `[[effect.texture]]` `name`, `format`, `scale`, `cube` | a texture the steps make: `format = "rg11b10f"`, `scale = 0.25` of the picture, or `cube = 256` texels a side |
| `[[effect.step]]` `at` | `"before low"` or `"after normal"`: by a `[[picture]]` |
| `run`, `read`, `write` | the function, and the pictures, textures or targets (`"color0"`) it reads and writes |
| `draw`, `group` | `draw = true`: drawn over the game's targets; `group = 16`: threads a group |
| `[[effect.replace]]` `shaders`, `fetch`, `texture`, `title` | in draws with these pixel shaders, texture fetch `fetch` reads `texture` instead; steps read the game's own as `title` |

## When it doesn't work

| You see | It means | Do this |
| --- | --- | --- |
| **Not for your version of the game** | the file doesn't list this version, and a place isn't found by pattern or a write has no `expect` | **Ask for Support** on the game's page opens an issue with the game, its title ID and version |
| game code changed | an `expect` or `expect_hash` doesn't match this version | the log names the address and what was there; fix the pattern or `expect` |
| no version of this patch for this version of the game | the patch's `builds` leave this version out | add the version to `[builds]` and the patch |
| the patch can't be read | a key or value the app doesn't know, or an instruction it can't read | `python3 patch.py check` names the line |
| the patch's code file can't be read / can't be placed | the `.code.toml` is missing or out of date | put it beside the patch file; `python3 patch.py build <game>` |
| **No Patches** / None of the patch files is for title ID … | the folder or file name, or `title_ids`, is wrong | the folder is `<game>/<game>.patch.toml`, its `title_ids` has the game's |
| Uses … from the patches folder | your file is used in place of the app's | delete yours to go back |
| a game that starts filled but doesn't follow a turn | something is worked out once | make the game work it out at each use, or `aspect_at = "start"` |
| a strip at the right edge with 40 MB of EDRAM | a width that isn't a multiple of 80 | round it |

**The Game version** is on the game's page, under **Patches** (tap it to copy). **The title ID**
is in the issue **Ask for Support** opens, and `python3 patch.py new my_game default.xex` reads it
from the game's executable.

Every message of `patch.py` says where and what to write instead; `python3 patch.py` alone lists the
commands.
