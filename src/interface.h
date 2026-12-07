#ifndef WORM_INTERFACE_H
#define WORM_INTERFACE_H

enum { WIDTH = 28, HEIGHT = 16, CELLS = WIDTH * HEIGHT };
enum { READY, PLAYING, LOST, WON };
enum { SCORE = CELLS, STATUS, LENGTH_NOW, GROWING, DIRECTION, LAST_FIELD };
enum { TURN_MS = 1000 };

void worm_init(unsigned seed);
void worm_step(int key);
int worm_turn(int key);
int worm_read(int field);
int worm_board(void);

#endif
