const DSM = (function(){
const PAL = {
  Original: { t1:'#d0a35a', t2:'#7fa996', t3:'#8e9fc6', t4:'#b394c2', bg:'#15130f', top:'#221f19', topText:'#d3c8ae', frame:'#3a342a', text:'#e6dcc3', dim:'#91876f', cell:'#211e18', sel:'#332e25', panel:'#1c1a15', rec:'#c4452e', meter:'#93a66a', track:'#2c2922', wave:'#8d826c', waveBg:'#191712', waveOff:'#575043', marker:'#d8873a', warn:'#d2a94f' },
  Monochrome: { t1:'#ffffff', t2:'#c4c4c4', t3:'#8f8f8f', t4:'#dddddd', bg:'#000000', top:'#000000', topText:'#ffffff', frame:'#7f7f7f', text:'#ffffff', dim:'#8a8a8a', cell:'#000000', sel:'#262626', panel:'#000000', rec:'#ffffff', meter:'#ffffff', track:'#3a3a3a', wave:'#7f7f7f', waveBg:'#000000', waveOff:'#4a4a4a', marker:'#ffffff', warn:'#ffffff' }
};
const F = { R14:[14,400], L17:[17,400], B14:[14,700], B17:[17,700], R12:[12,400] };
let c, cur, E, O, W;
const A = (x, a) => 'rgba(' + parseInt(x.substr(1, 2), 16) + ',' + parseInt(x.substr(3, 2), 16) + ',' + parseInt(x.substr(5, 2), 16) + ',' + a + ')';
function begin(){ E = []; O = []; W = []; cur = E; }
function inO(fn){ const p = cur; cur = O; fn(); cur = p; }
function el(o){ const e = { x:0, y:0, W:'auto', H:'auto', bg:'transparent', bd:'none', rad:'0', fg:'transparent', fs:12, fw:400, lh:14, al:'left', t:'', ...o }; cur.push(e); return e; }
function R(x, y, w, h, bg){ return el({ x, y, W: w + 'px', H: h + 'px', bg }); }
function RR(x, y, w, h, bg, r){ const e = R(x, y, w, h, bg); e.rad = (r || 6) + 'px'; return e; }
function T(x, y, t, f, fg, w, al){ const [fs, fw] = F[f]; return el({ x, y, t: String(t), fs, fw, lh: fs + 4, fg, W: w ? w + 'px' : 'auto', al: al || 'left' }); }
function Cc(x, y, d, bg){ return el({ x, y, W: d + 'px', H: d + 'px', bg, rad: '50%' }); }
function box(x, y, w, h, col, px){ return el({ x, y, W: w + 'px', H: h + 'px', bd: (px || 1) + 'px solid ' + col, rad: '6px' }); }
function tag(x, y, t, filled, col, fg){ const w = t.length * 7 + 12; el({ x, y, rad:'6px', W: w + 'px', H: '18px', bg: filled ? col : 'transparent', bd: filled ? 'none' : '1px solid ' + col, fg: fg || (filled ? c.bg : c.text), fs:12, fw:400, lh: filled ? 18 : 16, al:'center', t }); return w; }
function cols(xs, y, hh, fill){ let d = ''; xs.forEach(x => { d += 'M' + x + ' ' + y + 'h1v' + hh + 'h-1z'; }); if (xs.length) W.push({ d, fill, n: xs.length }); }
function rng(seed){ return () => { seed = seed + 0x6D2B79F5 | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
function env(type, n){
  const r = rng(type === 'guitar' ? 7 : type === 'drums' ? 13 : 29), out = [];
  for (let i = 0; i < n; i++) {
    const t = i / n * 16; let v;
    if (type === 'guitar') { v = 0.14 + 0.72 * Math.exp(-(t % 2) * 1.3); v *= 0.8 + 0.2 * r(); }
    else if (type === 'drums') { const b = t % 1; v = 0.95 * Math.exp(-b * 9); if (Math.floor(t) % 2 === 1) v = Math.max(v, 0.78 * Math.exp(-b * 6)); v = Math.max(v, 0.06); v *= 0.85 + 0.15 * r(); }
    else { const b = t % 1; const amp = 0.7 + 0.25 * Math.abs(Math.sin(Math.floor(t) * 1.7)); v = b < 0.82 ? amp * (1 - 0.35 * b) : 0.08; v *= 0.9 + 0.1 * r(); }
    out.push(v);
  }
  return out;
}
const HI = { guitar: env('guitar', 600), drums: env('drums', 600), bass: env('bass', 600) };
function wave(x0, cy, a, e, fill, upto){ let d = '', k = 0; for (let i = 0; i < e.length; i++) { if (upto != null && i >= upto) break; const hh = Math.max(2, Math.round(e[i] * a * 2)); d += 'M' + (x0 + i) + ' ' + Math.round(cy - hh / 2) + 'h1v' + hh + 'h-1z'; k++; } if (k) W.push({ d, fill, n: k, bmp: true }); }
const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;');
const h1 = e => '<div style="position:absolute;left:' + e.x + 'px;top:' + e.y + 'px;width:' + e.W + ';height:' + e.H + ';box-sizing:border-box;background:' + e.bg + ';border:' + e.bd + ';border-radius:' + e.rad + ';color:' + e.fg + ';font-size:' + e.fs + 'px;font-weight:' + e.fw + ';line-height:' + e.lh + 'px;text-align:' + e.al + ';white-space:nowrap;overflow:hidden;">' + esc(e.t) + '</div>';
function cost(){
  let b = 0, last = null;
  const col = x => { if (x !== last) { b += 4; if (/rgba/.test(x) !== /rgba/.test(last || '')) b += 4; last = x; } };
  [...E, ...O].forEach(e => {
    if (e.bg !== 'transparent') { col(e.bg); b += e.rad === '50%' ? 24 : 20; }
    if (e.bd !== 'none') { col(e.bd.split(' ')[2]); b += 20; }
    if (e.t) { col(e.fg); b += 16 + 6 * e.t.length; }
  });
  W.forEach(w => { col(w.fill); b += w.bmp ? 40 : 12 + 8 * w.n; });
  return b;
}
function end(){
  const html = STYLEALL(E).map(h1).join('') + '<svg width="800" height="480" style="position:absolute;left:0;top:0;shape-rendering:crispEdges;">' + W.map(w => '<path d="' + w.d + '" fill="' + w.fill + '"></path>').join('') + '</svg>' + STYLEALL(O).map(h1).join('');
  const node = React.createElement('div', { style: { position:'relative', width:800, height:480, overflow:'hidden', background:c.bg, fontFamily:'Archivo, Helvetica, sans-serif' }, dangerouslySetInnerHTML: { __html: html } });
  const all = [...E, ...O]; let nr = 0, nrr = 0, nc = 0, nt = 0;
  all.forEach(e => { if (e.bg !== 'transparent' || e.bd !== 'none') { if (e.rad === '50%') nc++; else if (e.rad !== '0') nrr++; else nr++; } if (e.t) nt++; });
  const bm = W.filter(w => w.bmp).length, pa = W.length - bm;
  return { node, count: (nr + nrr + nc + W.length) + ' shapes (' + nr + ' rect, ' + nrr + ' rounded, ' + nc + ' circle, ' + pa + ' tick path' + (bm ? ', ' + bm + ' bitmap' : '') + ') · ' + nt + ' texts · ≈ ' + (cost() / 1000).toFixed(1) + ' KB of 7.0' };
}
/* shared parts */
function meter(x, y, L){
  T(x, y + 3, 'LOAD', 'R12', c.dim); R(x + 36, y + 9, 44, 4, c.track);
  const w = Math.round(44 * L.v); if (w) R(x + 36, y + 9, w, 4, L.shed ? c.warn : c.meter);
  T(x + 84, y + 3, (L.shed ? 'shedding ' : 'dropped ') + L.n, 'R12', L.shed || L.n ? c.warn : c.dim, 76, 'right');
}
function topBar(o){
  const p = { name:'Basement 04', unsaved:true, tempo:'115.0', bars:'4', pos:'3.1.01', src:'LINE', ...(o || {}) };
  R(0, 0, 800, 32, c.top); R(0, 31, 800, 1, c.frame);
  T(12, 6, p.name, 'B17', c.topText, 110);
  if (p.unsaved) R(Math.round(18 + p.name.length * 9.6), 13, 6, 6, c.warn);
  R(140, 8, 1, 16, c.frame); T(150, 9, 'BPM', 'R12', c.dim); T(180, 6, p.tempo, 'B17', c.topText, 52);
  R(240, 8, 1, 16, c.frame); T(250, 9, 'BARS', 'R12', c.dim); T(286, 6, p.bars, 'B17', c.topText, 28);
  R(322, 8, 1, 16, c.frame); T(332, 9, 'POS', 'R12', c.dim); T(362, 6, p.pos, 'B17', c.topText, 74);
  R(446, 8, 1, 16, c.frame); T(456, 9, 'IN', 'R12', c.dim); T(474, 7, p.src, 'R14', c.topText, 64);
  if (p.load) { R(616, 8, 1, 16, c.frame); meter(626, 6, p.load); }
}
function btns(list){
  inO(() => {
    R(0, 440, 800, 40, c.bg);
    list.forEach((it, i) => {
      const o = typeof it === 'string' ? { t: it } : it, x = i * 100 + 1;
      RR(x, 443, 97, 35, o.on ? c.sel : c.cell); if (o.on) RR(x + 36, 445, 25, 3, c.text, 1);
      if (!o.t) return;
      if (o.icon) { if (o.icon === 'rec') Cc(x + 22, 455, 10, c.rec); else if (o.icon === 'stop') R(x + 22, 455, 10, 10, c.text); else T(x + 19, 449, '▶', 'B17', c.text); T(x + 40, 450, o.t, 'R14', c.text); }
      else T(x, 450, o.t, 'R14', o.dim ? c.dim : c.text, 97, 'center');
    });
  });
}
function footer(h){ R(0, 396, 800, 1, c.frame); T(14, 407, h, 'R14', c.text, 772); }
function fields(list, y, focus, x0, gap){
  let x = x0 == null ? 14 : x0;
  list.forEach((f, i) => {
    const on = i === focus, h = f.h || 48;
    if (on) { RR(x, y, f.w, h, c.sel); R(x, y, f.w, 2, c.text); } else if (f.box) RR(x, y, f.w, h, c.panel);
    if (f.cap) T(x + 10, y + 7, f.cap, 'R12', c.dim, f.w - 14);
    T(x + 10, y + 23, f.v, 'B17', f.dim ? c.dim : f.ch ? c.marker : c.text, f.w - 20);
    if (f.bar != null) { R(x + 10, y + h - 7, f.w - 20, 3, c.track); if (f.bi) { const cx = x + Math.round(f.w / 2), o = Math.round((f.w - 20) / 2 * f.bar); R(Math.min(cx, cx + o), y + h - 7, Math.max(2, Math.abs(o)), 3, c.text); R(cx, y + h - 10, 1, 9, c.dim); } else { const w = Math.round((f.w - 20) * f.bar); if (w) R(x + 10, y + h - 7, w, 3, f.ch ? c.marker : c.text); } }
    x += f.w + (gap == null ? 4 : gap);
  });
}
function fieldsV(list, x, y, w, focus){ list.forEach((f, i) => fields([{ ...f, w }], y + i * 52, i === focus ? 0 : -1, x)); }
function ms(x, y, t, on){ if (on) el({ x, y, W:'18px', H:'18px', rad:'6px', bg: t === 'M' ? c.marker : c.text, fg: c.bg, fs:12, lh:18, al:'center', t }); else T(x, y + 1, t, 'R12', c.dim, 18, 'center'); }
const LVX = { '.':0, g:1, x:2, X:3 };
const P = s => [...s].map(ch => LVX[ch] || 0);
const VOICES = ['Kick','Kick alt','Snare','Snare alt','Closed hat','Hat alt','Open hat','Open alt','Clap','Rim','Tom 1','Tom 2','Conga','Bell','Shaker','Tamb'];
const AMEN = { K:'X.x.......Xx....', S:'....X..g.g..X..g', H:'x.x.X.x.x.x.X.x.', O:'................' };
const FUNKY = { K:'X.x...x...x..x..X.x...x...x.....', S:'....X..g.g.gX..g.g..X..g.g.gX..g', H:'xxxxxxx.xxxxx.xxxxxxxxx.xxxxx.xx', O:'.......x.....x.........x.....x..' };
const BOOM = { K:'X......x..X.....X......x..X..x..X......x..X.....X......x........', S:'....X.......X..g....X.......X.......X.......X..g....X...g.gxXxXX', H:'x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.....', O:'..............................x.................................', C:'....x.......x.......x.......x.......x.......x.......x...........', SH:'gxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgxgx', TB:'..g...g...g...g...g...g...g...g...g...g...g...g...g...g...g...g.' };
const core = (p, extra) => [{ name:'Kick', st:P(p.K) }, { name:'Snare', st:P(p.S) }, { name:'Closed hat', st:P(p.H) }, { name:'Open hat', st:P(p.O) }].map((l, i) => ({ ...l, ...((extra || {})[i] || {}) }));
function laneRow(L, y, lh, g, sel){
  RR(14, y, 142, lh, sel ? c.sel : c.panel); if (sel) RR(18, y + 6, 3, lh - 12, c.text, 2);
  const ty = y + Math.round((lh - 18) / 2);
  T(26, ty, L.name, sel ? 'B14' : 'R14', L.mute ? c.dim : c.text, 82);
  if (L.len) inO(() => { RR(140, y - 8, 20, 14, c.marker, 3); T(140, y - 8, String(L.len), 'R12', c.bg, 20, 'center'); });
  ms(112, ty, 'M', L.mute); ms(134, ty, 'S', L.solo);
  RR(160, y, 608, lh, c.waveBg);
  const hs = lh >= 28 ? [0, 8, 18, 26] : [0, 6, 12, 18];
  for (let i = 0; i < g.n; i++) {
    const k = g.from + i, s = L.st[k]; if (!s || (L.len && k % g.total >= L.len && !L.wrap)) continue;
    const x = Math.max(161, Math.min(767 - g.cw, 160 + Math.round((i + ((L.off || {})[k] || 0)) * g.pitch) + 1)), h = hs[s], dr = L.drop && L.drop(k, s);
    RR(x, y + lh - 2 - h, g.cw, h, L.mute || dr ? c.waveOff : s === 3 ? c.text : s === 2 ? A(c.text, 0.6) : A(c.text, 0.35), Math.min(6, Math.floor(Math.min(h, g.cw) / 2)));
    if (L.mk && L.mk.includes(k)) R(x + g.cw - 5, y + 2, 4, 4, c.marker);
  }
  if (L.len) { const lx = 160 + Math.round((L.len - g.from) * g.pitch); if (lx < 768) inO(() => { R(Math.max(160, lx), y, 768 - Math.max(160, lx), lh, 'rgba(0,0,0,0.55)'); R(Math.max(160, lx), y, 2, lh, c.marker); }); }
}
function grid(o){
  const n = o.view, pitch = 608 / n, cw = Math.round(pitch) - 2, y0 = o.y0 || 96, from = o.from || 0, g = { pitch, cw, from, n, total: o.total || n };
  const lanes = o.lanes, H = lanes.length * 34 - 4, xs = i => 160 + Math.round(i * pitch);
  const phIn = o.ph != null && o.ph >= from && o.ph < from + n;
  if (phIn) RR(xs(o.ph - from), y0 - 16, cw + 1, 13, c.sel, 3);
  for (let i = 0; i < n; i += 4) { const k = from + i, bar = Math.floor(k / 16) + 1, st = k % 16; const lab = n === 16 ? String(st + 1) : st === 0 ? 'Bar ' + bar : ''; if (lab) T(xs(i) + 3, y0 - 18, lab, 'R12', phIn && Math.floor((o.ph - from) / 4) === i / 4 ? c.text : c.dim); }
  cols([...Array(n).keys()].filter(i => i % 4).map(xs), y0 - 5, 2, c.dim);
  if (o.total > n || n > 16) { T(14, y0 - 18, 'Bars', 'R12', c.dim); const nb = (o.total || n) / 16; for (let b = 0; b < nb; b++) { const on = b >= from / 16 && b < (from + n) / 16; R(52 + b * 24, y0 - 14, 20, 8, on ? A(c.text, 0.5) : c.track); if (o.ph != null && Math.floor(o.ph / 16) === b) R(52 + b * 24, y0 - 6, 20, 2, c.marker); } }
  lanes.forEach((L, i) => laneRow(L, y0 + i * 34, 30, g, o.cur === i));
  cols([...Array(n).keys()].filter(i => i && i % 4 === 0 && i % 16).map(xs), y0, H, A(c.text, 0.12));
  if (n > 16) cols([...Array(n).keys()].filter(i => i && i % 16 === 0).map(xs), y0 - 18, H + 18, A(c.text, 0.4));
  inO(() => {
    if (phIn) R(xs(o.ph - from), y0, cw + 1, H, A(c.text, 0.1));
    if (o.focus) { const [l, s] = o.focus; if (l < lanes.length && s >= from && s < from + n) box(xs(s - from) - 1, y0 + l * 34 - 2, cw + 4, 34, c.text, 2); }
  });
  return g;
}
function parts(o){
  ['Intro','Main','Var','Fill'].forEach((p, i) => {
    const x = 470 + i * 80, on = o.part === p, none = (o.noParts || []).includes(p);
    if (on) RR(x, 36, 76, 24, c.text); else if (!none) RR(x, 36, 76, 24, c.panel);
    if (o.queued === p) box(x, 36, 76, 24, c.marker, 2);
    T(x, 39, p, 'R14', on ? c.bg : none ? c.dim : c.text, 76, 'center');
  });
  T(470, 62, o.next, 'R12', c.dim, 316);
}
function mainBtns(o){ btns(o.shift ? [{ t:'Print' }, 'Undo', 'Info', 'Patterns', 'MIDI', 'Copy bar', 'Paste bar', 'Home'] : [{ t: o.playing ? 'Stop' : 'Play', icon: o.playing ? 'stop' : 'play' }, { t:'Fill', on: o.part === 'Fill' }, { t:'Var', on: o.part === 'Var' }, 'Library', 'Step', 'Voice', 'Human', 'Back']); }
function header(o){ T(14, 36, o.name, 'B17', o.empty ? c.dim : c.text, 440); T(14, 58, o.meta, 'R12', c.dim, 440); parts(o); }
function extras(o, g, y){
  T(14, y, 'EXTRA VOICES', 'R12', c.dim); T(104, y, o.exSum, 'R12', c.dim, 664);
  (o.extra || []).forEach((L, i) => laneRow(L, y + 20 + i * 26, 22, g, o.cur === 4 + i));
  if ((o.extra || []).length && o.ph != null && o.ph >= g.from && o.ph < g.from + g.n) inO(() => R(160 + Math.round((o.ph - g.from) * g.pitch), y + 20, g.cw + 1, o.extra.length * 26 - 4, A(c.text, 0.1)));
}
function mainFields(o){ fields(o.fields, 338, o.ff == null ? -1 : o.ff); }
function main(o){
  topBar({ load: o.load, pos: o.pos || '3.1.06' });
  header(o);
  const g = grid(o);
  extras(o, g, 236);
  if (!o.noFields) mainFields(o);
  footer(o.hint);
  mainBtns(o);
  return g;
}
const AMF = [{ cap:'Length', v:'1 bar', w:96 }, { cap:'Swing', v:'54%', w:96 }, { cap:'Human', v:'35', w:110, bar:0.35 }, { cap:'Fill every', v:'4 bars', w:110 }, { cap:'Var every', v:'Off', w:110, dim:true }, { cap:'Kit', v:'Breaks 1', w:120 }, { cap:'Chain', v:'Off', w:106, dim:true }];
const AMO = () => ({ name:'Amen, Brother', meta:'The Winstons · Breakbeat · 1 bar · original 136 BPM, playing at project tempo', part:'Main', noParts:['Intro'], next:'Fill in 3 bars · Var off', view:16, total:16, ph:5, lanes: core(AMEN, { 1: { off:{ 7:0.16 } } }), cur:1, focus:[1, 7], extra:[], exSum:'None used. Down past Open hat opens clap, rim, toms, conga, bell, shaker, tambourine and the alternates.', fields: AMF, hint:'Snare · step 8 · ghost. Jog press cycles hit, accent, ghost, rest. Shift + jog sets Human.', playing:true, load:{ v:0.38, n:0 } });
/* pad lights (not drawn on screen) */
const FN = [['Bar 1','Bar 2','Bar 3','Bar 4'], ['Accent','Ghost','Ratchet','Chance'], ['Mute','Solo','Clear','Copy'], ['Fill','Var','Human','Rec']];
function padCells(o){
  const out = [];
  for (let r = 0; r < 4; r++) for (let k = 0; k < 12; k++) {
    if (k < 4) { const s = r * 4 + k, st = (o.steps || [])[s] || 0; out.push({ t: String(s + 1), lv: st, k: s === o.play ? 'P' : o.empty ? 'e' : '' }); }
    else if (k < 8) { const v = r * 4 + k - 4; out.push({ t: VOICES[v], lv: v === o.voice ? 3 : (o.muted || []).includes(v) ? 0 : (o.used || []).includes(v) ? 2 : 1 }); }
    else { const t = FN[r][k - 8]; let lv = 1, kk = '';
      if (r === 0) { const b = k - 8; if (b >= o.bars) { lv = 0; kk = 'x'; } else { lv = b === o.barView ? 3 : 1; if (b === o.barPlay && b !== o.barView) kk = 'P'; } }
      if ((o.held || []).includes(t)) lv = 3; if (t === 'Rec' && o.rec) kk = 'R';
      out.push({ t, lv, k: kk }); }
  }
  return out;
}
function padsNode(o){
  const bgs = [c.cell, A(c.text, 0.2), A(c.text, 0.5), c.text];
  let h = '';
  o.caps.forEach((t, b) => { h += '<div style="position:absolute;left:' + (16 + b * 262) + 'px;top:8px;font-size:12px;color:' + c.dim + ';">' + esc(t) + '</div>'; });
  padCells(o).forEach((p, i) => {
    const r = Math.floor(i / 12), k = i % 12, x = 16 + Math.floor(k / 4) * 262 + (k % 4) * 62, y = 28 + r * 46;
    const bg = p.k === 'P' ? c.marker : p.k === 'R' ? c.rec : bgs[p.lv], fg = p.k === 'P' || p.k === 'R' || p.lv >= 2 ? c.bg : p.k === 'x' ? c.frame : p.lv === 0 ? c.dim : c.text;
    h += '<div style="position:absolute;left:' + x + 'px;top:' + y + 'px;width:58px;height:42px;box-sizing:border-box;border-radius:6px;background:' + bg + ';border:' + (p.lv === 0 && !p.k ? '1px solid ' + c.frame : p.k === 'e' ? '1px dashed ' + c.dim : 'none') + ';color:' + fg + ';font-size:12px;line-height:42px;text-align:center;white-space:nowrap;overflow:hidden;">' + esc(p.t) + '</div>';
  });
  [['Off', c.cell, 1], ['20% · ghost, available', bgs[1]], ['50% · hit, voice used', bgs[2]], ['100% · accent, chosen, held', bgs[3]], ['Playing step or bar', c.marker], ['Recording', c.rec]].forEach((l, i) => { const x = 16 + [0, 60, 230, 390, 580, 712][i]; h += '<div style="position:absolute;left:' + x + 'px;top:222px;width:14px;height:14px;border-radius:4px;background:' + l[1] + ';' + (l[2] ? 'border:1px solid ' + c.frame + ';box-sizing:border-box;' : '') + '"></div><div style="position:absolute;left:' + (x + 20) + 'px;top:221px;font-size:12px;color:' + c.dim + ';white-space:nowrap;">' + esc(l[0]) + '</div>'; });
  return { node: React.createElement('div', { style: { position:'relative', width:800, height:248, background:c.bg, fontFamily:'Archivo, Helvetica, sans-serif', borderRadius:6 }, dangerouslySetInnerHTML: { __html: h } }), count: 'Pad LEDs · 48 pads · nothing here is drawn on the screen' };
}
/* screens */
function stepPanel(o){
  inO(() => {
    RR(8, 236, 784, 156, c.panel); box(8, 236, 784, 156, c.frame);
    T(22, 244, o.title, 'B14', c.text, 500); T(500, 245, o.sub, 'R12', c.dim, 278, 'right');
    const n = o.cols.length, w = Math.floor((756 - 6 * (n - 1)) / n);
    o.cols.forEach((col, i) => {
      const x = 22 + i * (w + 6), on = i === o.focus;
      if (on) { RR(x, 266, w, 118, c.sel); R(x, 266, w, 2, c.text); }
      T(x + 10, 273, col.cap, 'R12', c.dim, w - 14);
      T(x + 10, 289, col.v, 'B17', col.dim ? c.dim : col.ch ? c.marker : c.text, w - 16);
      if (col.sub) T(x + 10, 362, col.sub, 'R12', c.dim, w - 16);
      if (col.vis) col.vis(x + 10, w - 20);
    });
  });
}
const visStrength = s => (x) => [0, 1, 2, 3].forEach(j => { const h = [2, 8, 18, 26][j]; R(x + j * 26, 354 - h, 20, h, j === s ? c.text : A(c.text, 0.25)); });
const visTiming = v => (x, w) => { R(x, 344, w, 4, c.track); const cx = x + Math.round(w / 2); R(cx, 336, 1, 20, c.dim); R(cx + Math.round(v * w / 2) - 2, 334, 4, 24, c.text); };
const visChance = n => (x) => [0, 1, 2, 3].forEach(j => j < n ? RR(x + j * 24, 330, 18, 18, c.text) : box(x + j * 24, 330, 18, 18, c.dim));
const visRatchet = (n, ramp) => (x) => { for (let j = 0; j < 4; j++) { const h = j < n ? (ramp ? 8 + j * 6 : 18) : 2; R(x + j * 18, 354 - h, 12, h, j < n ? c.text : A(c.text, 0.25)); } };
const visLen = (v, ch) => (x, w) => { R(x, 342, w, 6, c.track); R(x, 342, Math.round(w * v), 6, ch ? c.marker : c.text); };
function homeLanes(o){
  topBar({ load: o.load, pos: o.pos });
  const rec = o.tr === 'rec';
  if (rec) { Cc(14, 38, 10, c.rec); T(32, 35, 'Recording', 'R14', c.rec, 120); } else { T(12, 32, '▶', 'B17', c.text); T(32, 35, 'Playing', 'R14', c.text, 120); }
  for (let i = 0; i < 4; i++) T(174 + i * 150, 33, String(i + 1), 'R12', Math.floor(o.ph * 4) === i ? c.text : c.dim);
  cols([0, 1, 2, 3].map(i => 170 + i * 150), 34, 15, c.dim); R(170, 50, 600, 3, c.marker);
  o.tracks.forEach((L, i) => {
    const y = 56 + i * 80, sel = o.sel === i, col = c['t' + (i + 1)];
    RR(2, y, 162, 78, sel ? c.sel : c.panel); if (sel) RR(6, y + 10, 3, 58, col, 2);
    T(14, y + 9, String(i + 1), 'B17', col, 16); T(32, y + 9, L.name, 'B17', c.text, 98);
    let x = 14; if (L.src) x += tag(x, y + 36, L.src, false, c.dim) + 4; if (L.rec) Cc(x + 2, y + 40, 10, c.rec);
    R(14, y + 70, 140, 3, c.track); if (L.m) R(14, y + 70, Math.round(140 * L.m), 3, L.rec ? c.rec : c.meter);
    RR(168, y, 604, 78, c.waveBg);
    if (L.type) wave(170, y + 39, 31, HI[L.type], sel ? c.text : c.wave, L.upto);
    else T(184, y + 30, 'Empty', 'R14', c.dim);
    if (L.label) inO(() => { RR(176, y + 4, L.label.length * 7 + 12, 18, c.waveBg); T(182, y + 5, L.label, 'R12', c.text); });
  });
  R(784, 56, 6, 318, c.track); R(784, 374 - Math.round(318 * 0.6), 6, Math.round(318 * 0.6), c.meter);
  const D = o.drums;
  RR(2, 378, 770, 20, D.sel ? c.sel : c.panel); T(14, 379, 'DRUMS', 'R12', c.dim); T(62, 378, D.name, 'B14', D.mute ? c.dim : c.text, 130); T(200, 379, D.status, 'R12', D.mute ? c.dim : c.text, 470); ms(746, 379, 'M', D.mute);
  inO(() => R(170 + Math.round(o.ph * 600), 32, 1, 344, c.text));
  R(0, 400, 800, 1, c.frame); T(14, 411, o.hint, 'R14', c.text, 772);
  btns([{ t:'Rec', icon:'rec', on: rec }, { t:'Stop', icon:'stop' }, { t:'Play', icon:'play', on: true }, 'Monitor', ...[0, 1, 2, 3].map(k => ({ t:'Track ' + (k + 1), on: o.sel === k }))]);
}
const HT = (extra) => [{ name:'Chords', src:'CHORD', type:'guitar', m:0.5 }, { name:'Track 2' }, { name:'Bass', src:'BASS', type:'bass', m:0.6 }, { name:'Track 4' }].map((t, i) => ({ ...t, ...((extra || {})[i] || {}) }));
const LIB = [['Amen, Brother','The Winstons','Breakbeat','136','Straight',2], ['Apache','Incredible Bongo Band','Breakbeat','118','Straight',2], ['Aruarian Dance','Nujabes','Lo-Fi','90','Swung',1], ['Billie Jean','Michael Jackson','Funk','117','Straight',1], ['Boom bap 01','Studio pattern','Hip-Hop','90','Swung',1], ['Drill 02','Studio pattern','Drill','142','Broken',3], ['Funky Drummer','James Brown','Funk','101','Swung',3], ['Lo-fi 03','Studio pattern','Lo-Fi','82','Swung',1]];
function miniLanes(p, y, ph, cap){
  T(14, y - 18, cap, 'R12', c.dim, 772);
  ['K','S','H','O'].forEach((k, i) => { const st = P(p[k]), ly = y + i * 15, n = st.length, pitch = 608 / n, cw = Math.round(pitch) - 2;
    T(22, ly - 2, ['Kick','Snare','Closed hat','Open hat'][i], 'R12', c.dim, 120); R(160, ly, 608, 13, c.waveBg);
    st.forEach((s, j) => { if (!s) return; const h = [0, 4, 9, 13][s]; RR(160 + Math.round(j * pitch) + 1, ly + 13 - h, cw, h, s === 3 ? c.text : s === 2 ? A(c.text, 0.6) : A(c.text, 0.35), Math.min(6, Math.floor(Math.min(h, cw) / 2))); }); });
  if (ph != null) inO(() => R(160 + Math.round(ph * 19), y, 18, 58, A(c.text, 0.14)));
}
function library(genrePanel){
  topBar({ load:{ v:0.4, n:0 } });
  T(14, 36, 'Library', 'B17', c.text); T(586, 39, genrePanel ? '135 beats' : '135 beats · A to Z', 'R12', c.dim, 200, 'right');
  let x = 104; [['Genre: All', genrePanel], ['Tempo: Any'], ['Feel: Any'], ['Level: Any'], ['Search: none']].forEach(([t, on]) => { x += tag(x, 37, t, !!on, on ? c.text : c.dim) + 6; });
  LIB.forEach((r, i) => {
    const y = 66 + i * 28, sel = i === 6;
    if (sel) RR(14, y, 772, 26, c.sel);
    T(24, y + 4, r[0], sel ? 'B14' : 'R14', c.text, 210); T(244, y + 4, r[1], 'R14', c.dim, 190); T(444, y + 5, r[2], 'R12', c.text, 100);
    T(548, y + 4, r[3], 'R14', c.text, 40, 'right'); T(604, y + 5, r[4], 'R12', c.dim, 70);
    R(700, y + 11, 30, 4, c.track); R(700, y + 11, r[5] * 10, 4, c.text);
    if (sel) tag(742, y + 4, 'HEAR', true, c.meter);
  });
  miniLanes(FUNKY, 316, 5, 'Funky Drummer · hearing at 115 BPM · bar 1 of 2 · Clyde Stubblefield');
  if (genrePanel) inO(() => {
    RR(104, 60, 592, 196, c.panel); box(104, 60, 592, 196, c.frame);
    T(118, 68, 'Genre', 'B14', c.text); T(400, 69, '23 genres · jog or pads choose', 'R12', c.dim, 282, 'right');
    ['All','Breakbeat','Hip-Hop','Lo-Fi','Trap','Drum & Bass','Jungle','House','Techno','Funk','Rock','Jazz & Soul','Afrobeat','Reggae','Drill','More (8)'].forEach((g, i) => { const gx = 118 + (i % 4) * 142, gy = 94 + Math.floor(i / 4) * 38, on = g === 'Hip-Hop'; RR(gx, gy, 136, 32, on ? c.text : c.cell); T(gx, gy + 7, g, 'R14', on ? c.bg : i === 15 ? c.dim : c.text, 136, 'center'); });
  });
  R(0, 398, 800, 1, c.frame); T(14, 407, genrePanel ? 'Hip-Hop is focused. B8 applies it; the list keeps your other filters.' : 'Jog scrolls and hears the focused beat. B8 loads it into the slot that is playing.', 'R14', c.text, 772);
  btns([{ t:'Hear', on: !genrePanel }, { t:'Genre', on: genrePanel }, 'Tempo', 'Feel', 'Level', 'Search', 'Info', genrePanel ? 'Apply' : 'Load']);
}
function info(){
  topBar({ load:{ v:0.4, n:0 } });
  T(14, 36, 'Funky Drummer', 'B17', c.text); T(14, 58, 'James Brown · Funk · Advanced', 'R12', c.dim, 400);
  const L = [['Drummer', 'Clyde Stubblefield'], ['Original tempo', '101 BPM · plays at 115'], ['Swing', '54%'], ['Bars', '2 · Main, Var, Fill']];
  L.forEach(([k, v], i) => { const x = 14 + (i % 2) * 390, y = 84 + Math.floor(i / 2) * 50; T(x, y, k, 'R12', c.dim); T(x, y + 16, v, 'B17', c.text, 370); });
  RR(14, 188, 772, 52, c.panel); T(26, 194, 'TIP', 'R12', c.dim); T(26, 212, 'Keep the ghost snares soft and a touch late; the open hat on the and of 2 carries it.', 'R14', c.text, 748);
  T(14, 252, 'Tags', 'R12', c.dim); let x = 54; ['funk', 'ghost notes', '16th hats', 'sampled'].forEach(t => { x += tag(x, 251, t, false, c.dim) + 6; });
  miniLanes(FUNKY, 316, null, 'The pattern · 2 bars');
  R(0, 398, 800, 1, c.frame); T(14, 407, 'The tip and drummer come from the library. Your own patterns show Studio pattern here.', 'R14', c.text, 772);
  btns(['Hear', '', '', '', '', '', 'Back', 'Load']);
}
function voicePage(){
  topBar({ load:{ v:0.38, n:0 } });
  T(14, 36, 'Voice · Closed hat', 'B17', c.text); T(14, 58, 'Kit Breaks 1 · voice 5 of 16 · Up/Down move between fields, jog changes', 'R12', c.dim, 600);
  grid({ view:16, total:16, ph:5, y0:96, lanes:[{ name:'Closed hat', st:P('x.x.X.x.x.x.X.x.'), len:12 }], cur:0 });
  T(14, 140, 'SOUND', 'R12', c.dim);
  fields([{ cap:'Kit', v:'Breaks 1', w:120 }, { cap:'Tune', v:'−2 st', w:120, bar:-0.17, bi:true, ch:true }, { cap:'Decay', v:'62%', w:120, bar:0.62 }, { cap:'Tone', v:'48%', w:120, bar:0.48 }, { cap:'Level', v:'−3.0 dB', w:126, bar:0.8 }, { cap:'Pan', v:'L 12', w:142, bar:-0.12, bi:true }], 158, 1);
  T(14, 216, 'ROUTING AND PATTERN', 'R12', c.dim);
  fields([{ cap:'Send', v:'20%', w:120, bar:0.2 }, { cap:'Choke group', v:'1 · hats', w:120 }, { cap:'Length', v:'12 steps', w:120, ch:true }, { cap:'Speed', v:'1×', w:120 }, { cap:'Swing', v:'Pattern', w:126, dim:true }, { cap:'Level, ghosts', v:'−9 dB', w:142 }], 234, -1);
  T(14, 300, 'Choke group 1: Closed hat cuts Open hat and Open alt.', 'R14', c.text, 772);
  T(14, 322, 'Length 12 against the 16-step pattern: the hat lines up with the kick again every 3 bars.', 'R14', c.text, 772);
  footer('Tune is changed from the kit default, so it shows orange. B7 resets the focused field.');
  btns(['Prev voice', 'Next voice', { t:'Audition', on:true }, '', '', '', 'Reset', 'Done']);
}
function human(){
  topBar({ load:{ v:0.38, n:0 } });
  T(14, 36, 'Human', 'B17', c.text); T(14, 58, 'Amen, Brother · one amount drives every control on this page', 'R12', c.dim, 370);
  fieldsV([{ cap:'Human', v:'35', bar:0.35 }, { cap:'Velocity spread', v:'±12%', bar:0.24 }, { cap:'Swing', v:'54%', bar:0.25 }], 14, 84, 180, 0);
  fieldsV([{ cap:'Feel', v:'Laid back' }, { cap:'Ghost level', v:'From beat', dim:true }, { cap:'Accent level', v:'From beat', dim:true }], 200, 84, 180, -1);
  T(14, 246, 'FILLS AND VARIATION', 'R12', c.dim);
  fields([{ cap:'Fill every', v:'4 bars', w:120 }, { cap:'Fill', v:'From beat', w:120 }], 264, -1, 14);
  fields([{ cap:'Var every', v:'Off', w:120, dim:true }, { cap:'Var', v:'From beat', w:120, dim:true }], 316, -1, 14);
  T(266, 274, 'B2 on main: fill now', 'R12', c.dim, 128); T(266, 326, 'Off: B3 by hand', 'R12', c.dim, 128);
  T(400, 84, 'TIMING PER VOICE', 'R12', c.dim); T(490, 84, 'ahead', 'R12', c.dim); T(560, 84, 'grid', 'R12', c.dim, 70, 'center'); T(644, 84, 'late', 'R12', c.dim, 56, 'right');
  const V = [['Kick', 0, 2], ['Snare', 6, 3], ['Closed hat', -3, 4], ['Open hat', -2, 5], ['Clap', 4, 3], ['Others', 0, 6]], cx = 595, s = 5;
  V.forEach(([n, off, sp], i) => { const y = 106 + i * 40, sel = i === 1;
    if (sel) RR(394, y - 4, 392, 34, c.sel);
    T(404, y + 4, n, sel ? 'B14' : 'R14', c.text, 82); R(490, y + 12, 210, 2, c.track); R(cx, y + 4, 1, 18, c.dim);
    R(cx + (off - sp) * s, y + 8, sp * 2 * s, 10, A(c.text, 0.25)); R(cx + off * s - 1, y + 3, 3, 20, c.text);
    T(706, y + 5, (off > 0 ? '+' : off < 0 ? '−' : '') + Math.abs(off) + ' ms ±' + sp, 'R12', c.text, 74, 'right'); });
  T(400, 352, 'Bar: average push or drag. Band: how loose each hit is.', 'R12', c.dim, 386);
  footer('Human 35 scales these. 0 plays the grid exactly; 100 doubles every value shown.');
  btns([{ t:'Laid back', on:true }, 'Pushed', 'Tight', 'Loose', '', '', 'Reset', 'Done']);
}
const MAP = VOICES.map((v, i) => [i + 1, 36 + i, v]);
const NN = n => ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][n % 12] + (Math.floor(n / 12) - 2);
function midi(st){
  topBar({ load:{ v:0.38, n:0 }, src:'LINE' });
  T(14, 36, 'MIDI pads', 'B17', c.text); T(14, 58, 'Synido C16 on TRS MIDI · last note ' + (st === 2 ? '41 · F1 · pad 6' : '—'), 'R12', c.dim, 280);
  fieldsV([{ cap:'Input', v:'TRS MIDI' }, { cap:'Channel', v:'10' }, { cap:'Record from pads', v:'Off', dim:true }, { cap:'Quantise', v:'75%', bar:0.75 }, { cap:'Keep my timing', v:'As micro-timing' }], 14, 84, 280, -1);
  T(310, 40, 'MAP · ' + (st === 2 ? 'edited' : 'C16 default'), 'R12', st === 2 ? c.marker : c.dim, 300);
  MAP.forEach(([pad, note, v], i) => {
    const x = 310 + Math.floor(i / 8) * 240, y = 60 + (i % 8) * 34;
    let pn = pad, nt = note, ch = false, none = false;
    if (st === 2 && v === 'Snare') { pn = 6; nt = 41; ch = true; }
    if (st === 2 && v === 'Hat alt') none = true;
    const sel = v === (st === 2 ? 'Snare alt' : 'Snare');
    if (sel) RR(x, y, 236, 30, c.sel);
    T(x + 10, y + 6, v, sel ? 'B14' : 'R14', c.text, 100);
    if (st === 1 && sel) T(x + 112, y + 7, 'hit a pad', 'R12', c.marker, 116, 'right');
    else if (none) T(x + 112, y + 7, 'no pad', 'R12', c.dim, 116, 'right');
    else T(x + 112, y + 7, 'pad ' + pn + ' · ' + nt + ' ' + NN(nt), 'R12', ch ? c.marker : c.dim, 116, 'right');
  });
  if (st) { RR(310, 336, 476, 50, c.panel); if (st === 1) { Cc(324, 355, 10, c.marker); T(344, 344, 'Waiting for a pad for Snare', 'B14', c.text, 430); T(344, 362, 'Any note on channel 10. B1 stops learning.', 'R12', c.dim, 430); } else { T(324, 344, 'Pad 6 now plays Snare · it was Hat alt', 'B14', c.text, 450); T(324, 362, 'Learning the next voice: Snare alt. Hit a pad, or B1 to stop.', 'R12', c.dim, 450); } }
  footer(st === 0 ? 'Choose a voice with Up/Down or a voice pad, then B1 Learn and hit the pad.' : st === 1 ? 'The C16 pad you hit next becomes Snare.' : 'Unmapped voices still play from the device pads.');
  btns([{ t:'Learn', on: st > 0 }, 'Record', 'Quantise', 'Channel', 'C16 default', 'Save map', 'Load map', 'Done']);
}
const SLOTS = [['A', 'Amen, Brother', '1 bar'], ['B', 'Funky Drummer', '2 bars'], ['C', 'Boom bap 04', '4 bars', 1], ['D', 'My break 1', '2 bars'], ['E'], ['F'], ['G'], ['H']];
function slots(y, play, focus){ SLOTS.forEach((s, i) => { const x = 14 + i * 97; RR(x, y, 92, 64, i === play ? c.sel : c.panel); if (i === play) R(x, y, 92, 2, c.text); if (i === focus) box(x, y, 92, 64, c.text, 2); T(x + 10, y + 6, s[0], 'B17', s[1] ? c.text : c.dim); if (s[3]) R(x + 76, y + 12, 6, 6, c.marker); T(x + 3, y + 28, s[1] || 'Empty', 'R12', s[1] ? c.text : c.dim, 88); if (s[2]) T(x + 10, y + 44, s[2], 'R12', c.dim, 76); }); }
function patterns(){
  topBar({ load:{ v:0.38, n:0 } });
  T(14, 36, 'Patterns', 'B17', c.text); T(14, 58, 'IN MEMORY · 8 slots · A is playing · C has unsaved edits', 'R12', c.dim, 600);
  slots(78, 0, 2);
  T(14, 158, 'ON SD CARD · /Drums/Patterns', 'R12', c.dim);
  [['Boom bap 04', '4 bars', 'from Boom bap 01', 1], ['My break 1', '2 bars', 'from Amen, Brother'], ['Sunday hats', '1 bar', 'own'], ['Half-time 2', '2 bars', 'from Trap 01'], ['Levee slow', '1 bar', 'from When the Levee Breaks'], ['Ghost study', '1 bar', 'own']].forEach((r, i) => { const y = 178 + i * 34, sel = i === 0; if (sel) RR(14, y, 772, 30, c.sel); T(24, y + 6, r[0], sel ? 'B14' : 'R14', c.text, 220); T(260, y + 7, r[1], 'R12', c.dim, 80); T(350, y + 7, r[2], 'R12', c.dim, 300); if (r[3]) T(700, y + 7, 'newer in C', 'R12', c.marker, 76, 'right'); });
  footer('Jog chooses a slot, Down moves into the card list. B1 saves slot C over its card.');
  btns(['Save', 'Save as', 'Load', 'Copy', 'Clear', 'Chain', '', 'Done']);
}
function chain(){
  topBar({ load:{ v:0.38, n:0 } });
  T(14, 36, 'Chain', 'B17', c.text); T(14, 58, 'Plays left to right, one box per bar of its pattern · playing box 2 of 4', 'R12', c.dim, 600);
  slots(78, 0, -1);
  T(14, 162, 'CHAIN', 'R12', c.dim);
  [['A', 'Main'], ['A', 'Main'], ['B', 'Main · 2 bars', 2], ['A', 'Fill']].forEach((b, i, arr) => { const x = 14 + arr.slice(0, i).reduce((s, q) => s + (q[2] ? 180 : 88) + 6, 0), w = b[2] ? 180 : 88, play = i === 1, foc = i === 3;
    RR(x, 182, w, 72, play ? c.sel : c.panel); if (play) R(x, 182, w, 2, c.text); if (foc) box(x, 182, w, 72, c.text, 2);
    T(x + 10, 190, b[0], 'B17', c.text); T(x + 10, 214, b[1], 'R12', b[1] === 'Fill' ? c.marker : c.text, w - 16); T(x + 10, 232, b[2] ? 'bars 3–4' : 'bar ' + [1, 2, 0, 5][i], 'R12', c.dim, w - 16); });
  box(486, 182, 88, 72, c.frame); T(486, 207, '+', 'B17', c.dim, 88, 'center');
  fields([{ cap:'Chain length', v:'5 bars', w:150 }, { cap:'At the end', v:'Repeat', w:150 }, { cap:'Start with tracks', v:'On', w:150 }], 276, -1);
  T(14, 340, 'The chain is 5 bars and the Loop is 4: the drums keep their own count and stay on the beat grid.', 'R14', c.text, 772);
  footer('Box 4 is focused. Jog changes its slot, B3 its part (Main, Var, Fill, Intro).');
  btns(['Insert', 'Delete', 'Part', '', '', '', 'Clear', 'Done']);
}
function printPick(){
  topBar({ load:{ v:0.38, n:0 } });
  T(14, 36, 'Print drums to a track', 'B17', c.text); T(14, 58, 'Amen, Brother · Main, fills every 4 bars, Human 35 · recorded as audio on the normal Rec path', 'R12', c.dim, 772);
  [['Chords', 'CHORD', 'Has audio · 4 bars'], ['Track 2', '', 'Empty'], ['Bass', 'BASS', 'Has audio · 4 bars'], ['Track 4', '', 'Empty']].forEach((t, i) => { const y = 84 + i * 54, sel = i === 1;
    RR(14, y, 380, 50, sel ? c.sel : c.panel); if (sel) R(14, y, 380, 2, c.text);
    T(26, y + 7, String(i + 1), 'B17', c['t' + (i + 1)], 16); T(46, y + 7, t[0], 'B17', c.text, 180); T(46, y + 28, t[2], 'R12', c.dim, 240); if (t[1]) tag(330, y + 16, t[1], false, c.dim); });
  fieldsV([{ cap:'Bars', v:'4 · same as the Loop' }, { cap:'Mode', v:'New take · track is empty', dim:true }, { cap:'Starts', v:'Next loop start' }, { cap:'After printing', v:'Mute the drums' }], 410, 84, 376, 0);
  footer('On a track with audio, Mode offers Replace or Layer. Layer mixes the drums into the take.');
  btns(['Track 1', { t:'Track 2', on:true }, 'Track 3', 'Track 4', 'Bars', 'Mode', 'Cancel', 'Print']);
}
const DRUM = (name, status, extra) => ({ name, status, ...(extra || {}) });
/* sections */
const ctl = l => l.map(([k, v]) => ({ k, v }));
return class {
  renderVals(){
    c = PAL[this.props.theme === 'Monochrome' ? 'Monochrome' : 'Original'];
    const fr = (id, title, fn, note) => { begin(); fn(); return { id, anchor: 's' + id.replace(/\./g, '-'), title, note, ...end() }; };
    const pf = (id, title, o, note) => ({ id, anchor: 's' + id.replace(/\./g, '-'), title, note, ...padsNode(o) });
    const mono = (id, title, fn, note) => { const k = c; c = PAL.Monochrome; const f = fr(id, title, fn, note); c = k; return f; };
    const boomX = [{ name:'Clap', st:P(BOOM.C) }, { name:'Shaker', st:P(BOOM.SH) }, { name:'Tamb', st:P(BOOM.TB) }];
    const S = [];
    