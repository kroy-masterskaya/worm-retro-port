// Запрашиваем объявления стандартных POSIX-функций до подключения заголовков.
#define _POSIX_C_SOURCE 200809L
// Подключаем мост к правилам WebAssembly.
#include "engine.h"
// Целые числа заданной разрядности для таймера.
#include <stdint.h>
// Печать в консоль и вывод сообщений об ошибках.
#include <stdio.h>
// Преобразование текстового seed в число в тестовом режиме.
#include <stdlib.h>
// Сравнение аргументов с именами режимов запуска.
#include <string.h>
// Начальное число партии берём из текущего времени. На Linux этот заголовок также нужен таймеру.
#include <time.h>

// Компилятор выбирает эту ветку для Windows.
#ifdef _WIN32
// Типы и функции для событий клавиатуры, часов и консоли Windows.
#include <windows.h>

// input — канал событий консоли, output — канал, в который игра рисует поле.
static HANDLE input, output;
// Запоминаем исходные режимы консоли, чтобы восстановить их при выходе.
static DWORD previous_input_mode, previous_output_mode;

// Готовит консоль к посимвольному вводу и отрисовке игры.
static int setup(void)
{
    // Получаем системный дескриптор ввода.
    input = GetStdHandle(STD_INPUT_HANDLE);
    // Получаем системный дескриптор вывода.
    output = GetStdHandle(STD_OUTPUT_HANDLE);
    // Сохраняем режимы обоих дескрипторов. Проверка также определяет, есть ли настоящая консоль.
    if (!GetConsoleMode(input, &previous_input_mode) ||
        !GetConsoleMode(output, &previous_output_mode)) return 0;
    // Включаем обработку ANSI-команд для цвета и перемещения курсора.
    if (!SetConsoleMode(output, previous_output_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        return 0;
    // Передаём обработку Ctrl+C игровому циклу, чтобы он корректно восстановил терминал.
    if (SetConsoleMode(input, previous_input_mode & ~ENABLE_PROCESSED_INPUT))
        return 1;
    // Возвращаем исходные настройки вывода.
    SetConsoleMode(output, previous_output_mode);
    return 0;
}

// Восстанавливает режим терминала при завершении.
static void restore(void)
{
    // Возвращаем исходные настройки ввода.
    SetConsoleMode(input, previous_input_mode);
    // Возвращаем исходные настройки вывода.
    SetConsoleMode(output, previous_output_mode);
}

// Читает клавишу и сопоставляет её с общей командой игры.
static int read_key(void)
{
    // Сюда Windows записывает одно событие консоли.
    INPUT_RECORD event;
    // Количество ожидающих или считанных событий.
    DWORD count;
    // Разбираем накопившиеся события, пока очередь непуста.
    while (GetNumberOfConsoleInputEvents(input, &count) && count) {
        // Считываем одно событие. При ошибке или пустом результате прекращаем опрос.
        if (!ReadConsoleInputW(input, &event, 1, &count) || !count) break;
        // Пропускаем мышь и отпускание клавиши. Обрабатываем только нажатия.
        if (event.EventType != KEY_EVENT || !event.Event.KeyEvent.bKeyDown) continue;

        // Выделяем клавиатурную часть события.
        const KEY_EVENT_RECORD key = event.Event.KeyEvent;
        // Сочетания с Alt не превращаем в повороты.
        if (key.dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) continue;
        // Отдельно проверяем сочетания с Ctrl.
        if (key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) {
            // Код 3 говорит главному циклу о запросе на завершение через Ctrl+C.
            if (key.wVirtualKeyCode == 'C') return 3;
            // Остальные события этого типа пропускаем.
            continue;
        }
        // Сопоставляем системные коды стрелок и WASD с внутренними командами.
        switch (key.wVirtualKeyCode) {
        // Стрелка вверх или W дают команду вверх.
        case VK_UP: case 'W': return 'k';
        // Стрелка вниз или S дают команду вниз.
        case VK_DOWN: case 'S': return 'j';
        // Стрелка влево или A дают команду влево.
        case VK_LEFT: case 'A': return 'h';
        // Стрелка вправо или D дают команду вправо.
        case VK_RIGHT: case 'D': return 'l';
        // Пробел запускает новую партию.
        case VK_SPACE: return ' ';
        // Код 27 обозначает Escape.
        case VK_ESCAPE: return 27;
        // Q — команда выхода.
        case 'Q': return 'q';
        // Ввод, который не относится к игре, пропускаем.
        default: break;
        }
    }
    // Нет игровой клавиши для обработки в текущем проходе.
    return -1;
}
// Берём прошедшие миллисекунды из системных часов Windows.
static uint64_t clock_ms(void) { return GetTickCount64(); }
// Небольшая пауза между опросами ввода без активного ожидания.
static void nap(void) { Sleep(8); }
// Альтернативная реализация для Linux и POSIX-терминала.
#else
// Ожидание байта управляющей последовательности стрелки с таймаутом.
#include <poll.h>
// Чтение и изменение режимов терминала.
#include <termios.h>
// Посимвольное чтение стандартного ввода.
#include <unistd.h>

// Снимок режима терминала перед запуском игры.
static struct termios original;
// Готовит консоль к посимвольному вводу и отрисовке игры.
static int setup(void)
{
    // Пробуем получить настройки. Ненулевой код означает ошибку.
    if (tcgetattr(STDIN_FILENO, &original) != 0) return 0;
    // Копируем настройки, чтобы оставить оригинал для восстановления.
    struct termios mode = original;
    // Отключаем ожидание Enter, печать клавиш и автоматические сигналы.
    mode.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG);
    // Не требуем накопления минимального числа символов.
    mode.c_cc[VMIN] = 0;
    // Не ждём ввод внутри операции чтения.
    mode.c_cc[VTIME] = 0;
    // Применяем режим. Ноль от системы здесь значит успех.
    return tcsetattr(STDIN_FILENO, TCSAFLUSH, &mode) == 0;
}
// Восстанавливает сохранённый режим и очищает накопившийся ввод.
static void restore(void) { tcsetattr(STDIN_FILENO, TCSAFLUSH, &original); }

// Читает один байт с клавиатуры.
static int read_byte(void)
{
    // Клавиша или часть многобайтной последовательности.
    unsigned char key;
    // Если байта нет, отдаём -1 как признак отсутствия ввода.
    return read(STDIN_FILENO, &key, 1) == 1 ? key : -1;
}

// Читает клавишу и сопоставляет её с общей командой игры.
static int read_key(void)
{
    // Первый байт различает обычную клавишу и последовательность Escape.
    int key = read_byte();
    // Проверяем одиночные клавиши перед разбором стрелок.
    switch (key) {
    // W с Shift и без него выполняет один ход вверх.
    case 'w': case 'W': return 'k';
    // S с Shift и без него выполняет один ход вниз.
    case 's': case 'S': return 'j';
    // A с Shift и без него выполняет один ход влево.
    case 'a': case 'A': return 'h';
    // D с Shift и без него выполняет один ход вправо.
    case 'd': case 'D': return 'l';
    // Пропускаем без преобразования отсутствие ввода, выход и пробел.
    case -1: case 'q': case 'Q': case ' ': case 3: return key;
    // Escape может быть самостоятельной клавишей или началом кода стрелки.
    case 27: break;
    // Незнакомый символ или тип стрелки игнорируем.
    default: return -1;
    }
    // Настраиваем короткое ожидание следующего байта на стандартном вводе.
    struct pollfd input = {STDIN_FILENO, POLLIN, 0};
    // Если продолжение не пришло за 25 мс, считаем это одиночным Escape.
    if (poll(&input, 1, 25) <= 0) return 27;
    // Проверяем второй байт управляющей последовательности.
    key = read_byte();
    // Распознаём два распространённых префикса стрелок терминала.
    if (key != '[' && key != 'O') return -1;
    // Неполную последовательность игнорируем.
    if (poll(&input, 1, 25) <= 0) return -1;
    // Последний байт определяет, какая стрелка была нажата.
    switch (read_byte()) {
    // Код терминала для стрелки вверх.
    case 'A': return 'k';
    // Код терминала для стрелки вниз.
    case 'B': return 'j';
    // Код терминала для стрелки вправо.
    case 'C': return 'l';
    // Код терминала для стрелки влево.
    case 'D': return 'h';
    // Незнакомый символ или тип стрелки игнорируем.
    default: return -1;
    }
}
// Возвращает время монотонных часов в миллисекундах.
static uint64_t clock_ms(void)
{
    // Структура для секунд и наносекунд, полученных от Linux.
    struct timespec now;
    // Монотонные часы не зависят от перевода системных часов.
    clock_gettime(CLOCK_MONOTONIC, &now);
    // Приводим и секунды, и наносекунды к миллисекундам.
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}
// 8 000 000 наносекунд — пауза в 8 миллисекунд между опросами.
static void nap(void) { nanosleep(&(struct timespec){0, 8000000}, NULL); }
#endif

// Выводит один кадр и передаёт состояние партии обратно в игровой цикл.
static M3Result render(const Engine *engine, int *status)
{
    // score — очки, length — видимая длина червя.
    int score, length;
    // Указатель на знаки поля внутри памяти игрового модуля.
    const unsigned char *board;
    // Читаем состояние, например READY, PLAYING или LOST.
    M3Result result = engine_read(engine, STATUS, status);
    // При успехе читаем счёт.
    if (!result) result = engine_read(engine, SCORE, &score);
    // Читаем текущую длину.
    if (!result) result = engine_read(engine, LENGTH_NOW, &length);
    // Получаем адрес всего поля для прохода по клеткам.
    if (!result) result = engine_board(engine, &board);
    // Ошибка чтения прерывает отрисовку, а не приводит к использованию неинициализированных данных.
    if (result) return result;

    // Ставим курсор в начало экрана и выводим заголовок со счётом и длиной.
    printf("\033[H\033[1;32m WORM / 1980\033[0m\n SCORE %d   LENGTH %d\033[K\n\n", score, length);
    // Внешний цикл идёт по строкам поля.
    for (int y = 0; y < HEIGHT; y++) {
        // Добавляем небольшой левый отступ.
        putchar(' ');
        // Внутренний цикл выводит все столбцы текущей строки.
        for (int x = 0; x < WIDTH; x++) {
            // Переводим координаты клетки в индекс массива.
            int ch = board[y * WIDTH + x];
            // Печатаем голову и тело зелёным.
            if (ch == '@' || ch == 'o') printf("\033[32m%c\033[0m", ch);
            // Печатаем цифру еды жёлтым.
            else if (ch >= '1' && ch <= '9') printf("\033[33m%c\033[0m", ch);
            // Стены и пробелы выводим обычным цветом.
            else putchar(ch);
        }
        // Переходим к следующей строке вывода.
        putchar('\n');
    }
    // Подсказка, которую видим во время обычной партии.
    const char *hint = "Collect the digit and avoid the walls and your tail.";
    // До первого хода показываем управление.
    if (*status == READY) hint = "Use an arrow or WASD to start.";
    // При столкновении выделяем красным GAME OVER и показываем перезапуск.
    if (*status == LOST) hint = "\033[1;31mGAME OVER\033[0m  Press SPACE to play again.";
    // После заполнения поля сообщаем о победе.
    if (*status == WON) hint = "You filled the board! Press SPACE to play again.";
    // При проигрыше выводим итоговые очки отдельной строкой.
    if (*status == LOST) printf("\n FINAL SCORE %d\033[K", score);
    // В остальных состояниях очищаем ту же строку от прошлого кадра.
    else printf("\n\033[K");
    // Выводим подсказку и клавиши, после чего очищаем остаток старого экрана.
    printf("\n %s\033[K\n Arrows / WASD   SPACE New game   Q Exit\033[J", hint);
    // Показываем кадр сразу, сбрасывая буфер стандартного вывода.
    fflush(stdout);
    // Для M3Result пустое значение означает успешную отрисовку.
    return NULL;
}

// Тестовый запуск читает сценарий из аргументов, без интерактивного терминала.
static M3Result probe(const Engine *engine, unsigned seed, const char *moves)
{
    // Запускаем партию и храним результат вызова.
    M3Result result = engine_init(engine, seed);
    // Выполняем символы сценария по очереди до конца строки либо до ошибки.
    for (; !result && *moves; moves++)
        // Точка моделирует ход таймера, буквы передаются игровому модулю напрямую.
        result = engine_step(engine, *moves == '.' ? 0 : *moves);

    // Выводим все клетки и показатели, чтобы сравнить работу на разных платформах.
    for (int index = 0; !result && index < LAST_FIELD; index++) {
        // Сюда мост запишет символ клетки или показатель.
        int value;
        // Считываем значение с текущим индексом.
        result = engine_read(engine, index, &value);
        // Отделяем числа пробелами, пропуская пробел перед первым числом.
        if (!result) printf("%s%d", index ? " " : "", value);
    }
    // Переходим к следующей строке вывода.
    putchar('\n');
    // Возвращаем ошибку или пустой результат в main.
    return result;
}

// Запускает интерактивный игровой цикл терминальной версии.
static M3Result play(const Engine *engine)
{
    // Если консоль настроить нельзя, печатаем понятное сообщение.
    if (!setup()) return "Run the console version in a terminal, or open Worm.html.";
    // Очищаем экран и временно прячем курсор.
    fputs("\033[2J\033[?25l", stdout);

    // Текущее время задаёт стартовое число генератора еды.
    unsigned seed = (unsigned)time(NULL);
    // Состояние партии, которое обновляет отрисовка.
    int status;
    // Запускаем партию и храним результат вызова.
    M3Result result = engine_init(engine, seed);
    // Отрисовываем первый или обновлённый кадр при успешном выполнении.
    if (!result) result = render(engine, &status);
    // Момент последнего принятого хода, от которого считаем интервал.
    uint64_t last_turn = clock_ms();
    // Продолжаем опрос клавиш и таймер, пока нет ошибки.
    while (!result) {
        // Получаем одну нормализованную команду.
        int key = read_key();
        // Завершаем цикл по Q, Escape или Ctrl+C.
        if (key == 'q' || key == 'Q' || key == 27 || key == 3) break;
        // Получаем время текущей итерации.
        uint64_t now = clock_ms();
        // Флаг принятого хода или новой партии, требующих обновить экран.
        int moved = 0;
        // Пробел начинает новую партию.
        if (key == ' ') {
            // Для повтора используем следующее начальное число генератора.
            result = engine_init(engine, ++seed);
            // Состояние поменялось, поэтому кадр нужно обновить.
            moved = 1;
        // Обрабатываем клавишу только если она действительно считана.
        } else if (key >= 0) {
            // Модуль решает, разрешён ли поворот, и при успехе выставляет moved.
            result = engine_turn(engine, key, &moved);
        }
        // Без принятого ручного хода даём червю продолжить движение раз в секунду.
        if (!result && !moved && status == PLAYING && now - last_turn >= TURN_MS) {
            // Ноль означает автоматический ход в прежнем направлении.
            result = engine_step(engine, 0);
            // Состояние поменялось, поэтому кадр нужно обновить.
            moved = 1;
        }
        // Если кадр не изменился, лишний вывод не нужен.
        if (!result && !moved) {
            // Пауза перед следующим опросом, чтобы цикл не занимал весь процессор.
            nap();
            // Остальные события этого типа пропускаем.
            continue;
        }
        // После принятой команды отсчитываем новую секунду от текущего момента.
        last_turn = now;
        // Отрисовываем первый или обновлённый кадр при успешном выполнении.
        if (!result) result = render(engine, &status);
    }
    // Возвращаем курсор и обычный цвет перед выходом.
    puts("\033[?25h\033[0m");
    // Восстанавливаем исходные режимы консоли.
    restore();
    // Возвращаем ошибку или пустой результат в main.
    return result;
}

// Точка входа. argc — число аргументов, argv — их строки.
int main(int argc, char **argv)
{
    // Отдельный режим печатает версию, не начиная игру.
    if (argc > 1 && strcmp(argv[1], "--version") == 0) {
        // Печатаем строку версии вместе с разрядностью нативной программы.
        printf("Worm (1980), portable edition, %u-bit host\n",
               // Размер указателя в байтах умножаем на 8 для перевода в биты.
               (unsigned)(sizeof(void *) * 8));
        return 0;
    }
    // Начинаем с пустой структуры моста, чтобы её безопасно было освободить.
    Engine engine = {0};
    // Загружаем движок и ищем экспортированные функции.
    M3Result result = engine_open(&engine);
    // Выбираем режим запуска только при успешном открытии движка.
    if (!result) {
        // Параметры --probe требуют начальное число и строку ходов.
        if (argc == 4 && strcmp(argv[1], "--probe") == 0)
            // Читаем десятичное seed и запускаем тестовую последовательность.
            result = probe(&engine, (unsigned)strtoul(argv[2], NULL, 10), argv[3]);
        // Без дополнительных аргументов запускаем настоящую игру.
        else if (argc == 1)
            // Передаём управление игровому циклу.
            result = play(&engine);
        else
            // Неверный набор аргументов получает подсказку по запуску.
            result = "Usage: worm [--version | --probe seed moves]";
    }
    // Ошибки выводим отдельно в stderr.
    if (result) fprintf(stderr, "%s\n", result);
    // Удаляем среду WebAssembly даже при частичной инициализации.
    engine_close(&engine);
    // Код завершения 0 означает успех, 1 означает ошибку.
    return result != NULL;
}
