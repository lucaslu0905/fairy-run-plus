/*
 * DINO RUN+  -- an extended dinosaur runner game for the console
 *
 * Windows: open in Dev-C++ (or any gcc) and run. Uses conio.h + windows.h.
 *
 * Controls: W / Space / Up arrow   = jump  (press again in the air with [J] = double jump)
 *           S / Down arrow         = duck  (in the air: fall fast)
 *           F                      = shoot a fireball (costs 3 energy)
 *           E                      = SUPER "fire storm" (needs a full energy bar)
 *           P = pause, Q = quit to menu
 *
 * Extensions over the original game:
 *   - ducking + two kinds of birds (one must be jumped, one must be ducked)
 *   - three kinds of cactus
 *   - monsters unlocked by score: rolling rock (fast, unbreakable), bouncing slime,
 *     diving pterosaur, cannon (shoots cannon balls)
 *   - energy: collect [+] orbs on the road to charge your attacks
 *     fireball = 3 energy, super fire storm = full bar (10), clears every monster on screen
 *     (cactus and rocks can't be destroyed: those must be jumped)
 *   - items: [*] invincible, [J] double jump
 *   - speed goes up every 200 points
 *   - high score saved to a file
 *   - end-of-game statistics
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>
#endif

#define W 70                 /* screen width            */
#define H 14                 /* screen height           */
#define GROUND 11            /* row of the ground line  */
#define DINO_X 6             /* dino's left column      */
#define MAX_OBS 16
#define MAX_ITEMS 6
#define MAX_SHOTS 4
#define MAX_BOOMS 12
#define MAX_ENERGY 10        /* full bar = super attack ready */
#define FIRE_COST 3          /* energy for one fireball      */
#define MIN_GAP 20           /* at least 20 frames between two obstacles reaching the dino */
#define HS_FILE "dino_highscore.txt"

#define JUMP_V   1.0         /* jump speed (rows per frame)  */
#define GRAVITY  0.12        /* pulls speed down every frame */
#define MAX_Y    7.0         /* highest the dino can go      */

enum { SMALL_CACTUS, BIG_CACTUS, CACTUS_GROUP, BIRD_LOW, BIRD_HIGH,
       ROLLER, SLIME, DIVER, CANNON, BULLET };
enum { ITEM_STAR, ITEM_JUMP, ITEM_ENERGY };

const char *obs_name[] = {"small cactus", "big cactus", "cactus group", "low bird", "high bird",
                          "rolling rock", "bouncing slime", "diving pterosaur", "cannon", "cannon ball"};

/* new monsters appear when the score reaches these numbers */
const int unlock_score[5] = {300, 500, 700, 900, 1100};
const char *unlock_msg[5] = {"NEW MONSTER: BIRDS!", "NEW MONSTER: ROLLING ROCK!",
                             "NEW MONSTER: BOUNCING SLIME!", "NEW MONSTER: DIVING PTEROSAUR!",
                             "NEW MONSTER: CANNON!"};

/* row: slime = bounce height, diver = flying row;  t = frames since it appeared */
typedef struct { int x, type, active, counted, hp, row, t; } Obstacle;
typedef struct { int x, row, type, active; } Item;
typedef struct { int x, row, active; } Shot;         /* a fireball            */
typedef struct { int x, row, timer; } Boom;          /* explosion on the hit  */

