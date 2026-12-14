// Fairy Run+ automated bot test
// Plays every character on every difficulty with a fixed seed and writes one row per run
// to dataset/bot_test_runs.csv.
// Usage:  npm install playwright   (once)
//         node tests/run_bot_tests.js [seconds per run, default 240]
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const SECONDS = Number(process.argv[2]) || 240;
const RUNS = 10;
const page = 'file://' + path.resolve(__dirname, '../index.html');
const out = path.resolve(__dirname, '../dataset/bot_test_runs.csv');
const KEYS = ['character', 'difficulty', 'seed', 'survived', 'time', 'score', 'seen', 'bosses',
              'kills', 'hits', 'jumps', 'passed', 'orbs', 'storms', 'killed'];

(async () => {
  const browser = await chromium.launch();
  const p = await browser.newPage();
  await p.goto(page);
  await p.waitForTimeout(800);
  // window.__sim(difficulty, seconds, seed, character) runs the game without drawing,
  // with the built-in bot pressing the keys, and returns the run statistics.
  const rows = await p.evaluate(({ SECONDS, RUNS }) => {
    const out = [];
    for (const c of ['fairy', 'bunny', 'fox', 'dragon'])
      for (const d of ['easy', 'normal', 'hard'])
        for (let seed = 1; seed <= RUNS; seed++)
          out.push({ character: c, difficulty: d, seed, ...window.__sim(d, SECONDS, seed, c) });
    return out;
  }, { SECONDS, RUNS });
  const csv = [KEYS.join(',')].concat(rows.map(r => KEYS.map(k => r[k] ?? '').join(',')));
  fs.writeFileSync(out, csv.join('\n') + '\n');
  const survived = rows.filter(r => r.survived).length;
  console.log(`${rows.length} runs, ${survived} survived, saved to ${out}`);
  await browser.close();
})();
