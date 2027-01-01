// TERRAFORMA - maquete executavel da interface.
// Tudo aqui usa so o que o raylib tambem faz em modo imediato: retangulo com degrade, linha, disco, anel, triangulo,
// textura com tinta e texto TTF. Coordenadas em px de referencia (1080 de altura). Escala = altura/1080 * escala da interface.
// A especificacao (../interface.md) usa os MESMOS nomes e numeros deste arquivo.
'use strict';
const COR = {
  osso: [242, 236, 221], osso2: [206, 197, 180], osso3: [160, 150, 134], tinta: [18, 12, 9],
  lume: [200, 255, 96], ambar: [255, 190, 84], sinal: [255, 104, 84],
  lia: [200, 255, 96], helena: [255, 200, 160], registro: [176, 208, 226],
};
// tamanhos de texto em px de referencia. Nada abaixo de 18; em tela, nunca abaixo de 13 px reais.
const TX = { marca: 104, titulo: 64, tela: 44, item: 30, corpo: 24, apoio: 20, rotulo: 18 };
const FONTE = 'Bahnschrift, "Segoe UI", sans-serif';
const M = 48; // margem de seguranca

const Q = new URLSearchParams(location.search);
const UI = { cv: null, g: null, S: 1, W: 1920, H: 1080, VW: 1920, VH: 1080, textos: [], semTexto: false, semFundo: false, img: {}, novos: {} };
const rgba = (c, a = 1) => `rgba(${c[0]},${c[1]},${c[2]},${a})`;
const lerp = (a, b, t) => a + (b - a) * t;
const grau = Math.PI / 180;

// ---------- primitivas (equivalencia raylib no comentario) ----------
function ret(x, y, w, h, cor, a = 1) { UI.g.fillStyle = rgba(cor, a); UI.g.fillRect(x, y, w, h); }            // DrawRectangleRec
function degH(x, y, w, h, cor, a0, a1) { const d = UI.g.createLinearGradient(x, 0, x + w, 0); for (let i = 0; i <= 12; i++) { const t = i / 12, s = t * t * (3 - 2 * t); d.addColorStop(t, rgba(cor, lerp(a0, a1, s))); } UI.g.fillStyle = d; UI.g.fillRect(x, y, w, h); } // DrawTexturePro(texDegrade)
function degV(x, y, w, h, cor, a0, a1) { const d = UI.g.createLinearGradient(0, y, 0, y + h); for (let i = 0; i <= 12; i++) { const t = i / 12, s = t * t * (3 - 2 * t); d.addColorStop(t, rgba(cor, lerp(a0, a1, s))); } UI.g.fillStyle = d; UI.g.fillRect(x, y, w, h); }
// faixa de apoio para legenda e anuncio: SEMPRE de borda a borda da tela (nunca um retangulo solto). Cheia de y0 a y1, some em f px.
// raylib: DrawRectangleRec + DrawTexturePro de uma textura 1x64 com alfa = 1 - smoothstep(0,1,t)
function faixa(y0, y1, f, a) { degV(0, y0 - f, UI.VW, f, COR.tinta, 0, a); ret(0, y0, UI.VW, Math.min(y1, UI.VH) - y0, COR.tinta, a); if (y1 < UI.VH) degV(0, y1, UI.VW, f, COR.tinta, a, 0); }
// corpo escuro de numero ou aviso que fica solto sobre o mundo. DrawRectangleRounded(rec, 1, 12, cor)
function capsula(x, y, w, h, a = .72) { const g = UI.g; g.beginPath(); g.roundRect(x, y, w, h, h / 2); g.fillStyle = rgba(COR.tinta, a); g.fill(); }
function linha(x0, y0, x1, y1, e, cor, a = 1) { const g = UI.g; g.strokeStyle = rgba(cor, a); g.lineWidth = Math.max(e, 1 / UI.S); g.lineCap = 'butt'; g.beginPath(); g.moveTo(x0, y0); g.lineTo(x1, y1); g.stroke(); } // DrawLineEx
function disco(cx, cy, r, cor, a = 1) { UI.g.fillStyle = rgba(cor, a); UI.g.beginPath(); UI.g.arc(cx, cy, r, 0, 7); UI.g.fill(); }  // DrawCircleV
function anel(cx, cy, r0, r1, a0, a1, cor, a = 1) { const g = UI.g; g.strokeStyle = rgba(cor, a); g.lineWidth = r1 - r0; g.lineCap = 'butt'; g.beginPath(); g.arc(cx, cy, (r0 + r1) / 2, (a0 - 90) * grau, (a1 - 90) * grau); g.stroke(); } // DrawRing, 0 graus = 12h, sentido horario
function tri(p, cor, a = 1) { const g = UI.g; g.fillStyle = rgba(cor, a); g.beginPath(); g.moveTo(p[0], p[1]); g.lineTo(p[2], p[3]); g.lineTo(p[4], p[5]); g.closePath(); g.fill(); }  // DrawTriangle
function losango(cx, cy, r, cor, a, e) { const g = UI.g; g.beginPath(); g.moveTo(cx, cy - r); g.lineTo(cx + r, cy); g.lineTo(cx, cy + r); g.lineTo(cx - r, cy); g.closePath(); if (e) { g.strokeStyle = rgba(cor, a); g.lineWidth = e; g.stroke(); } else { g.fillStyle = rgba(cor, a); g.fill(); } }
const cacheIc = new Map();
function icone(nome, cx, cy, t, cor, a = 1) { // DrawTexturePro(atlas, celula, destino, tinta)
  const novo = UI.novos[nome], c = ICONES[nome] || novo; if (!c) throw new Error('icone inexistente: ' + nome);
  const px = Math.max(1, Math.round(t * UI.S)), k = nome + px + cor; let o = cacheIc.get(k);
  if (!o) { o = document.createElement('canvas'); o.width = o.height = px; const q = o.getContext('2d'); q.imageSmoothingEnabled = true; q.imageSmoothingQuality = 'high'; q.drawImage(novo ? UI.img.novos : UI.img.atlas, c[0] * 64, c[1] * 64, 64, 64, 0, 0, px, px); q.globalCompositeOperation = 'source-in'; q.fillStyle = rgba(cor); q.fillRect(0, 0, px, px); cacheIc.set(k, o); }
  UI.g.globalAlpha = a; UI.g.drawImage(o, Math.round((cx - t / 2) * UI.S) / UI.S, Math.round((cy - t / 2) * UI.S) / UI.S, px / UI.S, px / UI.S); UI.g.globalAlpha = 1;
}
function icSombra(nome, cx, cy, t, cor, a = 1) { icone(nome, cx, cy + 1.5, t, COR.tinta, .7 * a); icone(nome, cx, cy, t, cor, a); }
function tam(t) { return Math.max(t, 13 / UI.S); } // piso de 13 px reais
function medir(s, t, esp = 0) { return pedacos(s, tam(t), esp)[1]; }
// y = linha de base. al: 0 esquerda, .5 centro, 1 direita.
// Contorno macio: 4 copias em tinta (alfa .42) nas diagonais a 1,6 px + 1 copia (alfa .55) 2 px abaixo. Depois a letra.
// '₂' nao existe na Bahnschrift: vira um "2" a 66% do tamanho, 0,12 em abaixo da linha.
const SOMBRA = [[-1.6, -1.6, .42], [1.6, -1.6, .42], [-1.6, 1.6, .42], [1.6, 1.6, .42], [0, 2, .55]];
function pedacos(s, t, esp) { const g = UI.g, l = []; let x = 0; for (const q of s.split(/(₂)/)) { if (!q) continue; const sub = q === '₂', k = sub ? t * .66 : t; g.font = `400 ${k}px ${FONTE}`; g.letterSpacing = esp + 'px'; const z = sub ? '2' : q, w = g.measureText(z).width; l.push([z, x, sub ? t * .12 : 0, k]); x += w; } g.letterSpacing = '0px'; return [l, x - esp]; }
function glifos(l, x, y, esp) { const g = UI.g; g.letterSpacing = esp + 'px'; for (const [z, dx, dy, k] of l) { g.font = `400 ${k}px ${FONTE}`; g.fillText(z, x + dx, y + dy); } g.letterSpacing = '0px'; }
function pinta(l, x, y, esp, cor, a, semSombra) { const g = UI.g; g.textBaseline = 'alphabetic'; g.textAlign = 'left'; if (!semSombra) for (const [dx, dy, k] of SOMBRA) { g.fillStyle = rgba(COR.tinta, k * a); glifos(l, x + dx, y + dy, esp); } if (!UI.semTexto) { g.fillStyle = rgba(cor, a); glifos(l, x, y, esp); } }
function txt(s, x, y, o = {}) {
  const t = tam(o.t || TX.apoio), cor = o.c || COR.osso, a = o.a ?? 1, esp = o.esp || 0, [l, w] = pedacos(s, t, esp), x0 = x - w * (o.al || 0);
  UI.textos.push({ s, l, esp, x: x0, y, w, cor, a, t }); pinta(l, x0, y, esp, cor, a, o.semSombra); return w;
}
// numero que muda a cada quadro: cada algarismo em celula fixa de 0,57 em, para nao tremer (o raylib nao aplica 'tnum')
function num(s, x, y, o = {}) {
  s = String(s); const t = tam(o.t || TX.apoio), g = UI.g, cor = o.c || COR.osso, a = o.a ?? 1; g.font = `400 ${t}px ${FONTE}`; const l = []; let w = 0; for (const c of s) { const r = g.measureText(c).width, k = /[0-9]/.test(c) ? t * .57 : r; l.push([c, w + (k - r) / 2, 0, t]); w += k; }
  const x0 = x - w * (o.al || 0); UI.textos.push({ s, l, esp: 0, x: x0, y, w, cor, a, t }); pinta(l, x0, y, 0, cor, a, o.semSombra); return w;
}
function quebra(s, t, larg) { const p = s.split(' '), l = []; let a = ''; for (const q of p) { const b = a ? a + ' ' + q : q; if (medir(b, t) > larg && a) { l.push(a); a = q; } else a = b; } l.push(a); return l; }