/* ================= platform layer (keyboard, timing, screen) ================= */
#ifdef _WIN32
void sleep_ms(int ms) { Sleep(ms); }
int key_hit(void) { return _kbhit(); }
int get_key(void)
{
    int c = _getch();
    if (c == 0 || c == 224) {          /* arrow keys send two codes */
        c = _getch();
        if (c == 72) return 'w';       /* up   */
        if (c == 80) return 's';       /* down */
        return 0;
    }
    return c;
}
void cursor_home(void)
{
    COORD pos = {0, 0};
    SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), pos);
}
void clear_screen(void) { system("cls"); }
void term_init(void)
{
    CONSOLE_CURSOR_INFO info = {1, FALSE};      /* hide the blinking cursor */
    SetConsoleCursorInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
}
void term_restore(void)
{
    CONSOLE_CURSOR_INFO info = {25, TRUE};
    SetConsoleCursorInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
}
#else   /* Linux / macOS version of the same functions */
static struct termios saved_term;
static int saved_ok = 0;
void term_restore(void)
{
    if (saved_ok) tcsetattr(0, TCSANOW, &saved_term);
    printf("\033[?25h");
    fflush(stdout);
}
void sleep_ms(int ms) { usleep(ms * 1000); }
int key_hit(void)
{
    fd_set set;
    struct timeval tv = {0, 0};
    FD_ZERO(&set);
    FD_SET(0, &set);
    return select(1, &set, NULL, NULL, &tv) > 0;
}
int get_key(void)
{
    unsigned char c, seq[2];
    if (read(0, &c, 1) != 1) { term_restore(); exit(0); }
    if (c == 27 && key_hit() && read(0, seq, 2) == 2) {
        if (seq[1] == 'A') return 'w';
        if (seq[1] == 'B') return 's';
        return 0;
    }
    return c;
}
void cursor_home(void) { printf("\033[H"); }
void clear_screen(void) { printf("\033[2J\033[H"); fflush(stdout); }
void term_init(void)
{
    struct termios t;
    if (tcgetattr(0, &saved_term) == 0) {
        saved_ok = 1;
        t = saved_term;
        t.c_lflag &= ~(ICANON | ECHO);
        tcsetattr(0, TCSANOW, &t);
    }
    printf("\033[?25l");
}
#endif

int wait_key(void)
{
    while (!key_hit()) sleep_ms(10);
    return get_key();
}

void flush_keys(void)
{
    while (key_hit()) get_key();
}

/* ================= game state ================= */
char screen[H][W + 1];       /* what will be printed this frame       */
char hit_map[H][W];          /* 1 = an obstacle is in this cell       */
Obstacle obs[MAX_OBS];
Item items[MAX_ITEMS];
Shot shots[MAX_SHOTS];
Boom booms[MAX_BOOMS];
int energy, fire_cd, storm_timer;
int stat_kills, stat_orbs, stat_supers;
int last_arrival;            /* frame when the newest obstacle will reach the dino */
int want_cannon;             /* a cannon was picked and is waiting for a clear road */

double dino_y, dino_vy;     /* height above ground and vertical speed */
int on_ground, jumps_used, duck_timer;
int star_timer, djump_timer;
int score, high_score = 0, frame, level;
int msg_timer;
char msg[40];
int stat_jumps, stat_passed, stat_items;
int cloud_x[3], cloud_row[3] = {2, 3, 4};

/* ================= high score file ================= */
void load_high_score(void)
{
    FILE *fp = fopen(HS_FILE, "r");
    if (fp != NULL) {
        if (fscanf(fp, "%d", &high_score) != 1) high_score = 0;
        fclose(fp);
    }
}

void save_high_score(void)
{
    FILE *fp = fopen(HS_FILE, "w");
    if (fp != NULL) {
        fprintf(fp, "%d\n", high_score);
        fclose(fp);
    }
}

/* ================= drawing helpers ================= */
void put(int r, int c, char ch)
{
    if (r >= 0 && r < H && c >= 0 && c < W) screen[r][c] = ch;
}

void put_obs(int r, int c, char ch, int type)
{
    if (r >= 0 && r < H && c >= 0 && c < W) {
        screen[r][c] = ch;
        hit_map[r][c] = (char)(type + 1);        /* remember WHAT is here (0 = nothing) */
    }
}

void write_text(int r, const char *text)
{
    int i, len = (int)strlen(text), c0 = (W - len) / 2;
    for (i = 0; i < len; i++) put(r, c0 + i, text[i]);
}

void show_msg(const char *text)
{
    strcpy(msg, text);
    msg_timer = 30;
}

void clear_frame(void)
{
    int r;
    for (r = 0; r < H; r++) {
        memset(screen[r], ' ', W);
        screen[r][W] = '\0';
        memset(hit_map[r], 0, W);
    }
}

