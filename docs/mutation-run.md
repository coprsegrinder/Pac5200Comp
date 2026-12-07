# The mutation run of the modernization (Step 76)

`tools/mutation_run.py` makes small changes to the program's source, one at a time (`==` to `!=`, `<` to `<=`, `+` to `-`, `true` to `false`, a number plus one), builds the module's tests and runs them. A change the tests notice is *killed*; one they do not is a *survivor*: either it changes nothing the program does (an *equivalent* change) or it is a gap in the tests. The changes are chosen by a seeded shuffle (the module's name), so a run can be repeated; the tool puts every file back as it was. Run it with `python -I tools/mutation_run.py --per 25 [--only module,...]`; it must not run while anything else builds (one build folder), and the shader chain's part takes about 35 minutes (it draws).

## 1. The result

25 viable changes in each of 13 modules (the modernization's `src/port/app` headers), 325 in all.

| Run | Noticed | Survived |
|---|---|---|
| First (before the work of this step) | 205 | 120 |
| Last (after it) | 272 (84 %) | 53 |

Per module, last run: settings 22/25, menu 24, picture_fit 20, png 19, slang 19, toast 21, achievement_file 24, achievements 21, haptics 21, controls 24, pads 21, sound 20, gl_chain 16.

## 2. What the first run showed, and what was done

- **Pictures** (menu, toast, controls): the tests checked parts of a picture; they now also compare a checksum of every pixel of 110 pictures (`tests/pinned_pictures.hpp`, made by `test_pinned_pictures --write`). If a picture changes on purpose, regenerate the table and look at the pictures. Menu 12 to 24 noticed, toast 10 to 21, controls 8 to 24.
- **Sequences** (haptics, sound): the effects and the light of seven scripted games, and the filters (tones and noise), the chime and the gain, are checksummed the same way (`test_haptics`, `test_filter`).
- **The 27 achievements**: the table (names, descriptions, hidden, counter, target) is checksummed; the board-cleared reading of the RAM is tested.
- **PNG, slang**: three one-pixel and one-wide/high files in the vectors (`tools/gen_png_vectors.py`); the refusal of every header field; the defaults of a pass the preset says nothing of; blanks before a layout's bracket.
- **Settings**: a file of 1, 1023, 1024, 1025, 2049, 65536 and 300000 bytes is read whole (the last only so far).
- **Pads**: the "share" flag of every routing case. **Menu**: a closed menu takes no command.
- **Shader chain**: names (an alias, `Pass<n>`, `Source`) reach their own pass; `PassFeedback<n>`; a floating-point pass format keeps a value above 1; a preset naming a missing shader, a missing texture, an unknown sampler or a sampler that only begins like an alias is refused and nothing stays loaded.

## 3. The survivors that are left (53), and why

The grouping below is my reading of each line, not a proof for every one; the sound filter item (the last in this list) was worked out by a calculation.

- **Equivalent** (nothing the program does changes): the size of an array or loop that only has to be big enough (`toast` cup 12, `canvas_downsample` sum[3], `png` order[19], `gl_chain` quad[2][4][6] and the attribute loop, `controls` icon loop to 3); an initial value that is always overwritten before it is read (`picture_fit` x, `slang` initial/values, `png` depth, `achievements` score/fruits/assisted); `<` against `<=` where the next element is blank or past the data (`settings` 40/63/83, `slang` 79/226/261, `canvas_downsample`, `sound` 40/181, `toast` 50/61); a limit the game never exceeds (`achievements` combo `<= 4`, the game's combo is at most 4); a boundary of two equal values (`haptics` 162/183/184).
- **Return of an error already covered by an earlier test** (the same message is given by another path): `png` 37/121/210, `gl_chain` 84, 119, 159.
- **Not reachable by a test without a pad or a long run**: `pads` dead zone 12000 (an input of main.cpp), `achievement_file` count frames 600, `pads` 143/157/196 (the path is reached but the result is the same: no pad present).
- **Equivalent, shown by a calculation**: `sound.hpp:146`, the sign of the `b1` term of the biquad. The one line serves both filters of the Warm mode; with the sign changed in both, the cascade gives the same output (checked on noise by a simulation, to 1e-12, and in the program through the pinned noise test, which still passes). It is therefore not a gap.

## 4. How to read a new survivor

Look at the line. If the change leaves the program's output as it was, write why here; if not, write the test that fails with it and put it in the module's tests. Never remove a test to make a survivor go away.