// ---------- a ideia visual: a escala graduada ----------
// tiques radiais: n marcas, a cada `maior` uma marca longa. cor(i) -> [cor, alfa]
function aro(cx, cy, r, n, maior, cor, o = {}) { const a0 = o.a0 ?? 0, a1 = o.a1 ?? 360, e = o.e || 2, c = o.c || 8, cm = o.cm || 13, fechado = a1 - a0 >= 360; for (let i = 0; i < n; i++) { const an = (a0 + (a1 - a0) * i / (fechado ? n : n - 1) - 90) * grau, g = i % maior === 0; const [k, a] = cor(i); const L = g ? cm : c, m = g ? 1.3 : 1; if (o.pula && o.pula(i)) continue; linha(cx + Math.cos(an) * (r - L / 2), cy + Math.sin(an) * (r - L / 2), cx + Math.cos(an) * (r + L / 2), cy + Math.sin(an) * (r + L / 2), e * m, k, a); } }
// regua horizontal: n intervalos (n+1 marcas), y = base das marcas, crescem para cima
function regua(x, y, w, n, maior, cor, o = {}) { const h = o.h || 8, hm = o.hm || 14, e = o.e || 2; for (let i = 0; i <= n; i++) { const g = i % maior === 0; const [k, a] = cor(i); linha(x + w * i / n, y, x + w * i / n, y - (g ? hm : h), g ? e * 1.2 : e, k, a); } }
const aceso = (v, n, on = COR.osso, aOn = .95, aOff = .26) => i => i / n < v ? [on, aOn] : [COR.osso, aOff];
const nivel = v => v <= 10 ? COR.sinal : v <= 25 ? COR.ambar : COR.osso;

// botao de controle: forma cheia com a letra vazada. O calco escuro garante a letra sobre qualquer fundo
function botao(nome, cx, cy, t = 32, o = {}) {
  const c = o.c || COR.osso, a = o.a ?? 1; if (/_(lb|rb|l1|r1)$/.test(nome)) ret(cx - t * .38, cy - t * .22, t * .76, t * .44, COR.tinta, .92 * a); else if (/_(lt|rt|l2|r2)$/.test(nome)) ret(cx - t * .36, cy - t * .08, t * .72, t * .46, COR.tinta, .92 * a); else if (/_(ls|rs)/.test(nome)) disco(cx, cy, t * .26, COR.tinta, .92 * a); else if (/_[lr]3$/.test(nome)) disco(cx, cy + t * .14, t * .28, COR.tinta, .92 * a); else if (!/_(cruz|cima|baixo|esq|dir)/.test(nome)) disco(cx, cy, t * (/_(options|create)$/.test(nome) ? .28 : .40), COR.tinta, .92 * a);
  icone(nome, cx, cy, t, c, a); return t;
}
const ap = s => UI.porBotao ? UI.porBotao(s) : s; // aparelho em uso: teclado (padrao) ou controle (?pad=, ver controle.js)
function tecla(s, cx, cy, o = {}) { // DrawRectangleRounded + DrawRectangleRoundedLinesEx. '#pad_x' desenha o botao do controle
  s = ap(s);   if (s[0] === '#') return botao(s.slice(1), cx, cy, o.tb || 34, o);
  const t = o.t || TX.apoio, w = Math.max(32, medir(s, t) + 18), h = 32, g = UI.g; g.beginPath(); g.roundRect(cx - w / 2, cy - h / 2, w, h, 6); g.fillStyle = rgba(COR.tinta, .72); g.fill(); g.strokeStyle = rgba(o.c || COR.osso, .9); g.lineWidth = 2; g.stroke(); txt(s, cx, cy + t * .36, { t, al: .5, semSombra: true, c: o.c }); return w;
}
function dica(x, y, tec, s, o = {}) { let w; tec = ap(tec); if (tec.startsWith('#')) { w = -6; for (const n of tec.split(' ')) { w += 6; if (n.startsWith('#pad')) botao(n.slice(1), x + w + 14, y, 28); else icone(n.slice(1), x + w + 14, y, 28, COR.osso); w += 28; } } else { w = Math.max(32, medir(tec, TX.apoio) + 18); tecla(tec, x + w / 2, y); } if (o.v) { w += 6; anel(x + w / 2 - 3, y, 19, 22.5, 0, 360, COR.osso, .28); anel(x + w / 2 - 3, y, 19, 22.5, 0, 360 * o.v, COR.sinal); } return w + 10 + txt(s, x + w + 10, y + 7, { t: TX.apoio, c: COR.osso2, ...o }) + 34; }