void render(void)
{
    static char buf[H * (W + 1) + 1];
    int r, p = 0;
    for (r = 0; r < H; r++) {
        memcpy(buf + p, screen[r], W);
        p += W;
        buf[p++] = '\n';
    }
    buf[p] = '\0';
    cursor_home();               /* draw over the old frame instead of clearing: no flicker */
    printf("%s", buf);
    fflush(stdout);
}

void draw_background(void)
{
    int i, c;
    for (i = 0; i < 3; i++)
        for (c = 0; c < 4; c++) put(cloud_row[i], cloud_x[i] + c, '~');
    for (c = 0; c < W; c++) {
        put(GROUND, c, '_');
        if ((c + frame) % 11 == 0) put(GROUND + 1, c, '.');
        else if ((c + frame) % 17 == 5) put(GROUND + 1, c, ',');
    }
    write_text(H - 1, "W/Space: jump  S: duck  F: fire  E: super  P: pause  Q: quit");
}

void draw_hud(void)
{
    char hud[W + 20];
    int i, len = sprintf(hud, " SCORE %05d  HI %05d  SPD %d  EN [", score, high_score, level + 1);
    for (i = 0; i < MAX_ENERGY; i++) hud[len++] = (i < energy) ? '#' : '.';
    hud[len++] = ']';
    if (star_timer > 0)  len += sprintf(hud + len, "  [*]STAR");
    if (djump_timer > 0) len += sprintf(hud + len, "  [J]2-JUMP");
    if (len > W) len = W;
    memcpy(screen[0], hud, len);
}

/* ================= obstacles ================= */
/* the picture of an obstacle: fills shape[] (rows from top to bottom),
   sets *top to the screen row of the first line, returns how many rows */
int obs_shape(Obstacle *o, const char *shape[], int *top)
{
    int up = (frame / 4) % 2;                    /* wings flap */
    int spin = (frame / 2) % 2;                  /* rock rolls */
    switch (o->type) {
    case SMALL_CACTUS:
        shape[0] = "Y"; shape[1] = "|";
        *top = GROUND - 2; return 2;
    case BIG_CACTUS:
        shape[0] = "Y"; shape[1] = "|"; shape[2] = "|";
        *top = GROUND - 3; return 3;
    case CACTUS_GROUP:
        shape[0] = "Y Y"; shape[1] = "| |";
        *top = GROUND - 2; return 2;
    case BIRD_LOW:
    case BIRD_HIGH:
        shape[0] = up ? "\\v/" : "-v-";
        *top = (o->type == BIRD_LOW) ? GROUND - 2 : GROUND - 3; return 1;
    case ROLLER:
        shape[0] = spin ? "/\\" : "\\/";
        shape[1] = spin ? "\\/" : "/\\";
        *top = GROUND - 2; return 2;
    case SLIME:
        shape[0] = "(^^)";
        *top = GROUND - 1 - o->row; return 1;
    case DIVER:
        shape[0] = up ? "\\V/" : "-V-";
        *top = o->row; return 1;
    case CANNON:
        shape[0] = "=##"; shape[1] = " ##"; shape[2] = "/_\\";
        *top = GROUND - 3; return 3;
    default:                                     /* BULLET */
        shape[0] = "<=";
        *top = GROUND - 3; return 1;
    }
}

int obs_width(Obstacle *o)
{
    const char *shape[3];
    int top;
    obs_shape(o, shape, &top);
    return (int)strlen(shape[0]);
}

void draw_obstacle(Obstacle *o)
{
    const char *shape[3];
    int top, n, i, j;
    n = obs_shape(o, shape, &top);
    for (i = 0; i < n; i++)
        for (j = 0; shape[i][j] != '\0'; j++)
            if (shape[i][j] != ' ') put_obs(top + i, o->x + j, shape[i][j], o->type);
}

/* choose a random obstacle from the ones unlocked so far */
int pick_type(void)
{
    int pool[10], n = 0;
    pool[n++] = SMALL_CACTUS;
    pool[n++] = BIG_CACTUS;
    pool[n++] = CACTUS_GROUP;
    if (score >= unlock_score[0]) { pool[n++] = BIRD_LOW; pool[n++] = BIRD_HIGH; }
    if (score >= unlock_score[1]) pool[n++] = ROLLER;
    if (score >= unlock_score[2]) pool[n++] = SLIME;
    if (score >= unlock_score[3]) pool[n++] = DIVER;
    if (score >= unlock_score[4]) pool[n++] = CANNON;
    return pool[rand() % n];
}

