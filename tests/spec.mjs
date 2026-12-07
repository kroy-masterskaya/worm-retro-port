import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

// Пути к модулю WebAssembly, нативному исполняемому файлу и готовой странице.
const [modulePath, nativePath, htmlPath] = process.argv.slice(2);
// Читаем байты игрового модуля для запуска тестов.
const bytes = readFileSync(modulePath);
// Считываем готовый HTML для проверки встраивания.
const html = readFileSync(htmlPath, "utf8");
// Находим строку Base64 с кодом модуля.
const embedded = html.match(/const moduleBytes = "([A-Za-z0-9+/=]+)";/);
// Сборка неправильная, если HTML не содержит встроенный модуль.
assert.ok(embedded);
// Проверяем совпадение встроенных и исходных байтов.
assert.deepEqual(Buffer.from(embedded[1], "base64"), bytes);
// Запускаем тот же модуль в Node.js и получаем его функции.
const { instance: { exports: game } } = await WebAssembly.instantiate(bytes);
// Контрольные размеры поля вместе со стенами.
const WIDTH = 28, HEIGHT = 16, CELLS = WIDTH * HEIGHT;
// Индексы счёта, состояния и длины для проверки игровых данных.
const SCORE = CELLS, STATUS = CELLS + 1, LENGTH = CELLS + 2;
// Индексы запаса роста и направления.
const GROWING = CELLS + 3, DIRECTION = CELLS + 4;
// Ожидаемые номера состояний модуля.
const READY = 0, PLAYING = 1, LOST = 2, WON = 3;
// Коды символов пустой клетки, стены, головы и тела.
const SPACE = 32, WALL = 42, HEAD = 64, BODY = 111;
// В сценариях точка обозначает шаг таймера, буквы — направления.
const step = key => game.worm_step(key === "." ? 0 : key.charCodeAt(0));
// Снимок содержит поле целиком и все проверяемые показатели.
const snapshot = () => Array.from({ length: DIRECTION + 1 }, (_, index) => game.worm_read(index));
// Отдельно читаем массив клеток из памяти, как это делает браузер.
const readBoard = () => Array.from(new Uint8Array(game.memory.buffer, game.worm_board(), CELLS));

game.worm_init(1);
// Сохраняем эталон начальной партии для сравнения после сброса.
const start = snapshot();
assert.equal(start[STATUS], READY);
assert.equal(start[LENGTH], 8);
assert.equal(start.indexOf(HEAD), 8 * WIDTH + 9);
step(".");
step("?");
assert.deepEqual(snapshot(), start);
console.log("PASS: initial position, unknown key and idle before first move");

step("l");
assert.equal(game.worm_read(STATUS), PLAYING);
assert.equal(readBoard().indexOf(HEAD), start.indexOf(HEAD) + 1);
step(".");
assert.equal(readBoard().indexOf(HEAD), start.indexOf(HEAD) + 2);
assert.equal(game.worm_read(DIRECTION), "l".charCodeAt(0));
console.log("PASS: manual movement and automatic step");

game.worm_init(51);
assert.equal(readBoard()[234], "8".charCodeAt(0));
step("l");
assert.equal(game.worm_read(SCORE), 8);
assert.equal(game.worm_read(GROWING), 8);
step("l");
assert.equal(game.worm_read(LENGTH), 9);
assert.equal(game.worm_read(GROWING), 7);
console.log("PASS: eating a digit scores and extends the body on subsequent steps");

game.worm_init(1);
step("h");
assert.equal(game.worm_read(STATUS), LOST);
game.worm_init(1);
// Двигаемся вправо до столкновения с границей.
for (let i = 0; i < 18; ++i) step("l");
assert.equal(game.worm_read(STATUS), LOST);
// Снимок после поражения нужен, чтобы проверить отсутствие дальнейших изменений.
const lost = snapshot();
step("k");
assert.deepEqual(snapshot(), lost);
game.worm_init(1);
assert.deepEqual(snapshot(), start);
console.log("PASS: wall collision, body collision, final state and restart");

game.worm_init(1);
step("L");
assert.equal(readBoard().indexOf(HEAD), start.indexOf(HEAD) + 9);
console.log("PASS: historical uppercase quick movement");

game.worm_init(1);
assert.equal(game.worm_turn("h".charCodeAt(0)), 0);
assert.deepEqual(snapshot(), start);
assert.equal(game.worm_turn("K".charCodeAt(0)), 0);
assert.equal(game.worm_turn("k".charCodeAt(0)), 1);
assert.equal(game.worm_turn("j".charCodeAt(0)), 0);
assert.equal(readBoard().indexOf(HEAD), start.indexOf(HEAD) - WIDTH);
assert.equal(game.worm_turn("h".charCodeAt(0)), 1);
assert.equal(readBoard().indexOf(HEAD), start.indexOf(HEAD) - WIDTH - 1);
console.log("PASS: interactive inputs move once and ignore U-turns");