// ---------- o componente unico da HUD: disco com cauda ----------
// Disco escuro com icone e anel de nivel; a cauda (capsula) so existe quando ha texto. lado: 1 cauda a direita, -1 a esquerda.
// nivel 0..1 enche o anel no sentido horario a partir das 12h; partes/f = anel dividido em n arcos com 8 graus de vao, f acesos.
function instrumento(x, y, r, ic, o = {}) {
  const L = o.larg || 0, d = o.lado || 1, c = o.c || COR.osso, a = o.a ?? 1, e = 3.5, n = o.partes;
  if (L) capsula(d > 0 ? x - r : x - r - L, y - r, 2 * r + L, 2 * r, .72 * a); else disco(x, y, r, COR.tinta, .72 * a);
  if (n) for (let i = 0; i < n; i++) { const p = 360 / n; anel(x, y, r - e, r, i * p + 4, (i + 1) * p - 4, i < o.f ? c : COR.osso, (i < o.f ? 1 : .28) * a); }
  else { anel(x, y, r - e, r, 0, 360, COR.osso, .26 * a); if (o.nivel) anel(x, y, r - e, r, 0, 360 * o.nivel, c, a); }
  icone(ic, x, y, o.t || Math.round(r * .94), o.ci || c, a);
}
// instrumento grande (r 30) com duas linhas na cauda: rotulo 18 e texto 24. centro: x e o meio do conjunto
function placa(x, y, ic, rot, s, o = {}) {
  const lr = medir(rot, TX.rotulo, 2), w = Math.max(lr + (o.extra ? medir(o.extra, TX.rotulo) + 20 : 0), medir(s, TX.corpo)), L = w + 36, d = o.lado || 1; if (o.centro) x = x - (60 + L) / 2 + 30;
  instrumento(x, y, 30, ic, { ...o, larg: L }); const tx = x + d * 44, al = d > 0 ? 0 : 1;
  txt(rot, tx, y - 8, { t: TX.rotulo, esp: 2, al, c: COR.osso2, semSombra: true }); if (o.extra) num(o.extra, tx + d * (lr + 20), y - 8, { t: TX.rotulo, al, c: COR.osso, semSombra: true }); txt(s, tx, y + 18, { t: TX.corpo, al, semSombra: true });
}