/* returns the type spawned, or -1 if nothing was spawned
   Fairness rule: work out WHEN the new obstacle will reach the dino. If that is too
   close to the previous one (a fast rock catching up with a cactus), don't spawn it. */
int spawn_obstacle(void)
{
    int i, t, speed, arrival;
    for (i = 0; i < MAX_OBS; i++) {
        if (!obs[i].active) {
            t = want_cannon ? CANNON : pick_type();
            speed = (t == ROLLER) ? 2 : 1;
            arrival = frame + (W - (DINO_X + 4)) / speed;
            if (t == CANNON && arrival < last_arrival + 2 * MIN_GAP) {
                want_cannon = 1;         /* a cannon needs an empty road to fire: keep its turn and wait */
                return -1;
            }
            if (arrival < last_arrival + MIN_GAP) return -1;
            want_cannon = 0;
            last_arrival = arrival;
            memset(&obs[i], 0, sizeof(Obstacle));
            obs[i].active = 1;
            obs[i].x = W;
            obs[i].type = t;
            obs[i].hp = 1;
            if (t == CANNON) obs[i].hp = 2;                     /* needs 2 hits */
            if (t == DIVER) obs[i].row = GROUND - 7;            /* starts high in the sky */
            return t;
        }
    }
    return -1;
}

void spawn_bullet(int x)
{
    int i;
    for (i = 0; i < MAX_OBS; i++) {
        if (!obs[i].active) {
            memset(&obs[i], 0, sizeof(Obstacle));
            obs[i].active = 1;
            obs[i].x = x;
            obs[i].type = BULLET;
            obs[i].hp = 1;
            obs[i].counted = 1;                  /* don't count bullets as "passed" */
            return;
        }
    }
}

/* is the road between the cannon and the dino empty? (only then it may fire) */
int path_clear(Obstacle *cannon)
{
    int i;
    for (i = 0; i < MAX_OBS; i++) {
        Obstacle *o = &obs[i];
        if (o != cannon && o->active && o->type != BULLET &&
            o->x < cannon->x && o->x + obs_width(o) >= DINO_X) return 0;
    }
    return 1;
}

/* move every obstacle one step; some monsters have their own moves */
void update_obstacles(void)
{
    static const int bounce[10] = {0, 1, 2, 3, 3, 2, 1, 0, 0, 0};
    int i;
    for (i = 0; i < MAX_OBS; i++) {
        Obstacle *o = &obs[i];
        if (!o->active) continue;
        o->t++;

        if (o->type == ROLLER || o->type == BULLET) o->x -= 2;     /* faster than the ground */
        else o->x -= 1;

        if (o->type == SLIME)                                       /* jumps up and down */
            o->row = bounce[o->t % 10];
        if (o->type == DIVER && o->x < W - 15 && o->row < GROUND - 2 && o->t % 3 == 0)
            o->row++;                                               /* dives down toward you */
        /* fires a cannon ball every 10 frames, but stops when it gets close,
           so you have time to duck the last ball and then jump the cannon */
        if (o->type == CANNON && o->t % 10 == 0 && o->x >= DINO_X + 25 && o->x < W - 3 &&
            path_clear(o))
            spawn_bullet(o->x - 2);

        if (!o->counted && o->x + obs_width(o) < DINO_X) {
            o->counted = 1;
            stat_passed++;
        }
        if (o->x + obs_width(o) < 0) o->active = 0;
    }
}

/* is cell (r, c) part of obstacle o? */
int obs_at(Obstacle *o, int r, int c)
{
    const char *shape[3];
    int top, n, dx;
    n = obs_shape(o, shape, &top);
    if (r < top || r >= top + n) return 0;
    dx = c - o->x;
    if (dx < 0 || dx >= (int)strlen(shape[r - top])) return 0;
    return shape[r - top][dx] != ' ';
}

