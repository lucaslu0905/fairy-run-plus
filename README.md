# Fairy Run+ 🧚

Final project for the Programming Design (程式設計) course, by team **妖精女王**
(盧宥銨, 李茗淮, 張展睿, 陳奕勳).

Fairy Run+ is an endless runner inspired by the Chrome dinosaur game. You can jump, duck,
and cast magic. It has four characters, five worlds, boss levels, and a coin shop.
We built it in two steps:

1. **DINO RUN+** (`c-version/dino.c`): a console version in C to learn the game logic.
2. **Fairy Run+** (`index.html`): a graphical version in HTML5 Canvas + JavaScript.

## 🎮 Play online: https://lucaslu0905.github.io/fairy-run-plus/

## Play

- **Web version:** open the link above, or download `index.html` and open it in any
  modern browser (computer or phone). There is nothing to install.
- **C version:** compile `c-version/dino.c` with gcc or Dev-C++.
  - Windows: `gcc dino.c -o dino.exe`
  - macOS / Linux: `gcc dino.c -o dino && ./dino`

### Controls (web)

| Key | Action |
| --- | --- |
| Space / W / ↑ | Jump (double jump with the butterfly item) |
| S / ↓ | Duck; in the air, dive down fast |
| F | Magic bolt (3 energy, Fairy 2) |
| E | Fairy storm (10 energy, Fairy 8), clears every monster |
| P / M | Pause / sound on-off |

On phones, on-screen buttons appear.

## Features

- 3–5 hearts, 1.6 s of invincibility after a hit
- 10 obstacle and monster types (cactus, flyers, roller, hopper, diver, shooter, shots)
- 5 worlds with their own art; same hitboxes so the rules stay fair
- A boss level every 5 levels; bosses must be beaten with magic
- Easy / Normal / Hard change only the bosses (6 / 10 / 14 HP)
- Coins buy characters: Bunny (60), Fox (120), Dragon (200)

## Repository layout

```
index.html                the full web game (one self-contained file)
c-version/dino.c          the console version in C
tests/run_bot_tests.js    automated bot test (Node.js + Playwright)
dataset/bot_test_runs.csv results of 120 bot runs (see dataset/README.md)
docs/screenshots/         screenshots used in the report
```

## Reproduce the test dataset

```
npm install playwright
npx playwright install chromium
node tests/run_bot_tests.js
```

This plays 4 characters × 3 difficulties × 10 seeds for 240 s each and rewrites
`dataset/bot_test_runs.csv`. In our run, all 120 runs survived.

## License

MIT, see `LICENSE`.