// ---------- HUD ----------
const DIAL = { x: 160, y: 112 + M, r: 86, aro: 99, coroa: 111 }; // y medido de baixo para cima
function mostrador(e) {
  const cx = DIAL.x, cy = UI.VH - DIAL.y, g = UI.g; disco(cx, cy, DIAL.coroa, COR.tinta, .54); anel(cx, cy, DIAL.coroa - 1.4, DIAL.coroa, 0, 360, COR.osso, .20);
  // mapa local, norte sempre para cima
  g.save(); g.beginPath(); g.arc(cx, cy, DIAL.r, 0, 7); g.clip(); disco(cx, cy, DIAL.r, COR.tinta, 1); const lado = e.lado || 128, k = 2 * DIAL.r / lado;
  if (UI.img.mini) { g.globalAlpha = .92; g.drawImage(UI.img.mini, cx - DIAL.r, cy - DIAL.r, 2 * DIAL.r, 2 * DIAL.r); g.globalAlpha = 1; }
  const d = g.createRadialGradient(cx, cy, DIAL.r * .62, cx, cy, DIAL.r); d.addColorStop(0, rgba(COR.tinta, 0)); d.addColorStop(1, rgba(COR.tinta, .62)); g.fillStyle = d; g.fillRect(cx - 90, cy - 90, 180, 180);
  // campo de visao
  const y = (e.yaw || 0); g.beginPath(); g.moveTo(cx, cy); g.arc(cx, cy, 62, (y - 32 - 90) * grau, (y + 32 - 90) * grau); g.closePath(); const f = g.createRadialGradient(cx, cy, 6, cx, cy, 62); f.addColorStop(0, rgba(COR.lume, .42)); f.addColorStop(1, rgba(COR.lume, 0)); g.fillStyle = f; g.fill();
  g.restore();
  anel(cx, cy, DIAL.r, DIAL.r + 1.5, 0, 360, COR.osso, .34);
  // aro de oxigenio: 60 marcas, apagam no sentido horario a partir do fim
  const v = e.o2 ?? 100, c = nivel(v); aro(cx, cy, DIAL.aro, 60, 5, aceso(v / 100, 60, c), { e: v <= 25 ? 2.8 : 2, c: 8, cm: 13, pula: i => i === 0 });
  // pino das 12 horas: norte e inicio da escala
  tri([cx - 6.5, cy - 107, cx + 6.5, cy - 107, cx, cy - 92], COR.lume);
  for (const m of e.marcas || []) {
    const [dx, dy] = [m.dx * k, m.dy * k], r = Math.hypot(dx, dy), lim = DIAL.r - 9;
    if (r <= lim) { if (m.tipo === 'inimigo') { disco(cx + dx, cy + dy, m.elite ? 5 : 3.6, COR.tinta, .9); disco(cx + dx, cy + dy, m.elite ? 3.8 : 2.6, COR.sinal); if (m.elite) anel(cx + dx, cy + dy, 5.6, 7.2, 0, 360, COR.sinal, 1); } else { disco(cx + dx, cy + dy, 9.5, COR.tinta, .72); icone(m.ic, cx + dx, cy + dy, m.t || 15, m.c || COR.osso); } }
    else if (m.borda !== false) { const a = Math.atan2(dy, dx), R = DIAL.r - 8; const px = cx + Math.cos(a) * R, py = cy + Math.sin(a) * R; g.save(); g.translate(px, py); g.rotate(a + Math.PI / 2); tri([0, -9, 8.5, 6, -8.5, 6], COR.tinta, .85); tri([0, -6.5, 6, 4.4, -6, 4.4], m.c || COR.lume); g.restore(); }
  }
  // jogador
  g.save(); g.translate(cx, cy); g.rotate(y * grau); tri([0, -13, 9.5, 11, -9.5, 11], COR.tinta, .95); g.fillStyle = rgba(COR.lume); g.beginPath(); g.moveTo(0, -10); g.lineTo(7, 8.6); g.lineTo(0, 5); g.lineTo(-7, 8.6); g.closePath(); g.fill(); g.restore();
  if (e.o2n) { capsula(cx - 29, cy + 55, 58, 24, .80); icone(v <= 10 ? 'critico' : v <= 25 ? 'alerta' : 'oxigenio', cx - 14, cy + 67, 16, c); num(v, cx + 0, cy + 73.5, { t: TX.rotulo, c, semSombra: true }); }
}
// satelites: sinais vitais, posicao fixa ao redor do mostrador
const SAT = { vida: 58, traje: 32, agua: 6, comida: -20, jato: -46 }, SAT_R = 146;
function satelites(v) {
  const cx = DIAL.x, cy = UI.VH - DIAL.y; for (const k in v) {
    const o = typeof v[k] === 'object' ? v[k] : { v: v[k] }, a = SAT[k] * grau, x = cx + Math.cos(a) * SAT_R, y = cy - Math.sin(a) * SAT_R, c = nivel(o.v);
    const mostra = o.n || o.v <= 25; instrumento(x, y, 21.5, k, { c, nivel: o.v / 100, larg: mostra ? 22 + String(o.v).length * 11.4 : 0 });
    if (o.v <= 25) { tri([x + 13, y - 25, x + 27, y - 25, x + 20, y - 12], c); }
    if (mostra) num(o.v, x + 30, y + 7, { t: TX.apoio, c, semSombra: true });
  }
}
function rastreador(e) { // canto superior esquerdo. anel: passos (dividido), tempo restante, ou vazio
  placa(M + 30, M + 30, e.sec ? 'missao_secundaria' : 'missao_principal', e.titulo.toUpperCase(), e.obj, { c: COR.lume, extra: e.passos ? `${e.passos[0]} de ${e.passos[1]}` : e.tempo, partes: e.passos && e.passos[1], f: e.passos && e.passos[0], nivel: e.v });
}
function marcadorMundo(x, y, dist, o = {}) { // losango no ponto e distancia embaixo, em capsula
  const c = o.c || COR.lume, a = o.a ?? 1, s = (o.nome ? o.nome + '   ' : '') + dist + ' m', w = medir(s, TX.apoio) + 24; losango(x, y, 17, COR.tinta, .60 * a); losango(x, y, 13, c, a, 2.4); if (!o.sec) losango(x, y, 5.6, c, a);
  if (o.ic) icSombra(o.ic, x, y - 34, 26, COR.osso, a);
  capsula(x - w / 2, y + 24, w, 28, .72 * a); txt(s, x, y + 45, { t: TX.apoio, al: .5, a, semSombra: true });
}
// obra em andamento: placa presa ao ponto no mundo; o anel enche ate a entrega
function obra(x, y, ic, nome, seg, v) { placa(x, y, ic, 'EM OBRA', `${nome}, ${seg} s`, { centro: 1, nivel: v }); linha(x, y + 34, x, y + 62, 2, COR.osso, .8); disco(x, y + 64, 3.4, COR.osso); }
function setaBorda(x, y, ang, dist, o = {}) { // objetivo fora da tela: seta presa a margem de 72 px
  const g = UI.g, s = dist + ' m', w = medir(s, TX.apoio) + 24, cx = x + (o.lado || 0) * (w / 2 + 26), cy = y + (o.lado ? 0 : o.acima ? -40 : 40); g.save(); g.translate(x, y); g.rotate(ang * grau); disco(0, 0, 20, COR.tinta, .72); tri([0, -13, 9.5, 6.5, -9.5, 6.5], o.c || COR.lume); g.restore(); capsula(cx - w / 2, cy - 14, w, 28); txt(s, cx, cy + 7, { t: TX.apoio, al: .5, semSombra: true });
}
// botao redondo da ferramenta/arma + elemento em maos
const BOT = { x: 88, y: 88, r: 38 };
function emMaos(e) {
  const x = UI.VW - BOT.x, y = UI.VH - BOT.y;
  if (e.item) { const q = String(e.qtd).length * TX.item * .57, n = e.nome ? medir(e.nome, TX.apoio) + 14 : 0, xi = x - BOT.r - 16, w = q + n + 62; capsula(xi - w, y - 24, w + 16 + BOT.r, 48, .60); num(e.qtd, xi, y + 10, { t: TX.item, al: 1 }); if (e.nome) txt(e.nome, xi - q - 14, y + 7, { t: TX.apoio, al: 1, c: COR.osso2 }); icone(e.item, xi - q - n - 30, y, 32, ELEM[e.item] ? ELEM[e.item][1] : COR.osso); }
  disco(x, y, BOT.r, COR.tinta, e.item ? .80 : .72); anel(x, y, BOT.r - 1.2, BOT.r + 1.2, 0, 360, e.arma ? COR.lume : COR.osso, e.arma ? 1 : .8); icone(e.arma ? 'pistola' : 'minerar', x, y, 38, e.arma ? COR.lume : COR.osso);
  if (e.arma) for (let i = 0; i < 3; i++) { const a = (180 + (1 - i) * 15 - 90) * grau, R = BOT.r + 11; const px = x + Math.cos(a) * R, py = y + Math.sin(a) * R; disco(px, py, 5.4, COR.tinta, .72); if (i < (e.mk || 1)) disco(px, py, 3.4, COR.lume); else anel(px, py, 1.8, 3.4, 0, 360, COR.osso, .7); }
}
// elementos: [nome, tinta] na ordem de kElementSlots
const ELEM = {
  terra: ['Terra', [214, 150, 108]], pedra: ['Pedra', [204, 196, 186]], ferro: ['Ferro', [170, 200, 232]], cobre: ['Cobre', [255, 160, 100]], carvao: ['Carvão', [188, 184, 180]], madeira: ['Madeira', [222, 184, 132]], areia: ['Areia', [240, 206, 140]],
  gelo: ['Gelo', [176, 226, 250]], cristal: ['Cristal', [216, 184, 255]], metal: ['Metal', [224, 230, 236]], componentes: ['Componentes', [150, 226, 196]], organico: ['Orgânico', [172, 220, 130]], liga: ['Liga refinada', [255, 220, 140]]
};
function barraElementos(e) { // a cauda do botao da ferramenta se estica e mostra 6 de 13 elementos
  const ks = Object.keys(ELEM), n = 6, P = 72, xb = UI.VW - BOT.x, y = UI.VH - BOT.y, x1 = xb - 74, x0 = x1 - n * P; capsula(x0 - 46, y - 46, xb + 46 - x0 + 46, 92, .74);
  const pad = e.pad ?? !!UI.porBotao; if (pad) { botao('pad_esq', x0 - 18, y, 26); botao('pad_dir', x1 + 18, y, 26); } else { icone('seta_esq', x0 - 14, y, 22, COR.osso, e.rol > 0 ? 1 : .3); icone('seta_dir', x1 + 14, y, 22, COR.osso, e.rol < 7 ? 1 : .3); }
  for (let i = 0; i < n; i++) { const k = ks[e.rol + i], sel = k === e.sel, x = x0 + P * (i + .5), q = e.qtd[k] ?? 0, a = q ? 1 : .45; if (!pad) txt(String(i + 1), x - 28, y - 18, { t: TX.rotulo, c: sel ? COR.lume : COR.osso2, semSombra: true }); icone(k, x + 2, y - 11, sel ? 34 : 28, ELEM[k][1], a); num(q, x + 2, y + 25, { t: TX.apoio, al: .5, c: sel ? COR.lume : q ? COR.osso : COR.osso2, semSombra: true });
    if (sel) { tri([x - 5, y - 46, x + 9, y - 46, x + 2, y - 34], COR.lume); const w = medir(ELEM[k][0], TX.apoio) + 28; capsula(x + 2 - w / 2, y - 84, w, 32, .74); txt(ELEM[k][0], x + 2, y - 61, { t: TX.apoio, al: .5, semSombra: true }); } }
  for (let i = 0; i < 13; i++) { const v = i >= e.rol && i < e.rol + n, x = (x0 + x1) / 2 + (i - 6) * 9; linha(x, y + 32, x, y + 39, 2.2, COR.osso, v ? .95 : .32); }
}
function coleta(l) { let y = UI.VH - 194; for (const i of l) { const s = `+${i.n} ${i.nome}`, w = medir(s, TX.apoio), a = i.a ?? 1; capsula(UI.VW - M - w - 58, y - 16, w + 58, 32, .66 * a); txt(s, UI.VW - M - 16, y + 7, { t: TX.apoio, al: 1, a, semSombra: true }); icone(i.ic, UI.VW - M - w - 36, y, 24, ELEM[i.ic] ? ELEM[i.ic][1] : COR.osso, a); y -= 38; } }
// base: integridade no instrumento grande, reservas em satelites embaixo. dentro do complexo ou ao olhar o pulso
const taxa = t => (t > 0 ? '+' : t < 0 ? '–' : '') + Math.abs(t).toFixed(1).replace('.', ',') + '/min';
function base(b) {
  const x = UI.VW - M - 30; placa(x, M + 30, 'base', 'BASE', `Integridade ${b.integridade}%`, { lado: -1, c: nivel(b.integridade), nivel: b.integridade / 100 }); let y = M + 60 + 12 + 21.5;
  for (const k of ['energia', 'agua', 'oxigenio', 'comida']) { const [v, max, t] = b[k], c = nivel(100 * v / max), tc = t < 0 ? COR.ambar : COR.osso, s = taxa(t), w = String(v).length * 11.4, wt = medir(s, TX.apoio); instrumento(x, y, 21.5, k, { lado: -1, c, nivel: v / max, larg: w + wt + 58 }); num(v, x - 32, y + 7, { t: TX.apoio, al: 1, c, semSombra: true }); num(s, x - 32 - w - 14, y + 7, { t: TX.apoio, al: 1, c: tc, semSombra: true }); if (t) icone(t > 0 ? 'subir' : 'descer', x - 32 - w - 14 - wt - 12, y, 13, tc); y += 50; }
}
// tabela de reservas para telas de leitura (construcao): valor / maximo e saldo por minuto
function reservas(x, y, titulo, b) {
  txt(titulo, x, y, { t: TX.rotulo, esp: 2, c: COR.osso2 }); y += 34;
  for (const [ic, [v, max, t]] of [['energia', b.energia], ['agua', b.agua], ['oxigenio', b.oxigenio], ['comida', b.comida], ['escudo', b.integridade]]) { const c = nivel(100 * v / max); icone(ic, x + 12, y - 7, 24, c); num(v, x + 92, y, { t: TX.apoio, al: 1, c }); txt('/ ' + max, x + 98, y, { t: TX.rotulo, c: COR.osso2 }); if (t !== undefined) { const tc = t < 0 ? COR.ambar : COR.osso; if (t) icone(t > 0 ? 'subir' : 'descer', x + 172, y - 7, 14, tc); num(taxa(t), x + 274, y, { t: TX.apoio, al: 1, c: tc }); } y += 34; }
}
function planeta(p) { placa(UI.VW / 2, M + 30, 'terraformacao', `SOL ${p.sol}   ${p.hora}   ${p.temp}`, `${p.fase}, ${p.terra}% terraformado`, { centro: 1, c: COR.lume, nivel: p.terra / 100 }); } // centro superior, so ao olhar o pulso
function aviso(s, ic = 'alerta', cor = COR.ambar, y = 0) { const w = medir(s, TX.corpo), W = w + 78, x = UI.VW / 2 - W / 2 + 25, Y = 160 + y; instrumento(x, Y, 25, ic, { c: cor, nivel: 1, larg: W - 50, t: 28 }); txt(s, x + 35, Y + 9, { t: TX.corpo, semSombra: true }); }