/* ================= attack ================= */
/* cactus and rocks can't be destroyed -- you still have to jump! */
int can_destroy(int type)
{
    return type != SMALL_CACTUS && type != BIG_CACTUS && type != CACTUS_GROUP && type != ROLLER;
}

void add_boom(int r, int c)
{
    int i;
    for (i = 0; i < MAX_BOOMS; i++) {
        if (booms[i].timer == 0) {
            booms[i].row = r;
            booms[i].x = c;
            booms[i].timer = 4;
            return;
        }
    }
}

/* move each fireball 2 columns, one column at a time so it can't skip over a target
   (step 0 checks where it is now, because the obstacles just moved toward it) */
void update_shots(void)
{
    int i, j, step;
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        for (step = 0; step <= 2 && s->active; step++) {
            if (step > 0) s->x++;
            if (s->x >= W) {
                s->active = 0;
                break;
            }
            for (j = 0; j < MAX_OBS; j++) {
                Obstacle *o = &obs[j];
                if (o->active && obs_at(o, s->row, s->x)) {
                    s->active = 0;
                    add_boom(s->row, s->x);
                    if (!can_destroy(o->type)) break;   /* fireball just bursts */
                    o->hp--;
                    if (o->hp <= 0) {
                        o->active = 0;
                        stat_kills++;
                        score += 30;
                    }
                    break;
                }
            }
        }
    }
}

/* SUPER: needs a full energy bar, burns every monster on the screen */
void super_attack(void)
{
    const char *shape[3];
    int i, top;
    if (energy < MAX_ENERGY) return;
    energy = 0;
    stat_supers++;
    storm_timer = 8;
    for (i = 0; i < MAX_OBS; i++) {
        Obstacle *o = &obs[i];
        if (o->active && can_destroy(o->type) && o->x < W) {
            obs_shape(o, shape, &top);
            add_boom(top, o->x + 1);
            o->active = 0;
            stat_kills++;
            score += 30;
        }
    }
    show_msg("FIRE STORM!");
}

/* the fire storm wave sweeps from the dino to the right edge */
void draw_storm(void)
{
    int r, wx;
    if (storm_timer <= 0) return;
    wx = DINO_X + 6 + (8 - storm_timer) * 8;
    for (r = GROUND - 6; r <= GROUND - 1; r++) {
        put(r, wx, ')');
        put(r, wx + 1, ')');
    }
    storm_timer--;
}

/* ================= items ================= */
/* returns 1 if the item was placed */
int spawn_item(int type)
{
    int i, k;
    for (i = 0; i < MAX_OBS; i++)
        if (obs[i].active && obs[i].x > W - 8) return 0;          /* too close to an obstacle */
    for (i = 0; i < MAX_ITEMS; i++)
        if (items[i].active && items[i].x > W - 4) return 0;      /* too close to another item */
    for (i = 0; i < MAX_ITEMS; i++) {
        if (!items[i].active) {
            items[i].active = 1;
            items[i].x = W;
            items[i].type = type;
            k = rand() % 3;
            if (type != ITEM_ENERGY) k = (k == 0) ? 0 : 2;        /* power-ups: ground or high */
            if (k == 0) items[i].row = GROUND - 1;                /* on the ground: just run into it */
            else if (k == 1) items[i].row = GROUND - 3;           /* head height: don't duck */
            else items[i].row = GROUND - 5;                       /* high: jump for it */
            return 1;
        }
    }
    return 0;
}

void check_items(int top, int bottom)
{
    int i;
    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &items[i];
        if (it->active && it->row >= top && it->row <= bottom &&
            it->x >= DINO_X && it->x <= DINO_X + 4) {
            it->active = 0;
            if (it->type == ITEM_ENERGY) {
                stat_orbs++;
                score += 5;
                if (energy < MAX_ENERGY) {
                    energy++;
                    if (energy == MAX_ENERGY) show_msg("SUPER READY! PRESS E");
                }
            } else {
                stat_items++;
                score += 50;
                if (it->type == ITEM_STAR) {
                    star_timer = 150;
                    show_msg("INVINCIBLE!");
                } else {
                    djump_timer = 300;
                    show_msg("DOUBLE JUMP!");
                }
            }
        }
    }
}

