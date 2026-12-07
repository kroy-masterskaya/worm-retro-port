#ifndef WORM_ENGINE_H
#define WORM_ENGINE_H
#include "interface.h"
#include "wasm3.h"

typedef struct {
    IM3Environment env;
    IM3Runtime runtime;
    IM3Module module;
    IM3Function init, step, turn, read, board;
} Engine;

M3Result engine_open(Engine *engine);
void engine_close(Engine *engine);
M3Result engine_init(const Engine *engine, unsigned seed);
M3Result engine_step(const Engine *engine, int key);
M3Result engine_turn(const Engine *engine, int key, int *moved);
M3Result engine_read(const Engine *engine, int field, int *value);
M3Result engine_board(const Engine *engine, const unsigned char **board);

#endif