// ---------- combate ----------
function mira(x, y, o = {}) { // segue o cursor do mouse
  const c = COR.osso, b = o.abre || 0; disco(x, y, 3.2, COR.tinta, .6); disco(x, y, 2, c); for (let i = 0; i < 4; i++) { const a = i * 90 * grau, r0 = 9 + b, r1 = 18 + b; linha(x + Math.cos(a) * r0, y + Math.sin(a) * r0, x + Math.cos(a) * r1, y + Math.sin(a) * r1, 4.4, COR.tinta, .5); linha(x + Math.cos(a) * r0, y + Math.sin(a) * r0, x + Math.cos(a) * r1, y + Math.sin(a) * r1, 2.2, c); }
  if (o.calor !== undefined) { const v = o.calor / 100, k = v >= 1 ? COR.sinal : v >= .75 ? COR.ambar : COR.osso; anel(x, y, 27, 38, 112, 248, COR.tinta, .38); aro(x, y, 32.5, 13, 100, i => i / 13 < v ? [k, 1] : [COR.osso, .3], { a0: 240, a1: 120, e: 3, c: 7, cm: 7 }); }
  if (o.acerto) for (let i = 0; i < 4; i++) { const a = (45 + i * 90) * grau; linha(x + Math.cos(a) * 11, y + Math.sin(a) * 11, x + Math.cos(a) * 21, y + Math.sin(a) * 21, 2.6, COR.osso); }
}
// barra de vida: so em combate, 4 s apos o ultimo dano. 1 comum, 2 pesado, 3 elite
function vidaInimigo(x, y, v, p = 1, o = {}) { const w = [0, 56, 84, 132][p], h = [0, 4, 5, 6][p], a = o.a ?? 1; if (o.nome) { const s = medir(o.nome, TX.rotulo); capsula(x - s / 2 - (o.ic ? 27 : 12), y - 31, s + (o.ic ? 41 : 24), 26, .66 * a); txt(o.nome, x + (o.ic ? 11 : 0), y - 11, { t: TX.rotulo, al: .5, a }); if (o.ic) icone(o.ic, x - s / 2 - 9, y - 18, 20, COR.osso, a); } ret(x - w / 2 - 2, y - 2, w + 4, h + 4, COR.tinta, .72 * a); ret(x - w / 2, y, w, h, COR.osso, .22 * a); ret(x - w / 2, y, w * v / 100, h, COR.sinal, a); if (o.perda) ret(x - w / 2 + w * v / 100, y, w * o.perda / 100, h, COR.osso, a); if (p > 1) for (let i = 1; i < 4; i++) ret(x - w / 2 + w * i / 4 - 1, y, 2, h, COR.tinta, .8 * a); }
function dano(ang, a = 1) { // de onde veio o golpe: cunha a 0,36*min(w,h) do centro, 52 graus de abertura
  const cx = UI.VW / 2, cy = UI.VH / 2, R = .36 * Math.min(UI.VW, UI.VH), g = UI.g, ab = 26, N = 40, d = g.createConicGradient((ang - 90 - ab) * grau, cx, cy); for (let i = 0; i <= 8; i++) { const t = i / 4 - 1; d.addColorStop(i / 8 * 2 * ab / 360, rgba(COR.sinal, a * (.95 - .75 * Math.abs(t)))); } d.addColorStop(2 * ab / 360 + 1e-4, rgba(COR.sinal, 0));
  g.fillStyle = d; g.beginPath(); for (let s of [1, -1]) for (let i = 0; i <= N; i++) { const t = (s > 0 ? i : N - i) / N * 2 - 1, e = 16 * (1 - t * t), b = (ang + t * ab - 90) * grau, r = s > 0 ? R + e : R - e * .45; g.lineTo(cx + Math.cos(b) * r, cy + Math.sin(b) * r); } g.closePath(); g.fill(); // raylib: faixa de triangulos com alfa por vertice (rlgl)
  g.save(); g.translate(cx, cy); g.rotate(ang * grau); tri([0, -R - 46, 18, -R - 24, -18, -R - 24], COR.tinta, .6 * a); tri([0, -R - 41, 13, -R - 26, -13, -R - 26], COR.osso, a); g.restore();
}
function ondas(e) { placa(UI.VW / 2, M + 30, 'inimigo', `ONDA ${e.n} DE ${e.de}`, `${e.resta} restantes`, { centro: 1, c: COR.sinal, nivel: e.v }); }
function chefe(e) { // substitui o rastreador durante a luta. regua de 90 marcas, marca longa a cada fase
  const W = 800, x = UI.VW / 2 - W / 2 + 30, y = M + 30, w = W - 60 - 14 - 26, tx = x + 44, n = 90; instrumento(x, y, 30, 'chefe', { c: COR.sinal, nivel: 1, larg: W - 60 });
  txt(e.nome.toUpperCase(), tx, y - 8, { t: TX.rotulo, esp: 2, semSombra: true }); txt(`Fase ${e.fase} de 3`, tx + w, y - 8, { t: TX.rotulo, al: 1, c: COR.osso2, semSombra: true }); regua(tx, y + 20, w, n, 30, i => i / n < e.v ? [COR.sinal, 1] : [COR.osso, .28], { h: 10, hm: 17, e: 3 });
}