/* ================= dinosaur ================= */
/* returns 0 if safe, otherwise (type + 1) of the obstacle it touched */
int draw_dino(int *top, int *bottom)
{
    const char *rows[3];
    const char *legs;
    int n, i, j, r, c, hit = 0;
    int bot = GROUND - 1 - (int)(dino_y + 0.5);
    char skin = (star_timer > 0 && (frame / 3) % 2) ? '#' : '@';

    if (!on_ground) legs = " /\\  ";
    else if ((frame / 3) % 2) legs = " /|  ";
    else legs = " |\\  ";

    if (on_ground && duck_timer > 0) {           /* ducking: 2 rows high */
        rows[0] = "@@@@@";
        rows[1] = legs;
        n = 2;
    } else {                                     /* standing: 3 rows high */
        rows[0] = "  @@@";
        rows[1] = "@@@@ ";
        rows[2] = legs;
        n = 3;
    }

    *top = bot - n + 1;
    *bottom = bot;
    for (i = 0; i < n; i++) {
        r = *top + i;
        if (r < 0 || r >= H) continue;
        for (j = 0; j < 5; j++) {
            if (rows[i][j] == ' ') continue;
            c = DINO_X + j;
            if (hit_map[r][c]) hit = hit_map[r][c];
            screen[r][c] = (rows[i][j] == '@') ? skin : rows[i][j];
        }
    }
    return hit;
}

void update_dino(void)
{
    if (!on_ground) {
        dino_y += dino_vy;
        dino_vy -= GRAVITY;
        if (dino_y > MAX_Y) { dino_y = MAX_Y; dino_vy = 0; }
        if (dino_y <= 0) {                       /* landed */
            dino_y = 0;
            dino_vy = 0;
            on_ground = 1;
            jumps_used = 0;
        }
    }
    if (duck_timer > 0) duck_timer--;
}

/* the row of the dino's head (where fireballs come out) */
int dino_head_row(void)
{
    int bot = GROUND - 1 - (int)(dino_y + 0.5);
    if (on_ground && duck_timer > 0) return bot - 1;
    return bot - 2;
}

void fire(void)
{
    int i;
    if (energy < FIRE_COST || fire_cd > 0) return;
    for (i = 0; i < MAX_SHOTS; i++) {
        if (!shots[i].active) {
            shots[i].active = 1;
            shots[i].row = dino_head_row();
            shots[i].x = DINO_X + 4;
            energy -= FIRE_COST;
            fire_cd = 6;                        /* can't fire again for 6 frames */
            return;
        }
    }
}

/* returns 0 = nothing, 1 = pause, 2 = quit */
int handle_key(int c)
{
    if (c == ' ' || c == 'w' || c == 'W') {
        if (on_ground) {
            dino_vy = JUMP_V;
            on_ground = 0;
            jumps_used = 1;
            duck_timer = 0;
            stat_jumps++;
        } else if (djump_timer > 0 && jumps_used < 2) {
            dino_vy = JUMP_V * 0.85;
            jumps_used = 2;
            stat_jumps++;
        }
    } else if (c == 's' || c == 'S') {
        if (on_ground) duck_timer = 14;
        else dino_vy = -1.0;                     /* fast fall */
    } else if (c == 'f' || c == 'F') {
        fire();
    } else if (c == 'e' || c == 'E') {
        super_attack();
    } else if (c == 'p' || c == 'P') {
        return 1;
    } else if (c == 'q' || c == 'Q') {
        return 2;
    }
    return 0;
}

/* ================= one game ================= */
void reset_game(void)
{
    int i;
    memset(obs, 0, sizeof(obs));
    memset(items, 0, sizeof(items));
    memset(shots, 0, sizeof(shots));
    memset(booms, 0, sizeof(booms));
    energy = 0; fire_cd = 0; storm_timer = 0;
    stat_kills = 0; stat_orbs = 0; stat_supers = 0;
    last_arrival = 0;
    want_cannon = 0;
    dino_y = 0; dino_vy = 0;
    on_ground = 1; jumps_used = 0; duck_timer = 0;
    star_timer = 0; djump_timer = 0;
    score = 0; frame = 0; level = 0; msg_timer = 0;
    stat_jumps = 0; stat_passed = 0; stat_items = 0;
    for (i = 0; i < 3; i++) cloud_x[i] = 15 + i * 22;
}

