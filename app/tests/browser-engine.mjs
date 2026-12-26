// The browser app's engine and games, verbatim from reference/grimoire-of-oxo-48k.html, driven by a
// deterministic xorshift32 (the firmware's) for N steps; prints the same per-step state lines the
// firmware's host build logs (app_expect / evlog_step), so the two can be diffed (verify.sh).
//   node app/tests/browser-engine.mjs cfg.json
// cfg: {seed, bpm, skill, keep, rate, keepm, rate4, locked, steps}
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const html = fs.readFileSync(path.join(here, '../../reference/grimoire-of-oxo-48k.html'), 'utf8');
const src = html.match(/<script id="engine">([\s\S]*?)<\/script>/)[1];
const E = new Function(src + '; return { Beeper, LINES, winLine, score, chooseMove, drop, four, chooseColumn };')();
const cfg = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));

// the firmware's xorshift32 (oxo_engine.c rng_next / rng_f)
let rng = (cfg.seed >>> 0) || 0xACE1;
function rngNext() {
  let x = rng;
  x ^= x << 13; x >>>= 0;
  x ^= x >>> 17;
  x ^= x << 5; x >>>= 0;
  rng = x;
  return x;
}
const rngF = () => (rngNext() >>> 8) * (1 / 16777216);

// the second script's constants
const TYPES = ['beep', 'snare', 'kick', 'mel'];
const ROWNOTES = [['A', 220], ['C', 261.63], ['D', 293.66], ['E', 329.63], ['G', 392], ['A', 440]];
const RELEASE = [.5, 1, 2, 3, 4, 6, 8];
const NOTES = [523.25, 587.33, 659.25, 783.99, 880, 1046.5, 1174.66, 1318.5, 1568];
const DEFAULT_LEN = { kick: 24063, snare: 37188, beep: 9844 };

const bpm = cfg.bpm, skill = cfg.skill / 100, keep = cfg.keep, rate = cfg.rate, keepm = cfg.keepm, rate4 = cfg.rate4;
const S = { hits: [], notes: [], wins: { X: 0, O: 0, D: 0 }, locked: !!cfg.locked };
let four4, starter4 = 'R', wait4 = 0, forced4 = null;
let game, starter = 'X', wait = 0, forced = null, cwin = 0;

const newGame = () => { game = { b: Array(9).fill(''), p: starter, over: false, line: null }; starter = starter === 'X' ? 'O' : 'X'; };
const newFour = () => { four4 = { g: Array(42).fill(''), p: starter4, over: false, last: -1 }; starter4 = starter4 === 'R' ? 'Y' : 'R'; cwin = 0; };
newGame();
newFour();

const secsFor = col => RELEASE[col] * 15 / bpm;
const trimNotes = () => { S.notes = S.notes.slice(-keepm); };
const trim = () => { S.hits = S.hits.slice(-keep); };
function addHit(at, type, freq) {
  if (S.locked) return;
  S.hits = S.hits.filter(h => !(h.step === at && h.type === type));
  S.hits.push({ step: at, type, freq });
  trim();
}
function move(at) {
  if (game.over) { newGame(); return; }
  const i = forced !== null && !game.b[forced] ? forced : E.chooseMove(game.b, game.p, skill, rngF);
  forced = null;
  game.b[i] = game.p;
  game.line = E.winLine(game.b) || null;
  if (game.line || game.b.every(x => x)) {
    game.over = true;
    const res = game.line ? game.p : 'D';
    S.wins[res]++;
    addHit(at, { X: 'beep', O: 'snare', D: 'kick' }[res], NOTES[i]);
  } else game.p = game.p === 'X' ? 'O' : 'X';
}
function move4(at) {
  const f = four4;
  if (f.over) { newFour(); return null; }
  const c = forced4 !== null && E.drop(f.g, forced4) >= 0 ? forced4 : E.chooseColumn(f.g, f.p, skill, rngF);
  forced4 = null;
  const r = E.drop(f.g, c);
  f.g[r * 7 + c] = f.p; f.last = r * 7 + c;
  if (!S.locked) { S.notes = S.notes.filter(n => n.step !== at); S.notes.push({ step: at, row: r, col: c }); trimNotes(); }
  if (E.four(f.g, r, c, f.p)) { f.over = true; cwin = f.p === 'R' ? 1 : 2; }
  else if (f.g.every(x => x)) { f.over = true; cwin = 0; }
  else f.p = f.p === 'R' ? 'Y' : 'R';
  return { row: r, col: c };
}

const pad2 = n => String(n).padStart(2, '0');
const bmap = { '': '0', X: '1', O: '2' };
const gmap = { '': '0', R: '1', Y: '2' };
const tc = { beep: 'b', snare: 's', kick: 'k', mel: 'm' };
let step = 0;
let out = '';
const beep = new E.Beeper();
const chunks = [];
const stepLen = Math.round(44100 * 15 / bpm);
for (let n = 0; n < cfg.steps; n++) {
  if (wait <= 0) { move(step); wait = rate; }
  wait--;
  if (wait4 <= 0) { move4(step); wait4 = rate4; }
  wait4--;
  const trig = [];
  const notesAt = S.notes.filter(x => x.step === step);
  const hitsAt = S.hits.filter(h => h.step === step);
  notesAt.forEach(x => trig.push(['m', Math.round(ROWNOTES[x.row][1] * 100), Math.round(secsFor(x.col) * 109375)]));
  hitsAt.forEach(h => trig.push([tc[h.type], Math.round(h.freq * 100), DEFAULT_LEN[h.type]]));
  if (cfg.audio) {                                   // the browser's schedule(): trigger, then render the step
    notesAt.forEach(x => beep.trigger('mel', ROWNOTES[x.row][1], secsFor(x.col)));
    hitsAt.forEach(h => beep.trigger(h.type, h.freq));
    const buf = new Float32Array(stepLen);
    beep.render(buf, 44100);
    chunks.push(buf);
  }
  let nmask = 0;
  if (game.line) for (const i of game.line) nmask |= 1 << i;
  out += `step=${pad2(step)} b=${game.b.map(x => bmap[x]).join('')} g=${four4.g.map(x => gmap[x]).join('')} ` +
    `np=${game.p === 'X' ? 1 : 2} nover=${game.over ? 1 : 0} nmask=${nmask} cp=${four4.p === 'R' ? 1 : 2} ` +
    `cover=${four4.over ? 1 : 0} c4win=${cwin} wins=${S.wins.X}/${S.wins.O}/${S.wins.D} nh=${S.hits.length} nn=${S.notes.length} ` +
    `trig=${trig.map(t => `${t[0]}:${t[1]}:${t[2]}`).join(',')} ` +
    `hits=${S.hits.map(h => `${h.step}:${TYPES.indexOf(h.type)}:${Math.round(h.freq * 100)}`).join(';')} ` +
    `notes=${S.notes.map(x => `${x.step}:${x.row}:${x.col}`).join(';')}\n`;
  step = (step + 1) % 16;
}
if (cfg.audio) {
  const total = chunks.reduce((a, b) => a + b.length, 0);
  const all = new Float32Array(total);
  let at = 0;
  for (const c of chunks) { all.set(c, at); at += c.length; }
  fs.writeFileSync(cfg.audio, Buffer.from(all.buffer));
}
process.stdout.write(out);