// ---------- rover ----------
const ROV = { x: 176, y: 176, r: 102, coroa: 128 };
function painelRover(e) { // velocidade em 270 graus; na abertura de baixo, bateria (esquerda) e casco (direita)
  const cx = UI.VW - ROV.x, cy = UI.VH - ROV.y, R = ROV.r, vm = 60, g = UI.g; disco(cx, cy, ROV.coroa, COR.tinta, .60); anel(cx, cy, ROV.coroa - 1.4, ROV.coroa, 0, 360, COR.osso, .20);
  aro(cx, cy, R, 41, 10, i => i / 40 <= e.kmh / vm ? [COR.osso, 1] : [COR.osso, .28], { a0: 230, a1: 490, e: 2.4, c: 10, cm: 17 });
  { const a = (230 + 260 * e.kmh / vm - 90) * grau; g.save(); g.translate(cx + Math.cos(a) * (R + 16), cy + Math.sin(a) * (R + 16)); g.rotate(a + Math.PI / 2); tri([0, 8, 7, -5, -7, -5], COR.lume); g.restore(); }
  icone('farol', cx, cy - 56, 24, e.farol ? COR.lume : COR.osso, e.farol ? 1 : .40); num(e.kmh, cx, cy + 14, { t: 56, al: .5, semSombra: true }); txt('km/h', cx, cy + 40, { t: TX.rotulo, al: .5, c: COR.osso2, semSombra: true });
  for (const [ic, v, s] of [['bateria', e.bat, -1], ['escudo', e.casco, 1]]) { const c = nivel(v); aro(cx, cy, R, 11, 5, i => i / 10 <= v / 100 ? [c, 1] : [COR.osso, .28], { a0: 180 - s * 6, a1: 180 - s * 42, e: 3, c: 10, cm: 14 }); const a = (180 - s * 24 - 90) * grau; icone(ic, cx + Math.cos(a) * (R - 25), cy + Math.sin(a) * (R - 25), 22, c); }
  const fora = [['bateria', e.aut, nivel(e.bat)]]; if (e.casco <= 50 || e.cascoN) fora.push(['escudo', String(e.casco), nivel(e.casco)]); let y = UI.VH - 72; for (const [ic, s, c] of fora) { const w = medir(s, TX.apoio) + 58, x = cx - ROV.coroa - 2 - w; capsula(x, y - 17, w, 34, .72); icone(ic, x + 24, y, 22, c); txt(s, x + 42, y + 7, { t: TX.apoio, c, semSombra: true }); y -= 42; }
}

