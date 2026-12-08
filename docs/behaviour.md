# Behaviour (Stage 95)

What the original game does, its interfaces, and where the port differs. Rules and numbers come from the analysis (the findings named); the port equals the original frame by frame on the compared runs (`testing-and-equivalence.md`).

## 1. The course of a game
- **Title screens:** `*` chooses one or two players, `#` steps the game level (0, 1, 2, then the even levels 4 to 12, back to 0), START begins (F-361).
- **A round:** the start jingle, then play. Each player starts with 3 lives. Two players take turns, changing after a death.
- **A board** is cleared at 260 dots and pellets; it gives one life more. After the second board the intermission movie plays (`state-and-algorithms.md` section 1.2).
- **Game over** after the last life: the title screens return. The high score stays in memory until the machine is switched off; RESET keeps it (F-288).

## 2. Rules
| Subject | Behaviour | Details |
|---|---|---|
| Dots | 10 points; Pac-Man pauses one pass for each | F-277 |
| Power pellets | 50 points; ghosts turn blue and reverse for 6 seconds or less by level, then flash; on board 17 and from board 19 on the blue state does not end by itself (F-519) | F-277 |
| Ghosts eaten | 200, 400, 800, 1,600 after one pellet; the eyes go home | F-277 |
| Bonus fruit | appears after 80 and after 160 dots; 100 to 5,000 points by level | F-476 |
| Extra life | once per player, at 10,000 points | F-196 |
| Collision | a ghost within a few pixels: on the middle row by position, elsewhere by the hardware's collision flags | F-277 |
| Speed | an accumulator per object gives more or fewer than one step per pass; the values depend on level, dots left, fright and the ghost house | `state-and-algorithms.md` section 2.1 |
| Ghost choice at a junction | never reverses; heads for its target, the longer axis first; flees when frightened | section 2.2 there |
| Scatter and chase | change at fixed seconds by level; ghosts reverse when a chase starts | section 2.3 there |
| Random numbers | used when a ghost's target is chosen; the value depends on the exact moment of the read | `timing-shadow.md` |
| Screen saver | the console rotates the colours when the game stays paused | F-416 |

## 3. Interfaces of the original
| Direction | What |
|---|---|
| In | analogue stick of port 1 (port 2 for the second player), the keypad keys `*`, `#`, START, PAUSE, RESET; digits do nothing (F-449) |
| Out | picture (240 lines of the 5200's chips), four sound channels |
| Storage | none |

## 4. The port's interfaces
Keys and pads: `controls-page.md`; the whole menu and the added features: `modernization.md`; files written: `save/settings.ini` and `save/achievements.pma` in the program's folder; command line: `modernization.md` section 3.

The additions leave the game's own behaviour alone: they read its state and change only what is shown, heard or felt outside it. Two defaults make the program look or sound unlike the console: **FPS unlocked** (smoothed pictures between the game's frames) and the **soft output filter**; both can be switched off.

## 5. Known differences
`testing-and-equivalence.md` section 6 and `known-issues.md`.

## 6. Not verified
- A hidden credit reported by outside sources (keypad `0722626`) was never tried; the credit texts are in the ROM (F-058, F-449).
- Levels beyond those the compared runs reach rest on the routine-by-routine comparison with the original code, not on a frame-by-frame run.