/* returns 1 = play again, 0 = back to menu */
int run_game(void)
{
    int i, k, action, hit, top, bottom, c, t;
    int spawn_cd = 25, item_cd = 200, orb_cd = 30, new_level, new_record = 0;
    int unlock_i = 0, killed_by = 0;

    reset_game();
    clear_screen();

    while (1) {
        /* 1. input: read every key pressed since last frame */
        for (k = 0; k < 8 && key_hit(); k++) {
            action = handle_key(get_key());
            if (action == 2) return 0;
            if (action == 1) {
                write_text(1, " PAUSED - press P to continue ");
                render();
                do { c = wait_key(); } while (c != 'p' && c != 'P' && c != 'q' && c != 'Q');
                if (c == 'q' || c == 'Q') return 0;
            }
        }

        /* 2. physics */
        update_dino();

        /* 3. move the world one column to the left */
        update_obstacles();
        update_shots();
        for (i = 0; i < MAX_ITEMS; i++) {
            if (!items[i].active) continue;
            items[i].x--;
            if (items[i].x < 0) items[i].active = 0;
        }
        if (frame % 3 == 0)
            for (i = 0; i < 3; i++)
                if (--cloud_x[i] < -4) cloud_x[i] = W + rand() % 20;

        if (--spawn_cd <= 0) {
            t = spawn_obstacle();
            if (t == -1) {
                spawn_cd = 1;                                   /* too soon: try again next frame */
            } else {
                spawn_cd = 22 + rand() % 24 - level;
                if (spawn_cd < 18) spawn_cd = 18;
                if (t == CANNON) spawn_cd += 12;                /* extra room after the cannon */
            }
        }
        if (--item_cd <= 0)                                         /* rare power-up: * or J */
            item_cd = spawn_item(rand() % 2) ? 250 + rand() % 250 : 10;
        if (--orb_cd <= 0)                                          /* common energy orb */
            orb_cd = spawn_item(ITEM_ENERGY) ? 25 + rand() % 35 : 5;

        /* 4. draw everything into the screen buffer */
        clear_frame();
        draw_background();
        for (i = 0; i < MAX_OBS; i++)
            if (obs[i].active) draw_obstacle(&obs[i]);
        for (i = 0; i < MAX_ITEMS; i++)
            if (items[i].active)
                put(items[i].row, items[i].x,
                    items[i].type == ITEM_STAR ? '*' : (items[i].type == ITEM_JUMP ? 'J' : '+'));
        for (i = 0; i < MAX_SHOTS; i++)
            if (shots[i].active) put(shots[i].row, shots[i].x, 'o');
        for (i = 0; i < MAX_BOOMS; i++) {
            if (booms[i].timer > 0) {
                put(booms[i].row - 1, booms[i].x, '\'');
                put(booms[i].row, booms[i].x - 1, '<');
                put(booms[i].row, booms[i].x, 'X');
                put(booms[i].row, booms[i].x + 1, '>');
                booms[i].timer--;
            }
        }
        draw_storm();
        hit = draw_dino(&top, &bottom);
        check_items(top, bottom);
        draw_hud();
        if (msg_timer > 0) {
            write_text(1, msg);
            msg_timer--;
        }
        render();

        /* 5. crashed? */
        if (hit && star_timer == 0) {
            killed_by = hit - 1;
            break;
        }

        /* 6. score, timers, speed */
        score++;
        frame++;
        if (star_timer > 0) star_timer--;
        if (djump_timer > 0) djump_timer--;
        if (fire_cd > 0) fire_cd--;
        new_level = score / 200;
        if (new_level > 7) new_level = 7;
        if (new_level > level) {
            level = new_level;
            show_msg("SPEED UP!");
        }
        if (unlock_i < 5 && score >= unlock_score[unlock_i]) {
            show_msg(unlock_msg[unlock_i]);
            unlock_i++;
        }
        sleep_ms(55 - level * 4);               /* 55 ms -> 27 ms per frame */
    }

    /* game over */
    write_text(6, "  G A M E   O V E R  ");
    render();
    if (score > high_score) {
        high_score = score;
        save_high_score();
        new_record = 1;
    }
    sleep_ms(900);
    flush_keys();

    clear_screen();
    printf("\n  ========== GAME OVER ==========\n\n");
    printf("  Score        : %d%s\n", score, new_record ? "   NEW RECORD!" : "");
    printf("  High score   : %d\n", high_score);
    printf("  Killed by    : %s\n", obs_name[killed_by]);
    printf("  Jumps        : %d\n", stat_jumps);
    printf("  Obstacles    : %d passed\n", stat_passed);
    printf("  Destroyed    : %d\n", stat_kills);
    printf("  Energy orbs  : %d\n", stat_orbs);
    printf("  Fire storms  : %d\n", stat_supers);
    printf("  Items        : %d collected\n", stat_items);
    printf("\n  R = play again    M = back to menu\n");
    fflush(stdout);

    while (1) {
        c = wait_key();
        if (c == 'r' || c == 'R') return 1;
        if (c == 'm' || c == 'M' || c == 'q' || c == 'Q') return 0;
    }
}

