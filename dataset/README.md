# Bot test dataset

`bot_test_runs.csv` holds 120 automated runs of Fairy Run+:
4 characters × 3 difficulties × 10 random seeds, 240 seconds per run.
It was produced by `tests/run_bot_tests.js`.

| Column | Meaning |
| --- | --- |
| character | fairy, bunny, fox or dragon |
| difficulty | easy, normal or hard |
| seed | random seed (1–10); the same seed gives the same obstacle sequence |
| survived | true if the bot was still alive after the time limit |
| time | seconds played |
| score | final score (distance + kill and boss bonuses) |
| seen | boss fights started |
| bosses | bosses defeated |
| kills | monsters defeated with magic |
| hits | hearts lost |
| jumps | jumps made |
| passed | obstacles passed |
| orbs | energy sparkles collected |
| storms | fairy storms cast |
| killed | what ended the run (empty if the bot survived) |
