// Защита от повторного объявления моста wasm3.
#ifndef WORM_ENGINE_H
// Следующее подключение этого заголовка пропустит объявления.
#define WORM_ENGINE_H
// Общий интерфейс правил игры и номера показателей.
#include "interface.h"
// Типы и функции интерпретатора wasm3.
#include "wasm3.h"

// Структура хранит всё, что нужно консоли для вызова WASM-модуля.
typedef struct {
    // Общее окружение интерпретатора.
    IM3Environment env;
    // Исполняющая среда для конкретного запуска.
    IM3Runtime runtime;
    // Загруженный модуль с правилами Worm.
    IM3Module module;
    // Ссылки на пять экспортов модуля, найденные при запуске.
    IM3Function init, step, turn, read, board;
} Engine;

// Создаёт интерпретатор, подключает модуль и находит экспорты.
M3Result engine_open(Engine *engine);
// Освобождает ресурсы интерпретатора.
void engine_close(Engine *engine);
// Запускает партию с указанным seed.
M3Result engine_init(const Engine *engine, unsigned seed);
// Вызывает общий шаг или ход по таймеру.
M3Result engine_step(const Engine *engine, int key);
// Передаёт поворот и возвращает признак принятого хода через moved.
M3Result engine_turn(const Engine *engine, int key, int *moved);
// Записывает результат чтения одного индекса через value.
M3Result engine_read(const Engine *engine, int field, int *value);
// Записывает адрес полного поля через board.
M3Result engine_board(const Engine *engine, const unsigned char **board);

#endif
