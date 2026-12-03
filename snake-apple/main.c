#include <gb/gb.h>
#include <gb/cgb.h>
#include <gbdk/console.h>
#include <rand.h>
#include <stdint.h>
#include <stdio.h>

#define WIDTH 18
#define HEIGHT 13
#define CAPACITY (WIDTH * HEIGHT)
#define WALL_TILE 1
#define BODY_TILE 2
#define HEAD_TILE 3
#define APPLE_TILE 4
#define FIRST_TILE 180
#define SCORE_COUNT 5
#define SAVE_MARKER 0xA7
#define SAVE_SLOT_SIZE (SCORE_COUNT + 3)
#define SAVE_RAM ((volatile uint8_t *)0xA000)

static const uint8_t tiles[] = {
    255,255,129,129,189,189,165,165,165,165,189,189,129,129,255,255,
    0,0,126,126,255,129,255,129,255,129,255,129,126,126,0,0,
    0,0,126,126,255,129,219,129,255,129,255,129,126,126,0,0,
    0,8,0,16,0,124,40,254,0,254,0,254,0,124,0,56
};
static const palette_color_t palette[] = {
    RGB(31,30,24), RGB(11,21,10), RGB(29,6,8), RGB(4,8,6)
};
static uint8_t cells[CAPACITY], snake_x[CAPACITY], snake_y[CAPACITY];
static uint8_t head, tail, length, direction, next_direction, apple_x, apple_y;
static uint8_t scores[SCORE_COUNT], save_slot, save_generation;

static uint8_t valid_save(volatile uint8_t *slot) {
    uint8_t i, checksum = slot[1];
    if (slot[0] != SAVE_MARKER) return 0;
    for (i = 0; i < SCORE_COUNT; ++i) {
        uint8_t score = slot[i + 2];
        if (score > CAPACITY - 3 || (i && score > slot[i + 1])) return 0;
        checksum += score;
    }
    return checksum == slot[SCORE_COUNT + 2];
}

static void load_scores(void) {
    uint8_t i, first, second;
    volatile uint8_t *slot;
    ENABLE_RAM;
    SWITCH_RAM(0);
    first = valid_save(SAVE_RAM);
    second = valid_save(SAVE_RAM + SAVE_SLOT_SIZE);
    if (first || second) {
        save_slot = second && (!first ||
            (uint8_t)(SAVE_RAM[SAVE_SLOT_SIZE + 1] - SAVE_RAM[1]) == 1);
        slot = SAVE_RAM + save_slot * SAVE_SLOT_SIZE;
        save_generation = slot[1];
        for (i = 0; i < SCORE_COUNT; ++i) scores[i] = slot[i + 2];
    }
    DISABLE_RAM;
}

static void record_score(uint8_t score) {
    uint8_t i = SCORE_COUNT - 1, checksum;
    volatile uint8_t *slot;
    if (score <= scores[i]) return;
    while (i && score > scores[i - 1]) {
        scores[i] = scores[i - 1];
        --i;
    }
    scores[i] = score;

    // Commit to the other slot so an interrupted write preserves the old list.
    save_slot ^= 1;
    checksum = ++save_generation;
    ENABLE_RAM;
    SWITCH_RAM(0);
    slot = SAVE_RAM + save_slot * SAVE_SLOT_SIZE;
    slot[0] = 0;
    slot[1] = save_generation;
    for (i = 0; i < SCORE_COUNT; ++i) {
        slot[i + 2] = scores[i];
        checksum += scores[i];
    }
    slot[SCORE_COUNT + 2] = checksum;
    slot[0] = SAVE_MARKER;
    DISABLE_RAM;
}

static void print_score(uint8_t score) {
    putchar('0' + score / 100);
    putchar('0' + (score / 10) % 10);
    putchar('0' + score % 10);
}