// Проверяет свойства, которые должны выполняться после каждого случайного хода.
function properties(before, after, key) {
    // Выделяем клетки из снимка, отбрасывая показатели в его конце.
    const field = after.slice(0, CELLS);
    // Чтение через функцию и чтение напрямую из памяти обязаны совпадать.
    assert.deepEqual(field, readBoard());
    // Счётчики типов клеток для проверки головы, длины и еды.
    let heads = 0, bodies = 0, digits = 0;
    // Проходим по полю целиком, включая границы.
    for (let i = 0; i < CELLS; i++) {
        // Определяем столбец, строку и код текущего символа.
        const x = i % WIDTH, y = Math.floor(i / WIDTH), tile = field[i];
        // Для любой клетки по краю должен сохраниться символ стены.
        if (x === 0 || x === WIDTH - 1 || y === 0 || y === HEIGHT - 1)
            // Принимаем по краю только стену.
            assert.equal(tile, WALL);
        else if (tile === HEAD) heads++;
        else if (tile === BODY) bodies++;
        else if (tile >= 49 && tile <= 57) digits++;
        else assert.equal(tile, SPACE);
    }
    // На поле всегда должна быть ровно одна голова.
    assert.equal(heads, 1);
    // Число показанных частей червя должно совпадать с его длиной.
    assert.equal(bodies + heads, after[LENGTH]);
    // До заполнения поля на нём ровно одна цифра еды.
    assert.equal(digits, after[STATUS] === WON ? 0 : 1);
    // Счёт за один ход не уменьшается.
    assert.ok(after[SCORE] >= before[SCORE]);
    // Запас роста не может быть отрицательным.
    assert.ok(after[GROWING] >= 0);
    // Для обычного успешного шага проверяем ровно одно смещение головы.
    if (after[STATUS] === PLAYING && /^[hjkl.]$/.test(key)) {
        // Изменение индекса массива для каждого направления.
        const delta = { h: -1, j: WIDTH, k: -WIDTH, l: 1 };
        // При автоходе направление берём из состояния после шага.
        const finalKey = String.fromCharCode(after[DIRECTION]);
        // Проверяем точную разницу индексов головы до и после шага.
        assert.equal(after.indexOf(HEAD) - before.indexOf(HEAD), delta[finalKey]);
    }
    // Завершённая партия не должна меняться от новых ходов.
    if (before[STATUS] >= LOST) assert.deepEqual(after, before);
}

// Фиксированное начальное число генератора тестов.
let rng = 0x7a840123;
// Число проверок, сделанных до завершения партии.
let active = 0;
// Обычные команды, таймер, исторические серии ходов и неизвестная клавиша.
const keys = "hjkl..HJKL?";
// Проверяем 256 воспроизводимых начальных положений еды.
for (let seed = 1; seed <= 256; seed++) {
    game.worm_init(seed);
    // Для каждого начального числа выполняем 96 команд.
    for (let i = 0; i < 96; i++) {
        // Делаем очередной шаг генератора, сохраняя значение в 32 битах.
        rng = (Math.imul(rng, 1664525) + 1013904223) >>> 0;
        // Выбираем команду по остатку от деления.
        const key = keys[rng % keys.length];
        // Сохраняем состояние перед командой.
        const before = snapshot();
        step(key);
        // Фиксируем результат команды для проверки инвариантов.
        const after = snapshot();
        // Проверяем, что новый снимок соответствует правилам.
        properties(before, after, key);
        // Учитываем команды, отправленные в незавершившуюся игру.
        if (before[STATUS] < LOST) active++;
        // Иногда перезапускаем завершившуюся игру, чтобы проверять больше активных ходов.
        if (after[STATUS] >= LOST && i % 4 === 3) game.worm_init(rng);
    }
}
// Защита от ложного прохождения тестов при почти сплошных ходах после поражения.
assert.ok(active > 8000);
console.log(`PASS: 24,576 generated steps (${active} before game over)`);

// Сравниваем два движка на одинаковых начальных числах и сценариях.
for (const [seed, moves] of [[1, ""], [51, "l.l"], [1, "h"], [42, "K..Jl"], [81, "l.k..hjj"], [9, "LkKhh.j"]]) {
    game.worm_init(seed);
    // Прокручиваем команды в WebAssembly Node.js.
    for (const move of moves) step(move);
    // Выполняем те же команды нативной программой с wasm3.
    const output = execFileSync(nativePath, ["--probe", String(seed), moves], { encoding: "utf8" });
    // Сравниваем все клетки и игровые показатели, а не только счёт.
    assert.deepEqual(output.trim().split(" ").map(Number), snapshot());
}
console.log("PASS: six full state comparisons between wasm3 and the WebAssembly engine");