/* ================= menu ================= */
void show_help(void)
{
    clear_screen();
    printf("\n  ========== HOW TO PLAY ==========\n\n");
    printf("  W / Space / Up    jump\n");
    printf("  S / Down          duck (in the air: fall fast)\n");
    printf("  F                 shoot a fireball (3 energy)\n");
    printf("  E                 FIRE STORM: clears all monsters (full energy)\n");
    printf("  P                 pause\n");
    printf("  Q                 quit to menu\n\n");
    printf("  Obstacles\n");
    printf("    Y  |    cactus             -> jump over\n");
    printf("    \\v/     low bird           -> jump over\n");
    printf("    \\v/     high bird          -> duck under\n");
    printf("    /\\ \\/   rolling rock       -> fast! jump, can't be destroyed\n");
    printf("    (^^)    bouncing slime     -> watch its bounce, jump or shoot\n");
    printf("    \\V/     diving pterosaur   -> dives down from the sky\n");
    printf("    =##     cannon             -> shoots <= balls: duck under them\n\n");
    printf("  Items\n");
    printf("    *       invincible for a while\n");
    printf("    J       double jump for a while\n");
    printf("    +       energy orb: +1 energy (bar has 10)\n\n");
    printf("  Attack\n");
    printf("    Collect + orbs to charge energy. Fireball = 3, fire storm = 10.\n");
    printf("    Attacks only destroy MONSTERS (birds, slime, pterosaur, cannon,\n");
    printf("    cannon balls). Cactus and rocks can't be destroyed: jump!\n");
    printf("    Fireballs fly out of the dino's mouth: duck to hit low monsters.\n\n");
    printf("  Speed goes up every 200 points. Birds appear after 300.\n");
    printf("\n  Press any key to go back...");
    fflush(stdout);
    wait_key();
}

int main(void)
{
    int c;
    srand((unsigned)time(NULL));
    load_high_score();
    term_init();

    while (1) {
        clear_screen();
        printf("\n  ==============================\n");
        printf("          D I N O   R U N +\n");
        printf("  ==============================\n\n");
        printf("              @@@\n");
        printf("            @@@@       Y\n");
        printf("             /\\        |\n");
        printf("  ______________________________\n\n");
        printf("   1. Start game\n");
        printf("   2. How to play\n");
        printf("   3. High score\n");
        printf("   0. Exit\n\n");
        printf("   Press a number: ");
        fflush(stdout);

        c = wait_key();
        if (c == '1') {
            while (run_game()) {
            }
        } else if (c == '2') {
            show_help();
        } else if (c == '3') {
            clear_screen();
            printf("\n  High score: %d\n\n  Press any key to go back...", high_score);
            fflush(stdout);
            wait_key();
        } else if (c == '0' || c == 'q' || c == 'Q') {
            break;
        }
    }

    term_restore();
    clear_screen();
    printf("Thanks for playing!\n");
    return 0;
}