static uint8_t occupied(uint8_t x, uint8_t y) {
    return cells[(uint16_t)y * WIDTH + x];
}
static void cell(uint8_t x, uint8_t y, uint8_t tile) {
    set_bkg_tile_xy(x + 1, y + 3, tile ? FIRST_TILE + tile - 1 : get_bkg_tile_xy(19, 1));
}
static void mark(uint8_t x, uint8_t y, uint8_t value) {
    cells[(uint16_t)y * WIDTH + x] = value;
}
static uint8_t advance(uint8_t index) {
    return index == CAPACITY - 1 ? 0 : index + 1;
}
static void place_apple(void) {
    uint8_t index = rand() % CAPACITY;
    while (cells[index]) index = advance(index);
    apple_x = index % WIDTH;
    apple_y = index / WIDTH;
    cell(apple_x, apple_y, APPLE_TILE);
}
static void show_score(void) {
    gotoxy(0, 1);
    printf(" APPLES ");
    print_score(length - 3);
    printf(" BEST");
    print_score(scores[0]);
}
static void setup_round(void) {
    uint8_t x, y;
    gotoxy(0, 17);
    printf("                   ");
    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < WIDTH; ++x) {
            mark(x, y, 0);
            cell(x, y, 0);
        }
    }
    tail = 0;
    head = 2;
    length = 3;
    direction = next_direction = J_RIGHT;
    for (x = 0; x < 3; ++x) {
        snake_x[x] = 4 + x;
        snake_y[x] = 7;
        mark(4 + x, 7, 1);
        cell(4 + x, 7, x == head ? HEAD_TILE : BODY_TILE);
    }
    place_apple();
    show_score();
}
static uint8_t move_snake(void) {
    uint8_t x = snake_x[head], y = snake_y[head], grow;
    direction = next_direction;
    switch (direction) {
        case J_LEFT: --x; break;
        case J_RIGHT: ++x; break;
        case J_UP: --y; break;
        case J_DOWN: ++y; break;
    }
    if (x >= WIDTH || y >= HEIGHT) return 1;
    grow = x == apple_x && y == apple_y;
    if (occupied(x, y) && (grow || x != snake_x[tail] || y != snake_y[tail])) return 1;
    if (!grow) {
        mark(snake_x[tail], snake_y[tail], 0);
        cell(snake_x[tail], snake_y[tail], 0);
        tail = advance(tail);
    }
    cell(snake_x[head], snake_y[head], BODY_TILE);
    head = advance(head);
    snake_x[head] = x;
    snake_y[head] = y;
    mark(x, y, 1);
    cell(x, y, HEAD_TILE);
    if (grow) {
        ++length;
        show_score();
        if (length == CAPACITY) return 2;
        place_apple();
    }
    return 0;
}
static void show_leaderboard(void) {
    uint8_t i;
    gotoxy(5, 5);
    printf("TOP SCORES");
    for (i = 0; i < SCORE_COUNT; ++i) {
        gotoxy(7, 7 + i);
        putchar('1' + i);
        printf("  ");
        if (scores[i]) print_score(scores[i]);
        else printf("---");
    }
}

static void wait_start(void) {
    uint8_t keys;
    while (joypad() & J_START) vsync();
    do {
        vsync();
        keys = joypad();
        if (keys & J_A) {
            show_leaderboard();
            while (joypad() & J_A) vsync();
        }
    } while (!(keys & J_START));
}
void main(void) {
    uint8_t x, y, frame, result, keys, interval;
    load_scores();
    printf(" SNAKE & APPLE");
    gotoxy(0, 1);
    printf(" BEST ");
    print_score(scores[0]);
    set_bkg_data(FIRST_TILE, 4, tiles);
    if (_cpu == CGB_TYPE) set_bkg_palette(0, 1, palette);
    for (x = 0; x < 20; ++x) {
        set_bkg_tile_xy(x, 2, FIRST_TILE);
        set_bkg_tile_xy(x, HEIGHT + 3, FIRST_TILE);
    }
    for (y = 3; y < HEIGHT + 3; ++y) {
        set_bkg_tile_xy(0, y, FIRST_TILE);
        set_bkg_tile_xy(19, y, FIRST_TILE);
    }
    gotoxy(0, 17);
    printf(" START  A: SCORES");
    SHOW_BKG;
    DISPLAY_ON;
    wait_start();
    initrand((uint16_t)DIV_REG | ((uint16_t)sys_time << 8));
    while (1) {
        setup_round();
        do {
            interval = length < 19 ? 16 - (length - 3) / 2 : 8;
            for (frame = 0; frame < interval; ++frame) {
                vsync();
                keys = joypad();
                if (direction == J_LEFT || direction == J_RIGHT) {
                    if (keys & J_UP) next_direction = J_UP;
                    else if (keys & J_DOWN) next_direction = J_DOWN;
                } else {
                    if (keys & J_LEFT) next_direction = J_LEFT;
                    else if (keys & J_RIGHT) next_direction = J_RIGHT;
                }
            }
            result = move_snake();
        } while (!result);
        record_score(length - 3);
        show_score();
        gotoxy(0, 17);
        if (result == 2) printf(" YOU WIN!  START/A");
        else printf(" GAME OVER START/A");
        wait_start();
    }
}
