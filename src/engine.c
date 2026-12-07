#include "engine.h"
#include "module.h"

M3Result engine_open(Engine *engine)
{
    engine->env = m3_NewEnvironment();
    if (!engine->env) return "Cannot create WebAssembly environment";

    engine->runtime = m3_NewRuntime(engine->env, 64 * 1024, NULL);
    if (!engine->runtime) return "Cannot create WebAssembly runtime";

    M3Result error = m3_ParseModule(engine->env, &engine->module,
                                   worm_module, sizeof(worm_module));
    if (error) return error;
    error = m3_LoadModule(engine->runtime, engine->module);
    if (error) {
        m3_FreeModule(engine->module);
        engine->module = NULL;
        return error;
    }
    error = m3_FindFunction(&engine->init, engine->runtime, "worm_init");
    if (!error) error = m3_FindFunction(&engine->step, engine->runtime, "worm_step");
    if (!error) error = m3_FindFunction(&engine->turn, engine->runtime, "worm_turn");
    if (!error) error = m3_FindFunction(&engine->read, engine->runtime, "worm_read");
    if (!error) error = m3_FindFunction(&engine->board, engine->runtime, "worm_board");
    return error;
}

void engine_close(Engine *engine)
{
    if (engine->runtime) m3_FreeRuntime(engine->runtime);
    if (engine->env) m3_FreeEnvironment(engine->env);
}

M3Result engine_init(const Engine *engine, unsigned seed)
{
    return m3_CallV(engine->init, seed);
}

M3Result engine_step(const Engine *engine, int key)
{
    return m3_CallV(engine->step, key);
}

M3Result engine_turn(const Engine *engine, int key, int *moved)
{
    M3Result error = m3_CallV(engine->turn, key);
    return error ? error : m3_GetResultsV(engine->turn, moved);
}

M3Result engine_read(const Engine *engine, int field, int *value)
{
    M3Result error = m3_CallV(engine->read, field);
    return error ? error : m3_GetResultsV(engine->read, value);
}

M3Result engine_board(const Engine *engine, const unsigned char **board)
{
    uint32_t offset;
    M3Result error = m3_CallV(engine->board);
    if (!error) error = m3_GetResultsV(engine->board, &offset);
    if (error) return error;

    size_t size;
    const unsigned char *memory = m3_GetMemory(engine->module, &size, 0);
    if (!memory || offset > size || size - offset < CELLS)
        return "Invalid WebAssembly board";
    *board = memory + offset;
    return NULL;
}
