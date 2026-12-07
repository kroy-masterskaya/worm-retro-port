// Структура Engine и прототипы функций моста.
#include "engine.h"
// Сгенерированный массив байтов worm.wasm, встроенный в программу.
#include "module.h"

// Готовит интерпретатор и находит функции, которыми консоль вызывает игру.
M3Result engine_open(Engine *engine)
{
    // Создаём общее окружение wasm3 для чтения и запуска модуля.
    engine->env = m3_NewEnvironment();
    // При ошибке возвращаем диагностическую строку вместо запуска.
    if (!engine->env) return "Cannot create WebAssembly environment";

    // Создаём исполняющую среду. 64 * 1024 — резерв стека интерпретатора в байтах.
    engine->runtime = m3_NewRuntime(engine->env, 64 * 1024, NULL);
    // Без среды исполнения читать и запускать модуль дальше бессмысленно.
    if (!engine->runtime) return "Cannot create WebAssembly runtime";

    // Разбираем встроенный байткод и получаем объект модуля через engine->module.
    M3Result error = m3_ParseModule(engine->env, &engine->module,
                                   // Передаём сами байты и размер массива, чтобы парсер знал границу данных.
                                   worm_module, sizeof(worm_module));
    // Передаём ошибку вызывающему коду, если операция завершилась неудачно.
    if (error) return error;
    // Привязываем модуль к среде, которая будет исполнять его инструкции.
    error = m3_LoadModule(engine->runtime, engine->module);
    // Обрабатываем случай, когда разобранный модуль не удалось подключить.
    if (error) {
        // Среда не приняла этот модуль, поэтому освобождаем его сами.
        m3_FreeModule(engine->module);
        // Помечаем указатель пустым после освобождения.
        engine->module = NULL;
        // Сообщаем вызывающему коду результат операции.
        return error;
    }
    // Сохраняем ссылку на экспорт начала партии.
    error = m3_FindFunction(&engine->init, engine->runtime, "worm_init");
    // Ищем экспорт ходов по таймеру или исторических тестовых команд.
    if (!error) error = m3_FindFunction(&engine->step, engine->runtime, "worm_step");
    // Ищем экспорт безопасного хода по команде игрока.
    if (!error) error = m3_FindFunction(&engine->turn, engine->runtime, "worm_turn");
    // Ищем экспорт чтения клетки или показателя игры.
    if (!error) error = m3_FindFunction(&engine->read, engine->runtime, "worm_read");
    // Ищем экспорт, возвращающий расположение всего поля в памяти.
    if (!error) error = m3_FindFunction(&engine->board, engine->runtime, "worm_board");
    // Сообщаем вызывающему коду результат операции.
    return error;
}

// Освобождает ресурсы интерпретатора в обратном порядке.
void engine_close(Engine *engine)
{
    // Освобождаем среду исполнения, если её удалось создать.
    if (engine->runtime) m3_FreeRuntime(engine->runtime);
    // После среды освобождаем общее окружение.
    if (engine->env) m3_FreeEnvironment(engine->env);
}

// Инициализирует новую партию через WebAssembly.
M3Result engine_init(const Engine *engine, unsigned seed)
{
    // Передаёт начальное число генератора и возвращает возможную ошибку вызова.
    return m3_CallV(engine->init, seed);
}

// Команда шага: ноль означает таймер, буква — историческую команду.
M3Result engine_step(const Engine *engine, int key)
{
    // Запускаем шаг в байткоде, передав числовой код команды.
    return m3_CallV(engine->step, key);
}

// Передаёт команду игрока и записывает в moved, была ли она принята.
M3Result engine_turn(const Engine *engine, int key, int *moved)
{
    // Просим модуль проверить допустимость поворота и выполнить ход.
    M3Result error = m3_CallV(engine->turn, key);
    // Если вызов успешен, считываем целочисленный ответ модуля.
    return error ? error : m3_GetResultsV(engine->turn, moved);
}

// Читает данные по индексу field и сохраняет их через указатель value.
M3Result engine_read(const Engine *engine, int field, int *value)
{
    // Запускает функцию чтения с номером клетки или показателя.
    M3Result error = m3_CallV(engine->read, field);
    // Копируем результат в переменную вызывающего кода только при успешном вызове.
    return error ? error : m3_GetResultsV(engine->read, value);
}

// Позволяет консоли прочитать всё поле через указатель board.
M3Result engine_board(const Engine *engine, const unsigned char **board)
{
    // Смещение первого символа игрового поля в линейной памяти wasm32.
    uint32_t offset;
    // Запускаем экспорт получения смещения.
    M3Result error = m3_CallV(engine->board);
    // Читаем возвращённое смещение, если вызов прошёл нормально.
    if (!error) error = m3_GetResultsV(engine->board, &offset);
    // Передаём ошибку вызывающему коду, если операция завершилась неудачно.
    if (error) return error;

    // Сюда wasm3 запишет размер линейной памяти в байтах.
    size_t size;
    // Читаем указатель на начало памяти с номером 0.
    const unsigned char *memory = m3_GetMemory(engine->module, &size, 0);
    // Проверяем, что весь массив клеток помещается в доступной памяти.
    if (!memory || offset > size || size - offset < CELLS)
        // При выходе за границу передаём сообщение об ошибке.
        return "Invalid WebAssembly board";
    // Складываем начало памяти со смещением и отдаём адрес поля.
    *board = memory + offset;
    // Пустой результат у M3Result означает успех.
    return NULL;
}
