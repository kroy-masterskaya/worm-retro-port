import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

const [modulePath, nativePath, htmlPath] = process.argv.slice(2);
const bytes = readFileSync(modulePath);
const html = readFileSync(htmlPath, "utf8");
const embedded = html.match(/const moduleBytes = "([A-Za-z0-9+/=]+)";/);
assert.ok(embedded);
assert.deepEqual(Buffer.from(embedded[1], "base64"), bytes);
const { instance: { exports: game } } = await WebAssembly.instantiate(bytes);
const WIDTH = 28, HEIGHT = 16, CELLS = WIDTH * HEIGHT;
const SCORE = CELLS, STATUS = CELLS + 1, LENGTH = CELLS + 2;
const GROWING = CELLS + 3, DIRECTION = CELLS + 4;
const READY = 0, PLAYING = 1, LOST = 2, WON = 3;
const SPACE = 32, WALL = 42, HEAD = 64, BODY = 111;
const step = key => game.worm_step(key === "." ? 0 : key.charCodeAt(0));
const snapshot = () => Array.from({ length: DIRECTION + 1 }, (_, index) => game.worm_read(index));
const readBoard = () => Array.from(new Uint8Array(game.memory.buffer, game.worm_board(), CELLS));

game.worm_init(1);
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
for (let i = 0; i < 18; ++i) step("l");
assert.equal(game.worm_read(STATUS), LOST);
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


function properties(before, after, key) {
    const field = after.slice(0, CELLS);
    assert.deepEqual(field, readBoard());
    let heads = 0, bodies = 0, digits = 0;
    for (let i = 0; i < CELLS; i++) {
        const x = i % WIDTH, y = Math.floor(i / WIDTH), tile = field[i];
        if (x === 0 || x === WIDTH - 1 || y === 0 || y === HEIGHT - 1)
            assert.equal(tile, WALL);
        else if (tile === HEAD) heads++;
        else if (tile === BODY) bodies++;
        else if (tile >= 49 && tile <= 57) digits++;
        else assert.equal(tile, SPACE);
    }
    assert.equal(heads, 1);
    assert.equal(bodies + heads, after[LENGTH]);
    assert.equal(digits, after[STATUS] === WON ? 0 : 1);
    assert.ok(after[SCORE] >= before[SCORE]);
    assert.ok(after[GROWING] >= 0);
    if (after[STATUS] === PLAYING && /^[hjkl.]$/.test(key)) {
        const delta = { h: -1, j: WIDTH, k: -WIDTH, l: 1 };
        const finalKey = String.fromCharCode(after[DIRECTION]);
        assert.equal(after.indexOf(HEAD) - before.indexOf(HEAD), delta[finalKey]);
    }
    if (before[STATUS] >= LOST) assert.deepEqual(after, before);
}

let rng = 0x7a840123;
let active = 0;
const keys = "hjkl..HJKL?";
for (let seed = 1; seed <= 256; seed++) {
    game.worm_init(seed);
    for (let i = 0; i < 96; i++) {
        rng = (Math.imul(rng, 1664525) + 1013904223) >>> 0;
        const key = keys[rng % keys.length];
        const before = snapshot();
        step(key);
        const after = snapshot();
        properties(before, after, key);
        if (before[STATUS] < LOST) active++;
        if (after[STATUS] >= LOST && i % 4 === 3) game.worm_init(rng);
    }
}
assert.ok(active > 8000);
console.log(`PASS: 24,576 generated steps (${active} before game over)`);

for (const [seed, moves] of [[1, ""], [51, "l.l"], [1, "h"], [42, "K..Jl"], [81, "l.k..hjj"], [9, "LkKhh.j"]]) {
    game.worm_init(seed);
    for (const move of moves) step(move);
    const output = execFileSync(nativePath, ["--probe", String(seed), moves], { encoding: "utf8" });
    assert.deepEqual(output.trim().split(" ").map(Number), snapshot());
}
console.log("PASS: six full state comparisons between wasm3 and the WebAssembly engine");
