#define _POSIX_C_SOURCE 200809L
#include "engine.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <conio.h>
#include <windows.h>

static HANDLE output;
static DWORD previous_mode;
static int setup(void)
{
    output = GetStdHandle(STD_OUTPUT_HANDLE);
    return GetConsoleMode(output, &previous_mode) &&
           SetConsoleMode(output, previous_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}
static void restore(void) { SetConsoleMode(output, previous_mode); }

static int read_key(void)
{
    if (!_kbhit()) return -1;
    int key = _getch();
    if (key != 0 && key != 224) return key;
    switch (_getch()) {
    case 72: return 'k';
    case 80: return 'j';
    case 75: return 'h';
    case 77: return 'l';
    default: return -1;
    }
}
static uint64_t clock_ms(void) { return GetTickCount64(); }
static void nap(void) { Sleep(8); }
#else
#include <poll.h>
#include <termios.h>
#include <unistd.h>

static struct termios original;
static int setup(void)
{
    if (tcgetattr(STDIN_FILENO, &original) != 0) return 0;
    struct termios mode = original;
    mode.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG);
    mode.c_cc[VMIN] = 0;
    mode.c_cc[VTIME] = 0;
    return tcsetattr(STDIN_FILENO, TCSAFLUSH, &mode) == 0;
}
static void restore(void) { tcsetattr(STDIN_FILENO, TCSAFLUSH, &original); }

static int read_byte(void)
{
    unsigned char key;
    return read(STDIN_FILENO, &key, 1) == 1 ? key : -1;
}

static int read_key(void)
{
    int key = read_byte();
    if (key != 27) return key;
    struct pollfd input = {STDIN_FILENO, POLLIN, 0};
    if (poll(&input, 1, 25) <= 0) return 27;
    key = read_byte();
    if (key != '[' && key != 'O') return -1;
    if (poll(&input, 1, 25) <= 0) return -1;
    switch (read_byte()) {
    case 'A': return 'k';
    case 'B': return 'j';
    case 'C': return 'l';
    case 'D': return 'h';
    default: return -1;
    }
}
static uint64_t clock_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}
static void nap(void) { nanosleep(&(struct timespec){0, 8000000}, NULL); }
#endif

static M3Result render(const Engine *engine, int *status)
{
    int score, length;
    const unsigned char *board;
    M3Result result = engine_read(engine, STATUS, status);
    if (!result) result = engine_read(engine, SCORE, &score);
    if (!result) result = engine_read(engine, LENGTH_NOW, &length);
    if (!result) result = engine_board(engine, &board);
    if (result) return result;

    printf("\033[H\033[1;32m WORM / 1980\033[0m\n SCORE %d   LENGTH %d\033[K\n\n", score, length);
    for (int y = 0; y < HEIGHT; y++) {
        putchar(' ');
        for (int x = 0; x < WIDTH; x++) {
            int ch = board[y * WIDTH + x];
            if (ch == '@' || ch == 'o') printf("\033[32m%c\033[0m", ch);
            else if (ch >= '1' && ch <= '9') printf("\033[33m%c\033[0m", ch);
            else putchar(ch);
        }
        putchar('\n');
    }
    const char *hint = "Collect the digit and avoid the walls and your tail.";
    if (*status == READY) hint = "Use an arrow to start.";
    if (*status == LOST) hint = "Collision! Press SPACE to play again.";
    if (*status == WON) hint = "You filled the board! Press SPACE to play again.";
    printf("\n %s\033[K\n Arrows / HJKL   SPACE New game   Q Exit\033[J", hint);
    fflush(stdout);
    return NULL;
}

static M3Result probe(const Engine *engine, unsigned seed, const char *moves)
{
    M3Result result = engine_init(engine, seed);
    for (; !result && *moves; moves++)
        result = engine_step(engine, *moves == '.' ? 0 : *moves);

    for (int index = 0; !result && index < LAST_FIELD; index++) {
        int value;
        result = engine_read(engine, index, &value);
        if (!result) printf("%s%d", index ? " " : "", value);
    }
    putchar('\n');
    return result;
}

static M3Result play(const Engine *engine)
{
    if (!setup()) return "Run the console version in a terminal, or open Worm.html.";
    fputs("\033[2J\033[?25l", stdout);

    unsigned seed = (unsigned)time(NULL);
    int status;
    M3Result result = engine_init(engine, seed);
    if (!result) result = render(engine, &status);
    uint64_t last_turn = clock_ms();
    while (!result) {
        int key = read_key();
        if (key == 'q' || key == 'Q' || key == 27 || key == 3) break;
        uint64_t now = clock_ms();
        if (key == ' ') result = engine_init(engine, ++seed);
        else if (key >= 0 && strchr("hjklHJKL", key) && key != 0)
            result = engine_step(engine, key);
        else if (status == PLAYING && now - last_turn >= TURN_MS)
            result = engine_step(engine, 0);
        else {
            nap();
            continue;
        }
        last_turn = now;
        if (!result) result = render(engine, &status);
    }
    puts("\033[?25h\033[0m");
    restore();
    return result;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--version") == 0) {
        printf("Worm (1980), portable edition, %u-bit host\n",
               (unsigned)(sizeof(void *) * 8));
        return 0;
    }
    Engine engine = {0};
    M3Result result = engine_open(&engine);
    if (!result) {
        if (argc == 4 && strcmp(argv[1], "--probe") == 0)
            result = probe(&engine, (unsigned)strtoul(argv[2], NULL, 10), argv[3]);
        else if (argc == 1)
            result = play(&engine);
        else
            result = "Usage: worm [--version | --probe seed moves]";
    }
    if (result) fprintf(stderr, "%s\n", result);
    engine_close(&engine);
    return result != NULL;
}