// ---------- radio, avisos de missao, interacao, escolha ----------
function radio(e) {
  const x = UI.VW / 2, l = quebra(e.fala, TX.corpo + 2, 800), y = UI.VH - 92 - (l.length - 1) * 34 - (e.sobe || 0), c = COR[e.cor] || COR.osso; faixa(y - 30, UI.VH, 130, .62);
  const nm = e.nome.toUpperCase(), w = medir(nm, TX.rotulo, 2.5), x0 = x - w / 2; const am = e.onda || [.35, .8, 1, .55, .3]; for (const s of [-1, 1]) for (let i = 0; i < 5; i++) { const h = 20 * am[i], px = x + s * (w / 2 + 20 + i * 7); linha(px, y - 38 - h / 2, px, y - 38 + h / 2, 2.6, c, 1 - i * .14); }
  txt(nm, x0, y - 32, { t: TX.rotulo, esp: 2.5, c }); l.forEach((s, i) => txt(s, x, y + 6 + i * 34, { t: TX.corpo + 2, al: .5 }));
}
function anuncio(e) { const x = UI.VW / 2, y = 300; faixa(y - 92, y + (e.premio ? 156 : 108), 130, .60); txt(e.sobre.toUpperCase(), x, y - 62, { t: TX.rotulo, esp: 6, al: .5, c: e.fim ? COR.lume : COR.osso2 }); txt(e.titulo, x, y + 8, { t: TX.titulo, al: .5 }); regua(x - 240, y + 48, 480, 60, 10, i => [COR.osso, .85 - Math.abs(i - 30) / 30 * .7], { h: 7, hm: 13 }); txt(e.obj, x, y + 92, { t: TX.corpo, al: .5, c: COR.osso2 }); if (e.premio) { let w = 0; for (const p of e.premio) w += 32 + medir(p[1], TX.apoio) + 34; let c = x - (w - 34) / 2; for (const [ic, s, k] of e.premio) { icSombra(ic, c + 12, y + 132, 26, k || COR.osso); c += 32; c += txt(s, c, y + 139, { t: TX.apoio }) + 34; } } }
function interacao(x, y, tec, s, v) { const w = medir(s, TX.apoio), d = v !== undefined ? 46 : 32; capsula(x, y - 18, d + w + 18, 36, .72); if (v !== undefined) disco(x, y, 32, COR.tinta, .72); tecla(tec, x, y); if (v !== undefined) { anel(x, y, 27, 30.5, 0, 360, COR.osso, .28); anel(x, y, 27, 30.5, 0, 360 * v, COR.lume, 1); } txt(s, x + d, y + 7, { t: TX.apoio, semSombra: true }); }
function escolha(e) {
  const x = UI.VW / 2, y = UI.VH - 244; faixa(y - 60, UI.VH, 170, .72); txt(e.pergunta, x, y - 44, { t: TX.corpo, al: .5 });
  e.op.forEach((o, i) => { const px = x + (i ? 1 : -1) * 270, s = e.sel === i; tecla(e.teclas ? e.teclas[i] : String(i + 1), px, y + 20, { c: s ? COR.lume : COR.osso, tb: 38 }); anel(px, y + 20, 29, 33, 0, 360, COR.osso, .26); if (s) anel(px, y + 20, 29, 33, 0, 360 * e.v, COR.lume, 1); txt(o[0], px, y + 86, { t: TX.item, al: .5, c: s ? COR.lume : COR.osso }); txt(o[1], px, y + 118, { t: TX.apoio, al: .5, c: COR.osso2 }); }); linha(x, y - 4, x, y + 110, 2, COR.osso, .4); txt('Segure para escolher', x, y + 170, { t: TX.apoio, al: .5, c: COR.osso2 });
}
function cinema(e) { const h = Math.round((UI.VH - UI.VW / 2.39) / 2); ret(0, 0, UI.VW, h, [0, 0, 0]); ret(0, UI.VH - h, UI.VW, h, [0, 0, 0]); if (e.fala) { const l = quebra(e.fala, TX.corpo + 4, 1000); l.forEach((s, i) => txt(s, UI.VW / 2, UI.VH - h / 2 + 10 + (i - (l.length - 1) / 2) * 34, { t: TX.corpo + 4, al: .5 })); } if (e.pular !== undefined) { const x = UI.VW - M - 24, y = UI.VH - h / 2, s = 'Segure para pular', w = medir(s, TX.apoio); const k = e.tecla || ap('Espaço'); tecla(k, x - w - (k[0] === '#' ? 40 : 66), y); txt(s, x - 16, y + 7, { t: TX.apoio, al: 1, c: COR.osso2 }); anel(x + 8, y, 10, 13, 0, 360, COR.osso, .3); anel(x + 8, y, 10, 13, 0, 360 * e.pular, COR.lume); } }

// ---------- menus ----------
// lista com escala lateral: cada item tem uma marca; a do item escolhido cresce ate o texto
function lista(x, y, itens, sel, o = {}) {
  const P = o.passo || 60; const n = (itens.length - 1) * 5; for (let i = 0; i <= n; i++) { const gr = i % 5 === 0, s = i === sel * 5; if (!s) linha(x, y + i * P / 5, x + (gr ? 20 : 10), y + i * P / 5, 2, COR.osso, gr ? .75 : .35); }
  linha(x, y + sel * P, x + 44, y + sel * P, 3.4, COR.lume); tri([x + 44, y + sel * P - 6, x + 54, y + sel * P, x + 44, y + sel * P + 6], COR.lume);
  itens.forEach((it, i) => { const s = i === sel, off = it.off, c = off ? COR.osso3 : s ? COR.osso : COR.osso2; const dx = s ? 72 : 40, di = it.ic ? 40 : 0; if (it.ic) icone(it.ic, x + dx + 14, y + i * P, 28, s ? COR.lume : c); txt(it.s, x + dx + di, y + i * P + 10, { t: s ? (o.t || TX.item) + 4 : (o.t || TX.item), c }); if (it.d) txt(it.d, x + (s ? 72 : 40), y + i * P + 36, { t: TX.rotulo, c: COR.osso2 }); });
}
function medidor(cx, cy, R, v, o = {}) { // mostrador grande: aro de 60 marcas com valor no centro
  if (!o.semCorpo) disco(cx, cy, R * 1.12, COR.tinta, .54); aro(cx, cy, R, 60, 5, aceso(v / 100, 60, o.c || COR.lume), { e: o.e || 3, c: R * .09, cm: R * .15, pula: i => i === 0 }); const k = R / 99; tri([cx - 7 * k, cy - R - R * .085, cx + 7 * k, cy - R - R * .085, cx, cy - R + R * .075], COR.lume); txt(v + '%', cx, cy + R * .13, { t: o.t || R * .46, al: .5 }); if (o.s) txt(o.s, cx, cy + R * .36, { t: TX.apoio, al: .5, c: COR.osso2 });
}
function rodape(l, x = M + 48) { let c = x; const y = UI.VH - 62; for (const [t, s, v] of l) c += dica(c, y, t, s, v ? { v, c: COR.osso } : {}); } // v = quanto falta para apagar (segurando)
function controle(x, y, w, n, maior, v, o = {}) { // regua de ajuste: 1 marca = 1 passo
  regua(x, y, w, n, maior, i => i / n <= v + 1e-6 ? [o.foco ? COR.lume : COR.osso, o.foco ? 1 : .85] : [COR.osso, .30], { h: 10, hm: 18, e: 2.2 }); const px = x + w * v; tri([px - 7, y + 14, px + 7, y + 14, px, y + 4], o.foco ? COR.lume : COR.osso);
}

// ---------- quadro ----------
function preparar(w, h, esc) { const cv = UI.cv; cv.width = w; cv.height = h; UI.W = w; UI.H = h; UI.S = h / 1080 * esc; UI.VW = w / UI.S; UI.VH = h / UI.S; UI.g = cv.getContext('2d', { willReadFrequently: true }); }
function quadro(desenha, fundo) { const g = UI.g; g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, UI.W, UI.H); UI.textos = []; if (fundo && !UI.semFundo) { const i = UI.img.fundo, k = Math.max(UI.W / i.width, UI.H / i.height); g.imageSmoothingQuality = 'high'; g.drawImage(i, (UI.W - i.width * k) / 2, (UI.H - i.height * k) / 2, i.width * k, i.height * k); } g.setTransform(UI.S, 0, 0, UI.S, 0, 0); desenha(); }
const carrega = s => new Promise((ok, er) => { const i = new Image(); i.onload = () => ok(i); i.onerror = () => er(new Error('imagem ' + s)); i.src = s; });
const lin = v => { v /= 255; return v <= .04045 ? v / 12.92 : Math.pow((v + .055) / 1.055, 2.4); }, lumi = (r, g, b) => .2126 * lin(r) + .7152 * lin(g) + .0722 * lin(b);
// mede o contraste de cada texto contra os pixels REAIS sob a letra e no anel de 1,5 px em volta dela (cenario + sombras),
// no percentil 95 de luminancia (o ponto claro que mais atrapalha), e a area coberta pela interface
function auditar(desenha, fundo) {
  UI.semTexto = true; quadro(desenha, fundo); const P = UI.g.getImageData(0, 0, UI.W, UI.H).data, T = UI.textos, S = UI.S, out = [], pr = UI.g, m = document.createElement('canvas'), mg = m.getContext('2d', { willReadFrequently: true });
  for (const t of T) { if (!t.s.trim()) continue; const ox = Math.floor((t.x - 4) * S), oy = Math.floor((t.y - t.t * .85) * S), w = Math.ceil((t.w + 8) * S), h = Math.ceil(t.t * 1.2 * S); m.width = w; m.height = h; mg.setTransform(S, 0, 0, S, -ox, -oy); mg.fillStyle = mg.strokeStyle = '#fff'; mg.lineWidth = 3 / S; mg.lineJoin = 'round'; mg.textBaseline = 'alphabetic'; mg.letterSpacing = t.esp + 'px'; for (const [z, dx, dy, k] of t.l) { mg.font = `400 ${k}px ${FONTE}`; mg.fillText(z, t.x + dx, t.y + dy); mg.strokeText(z, t.x + dx, t.y + dy); }
    const A = mg.getImageData(0, 0, w, h).data, L = []; let fora = false; for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (A[(y * w + x) * 4 + 3] > 128) { const X = x + ox, Y = y + oy; if (X < 0 || Y < 0 || X >= UI.W || Y >= UI.H) { fora = true; continue; } const i = (Y * UI.W + X) * 4; L.push([lumi(P[i], P[i + 1], P[i + 2]), P[i], P[i + 1], P[i + 2]]); }
    if (!L.length) { out.push({ s: t.s, r: 0, fora: true }); continue; } L.sort((a, b) => a[0] - b[0]); const q = L[Math.min(L.length - 1, Math.floor(L.length * .95))], c = t.cor.map((v, i) => v * t.a + q[i + 1] * (1 - t.a)), a = lumi(...c), b = q[0]; out.push({ s: t.s, r: +((Math.max(a, b) + .05) / (Math.min(a, b) + .05)).toFixed(2), px: +(t.t * S).toFixed(1), ...(fora ? { fora } : {}) }); }
  UI.semTexto = false; UI.semFundo = true; quadro(desenha, false); const A = UI.g.getImageData(0, 0, UI.W, UI.H).data; let n5 = 0, n1 = 0; for (let i = 3; i < A.length; i += 4) { if (A[i] >= 128) n5++; if (A[i] >= 26) n1++; } UI.semFundo = false; const N = UI.W * UI.H;
  return { minimo: Math.min(...out.map(o => o.r)), ruins: out.filter(o => o.r < 4.5 || o.fora), menorTexto: Math.min(...out.map(o => o.px || 99)), areaOpaca: +(100 * n5 / N).toFixed(2), areaTocada: +(100 * n1 / N).toFixed(2), textos: out.length };
}
async function carregarNovos() { // no jogo estes icones entram no mesmo icons.png; aqui viram um segundo atlas
  if (typeof ICONES_NOVOS === 'undefined') return; const ks = Object.keys(ICONES_NOVOS), cv = document.createElement('canvas'); cv.width = 768; cv.height = 64 * Math.ceil(ks.length / 12); const g = cv.getContext('2d');
  await Promise.all(ks.map(async (k, i) => { const im = await carrega('data:image/svg+xml;utf8,' + encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="64" height="64" color="#fff" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">${ICONES_NOVOS[k]}</svg>`)); UI.novos[k] = [i % 12, i / 12 | 0]; g.drawImage(im, (i % 12) * 64, (i / 12 | 0) * 64, 64, 64); })); UI.img.novos = cv;
}
async function iniciar(o) {
  document.body.style.cssText = 'margin:0;background:#120c09;overflow:hidden'; UI.cv = document.createElement('canvas'); UI.cv.style.cssText = 'display:block;width:100vw;height:auto'; document.body.appendChild(UI.cv); window.__pronto = false;
  preparar(+(Q.get('w') || 1920), +(Q.get('h') || 1080), +(Q.get('esc') || 1)); await document.fonts.ready; UI.img.atlas = await carrega('../../../assets/ui/icons.png'); await carregarNovos(); if (o.fundo) UI.img.fundo = await carrega('fundos/' + o.fundo + '.jpg'); if (o.mini) UI.img.mini = await carrega('fundos/' + o.mini + '.jpg'); if (o.mapa) UI.img.mapa = await carrega('fundos/' + o.mapa + '.jpg');
  if (o.desenho) { const t = await (await fetch('../icones/desenho_' + o.desenho + '.svg')).text(); UI.img.desenho = await carrega('data:image/svg+xml;utf8,' + encodeURIComponent(t.replace('width="640" height="420"', 'width="1280" height="840" color="rgb(242,236,221)"'))); }
  if (Q.get('auditar')) window.__auditoria = auditar(o.desenha, !!o.fundo); quadro(o.desenha, !!o.fundo); window.__pronto = true;
}
// logotipo: o O e um mostrador de 36 marcas que acende conforme a terraformacao do mundo mais recente
function marca(x, y, t, v) { const e = t * .15; let c = x; c += txt('TERRAF', c, y, { t, esp: e, semSombra: true }) + e; const R = t * .355, cx = c + R + t * .03, cy = y - t * .355; aro(cx, cy, R - t * .052, 36, 9, aceso(v / 100, 36, COR.lume, 1, .64), { e: t * .036, c: t * .105, cm: t * .105, pula: i => i === 0 }); tri([cx - t * .055, cy - R - t * .02, cx + t * .055, cy - R - t * .02, cx, cy - R + t * .13], COR.lume); c = cx + R + t * .03 + e; txt('RMA', c, y, { t, esp: e, semSombra: true }); return c; }
