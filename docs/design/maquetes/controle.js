// TERRAFORMA - pecas que so existem com controle: alvo no centro da tela, roda de acoes, desenho do controle, teste dos analogicos.
// Carregar depois de icones.js, icones_novos.js e ui.js. Mesmas regras: so o que o raylib faz em modo imediato.
'use strict';

// Botao de cada acao, por tipo de controle. E a tabela do documento em forma de dado.
const PAD = {
  xbox: { sul: '#pad_a', leste: '#pad_b', oeste: '#pad_x', norte: '#pad_y', l1: '#pad_lb', r1: '#pad_rb', l2: '#pad_lt', r2: '#pad_rt', menu: '#pad_menu', view: '#pad_view' },
  play: { sul: '#pad_xis', leste: '#pad_bola', oeste: '#pad_quadrado', norte: '#pad_triangulo', l1: '#pad_l1', r1: '#pad_r1', l2: '#pad_l2', r2: '#pad_r2', menu: '#pad_options', view: '#pad_create' },
};
for (const k in PAD) Object.assign(PAD[k], { ls: '#pad_ls', lsH: '#pad_ls_h', lsV: '#pad_ls_v', rs: '#pad_rs', l3: '#pad_l3', r3: '#pad_r3', cima: '#pad_cima', baixo: '#pad_baixo', esq: '#pad_esq', dir: '#pad_dir', lados: '#pad_cruz_h', cruz: '#pad_cruz' });
const TIPO = (Q.get('tipo') || Q.get('pad')) === 'play' ? 'play' : 'xbox', B = PAD[TIPO], COM_PAD = !!Q.get('pad');
// ?pad=xbox | play nas telas que ja existiam: a mesma tela com as dicas do controle
const TROCA = { 'W S': '#pad_cruz_v', 'A D': '#pad_cruz_h', 'Enter': B.sul, 'Esc': B.leste, 'B': B.leste, 'M': B.leste, 'Q E': B.l1 + ' ' + B.r1, 'Del': B.norte, 'C': B.norte, 'V': B.norte, 'E': B.oeste, 'Espaço': B.sul, '1': '#pad_esq', '2': '#pad_dir', '#mouse_esq': B.sul, '#mouse_dir': B.oeste, 'W A S D': B.ls, 'T': '#pad_baixo', 'Q': '#pad_cima', 'R': B.l1 };
if (COM_PAD) UI.porBotao = s => TROCA[s] || s;

// ---------- texto com botao no meio: "Segure {l1} e escolha Reparar." ----------
// raylib: percorre o texto, desenha o trecho com DrawTextEx e o botao com DrawTexturePro na mesma linha de base
function partesTxt(s) { return s.split(/(\{\w+\})/).filter(Boolean).map(q => q[0] === '{' ? { b: B[q.slice(1, -1)] } : { s: q }); }
function medirB(s, t) { return partesTxt(s).reduce((w, q) => w + (q.b ? t * 1.5 : medir(q.s, t)), 0); }
function txtB(s, x, y, o = {}) { const t = o.t || TX.apoio, w = medirB(s, t); let c = x - w * (o.al || 0); for (const q of partesTxt(s)) if (q.b) { botao(q.b.slice(1), c + t * .75, y - t * .34, t * 1.34); c += t * 1.5; } else c += txt(q.s, c, y, { ...o, al: 0 }); return w; }
// linha de dicas centrada: [[botao, texto], ...]
function dicas(l, cx, y, o = {}) { const t = o.t || TX.apoio, W = l.reduce((w, [b, s]) => w + b.split(' ').length * 34 + 4 + medir(s, t) + 34, -34); let x = cx - W * (o.al ?? .5); if (o.fundo) capsula(x - 20, y - 24, W + 40, 48, o.fundo); for (const [b, s] of l) { for (const n of b.split(' ')) { botao(n.slice(1), x + 14, y, 28); x += 34; } x += 4; x += txt(s, x, y + 7, { t, c: o.c || COR.osso2, semSombra: !!o.fundo }) + 34; } return W; }
function avisoB(s, ic, cor, y = 0) { const w = medirB(s, TX.corpo), W = w + 78, x = UI.VW / 2 - W / 2 + 25, Y = 160 + y; instrumento(x, Y, 25, ic, { c: cor, nivel: 1, larg: W - 50, t: 28 }); txtB(s, x + 35, Y + 9, { t: TX.corpo, semSombra: true }); }
function dicaB(l, y) { dicas(l, UI.VW / 2, y ?? UI.VH - 180, { fundo: .72, c: COR.osso }); } // dica do comeco do jogo, no lugar de sempre

// ---------- alvo ----------
// ponto da ferramenta no centro da tela. O aro de 24 marcas so aparece minerando e se enche com o bloco
function pontoFerramenta(x, y, o = {}) { const a = o.fora ? .5 : 1; disco(x, y, 4.6, COR.tinta, .55 * a); disco(x, y, 2.6, COR.osso, a); if (o.v !== undefined) { anel(x, y, 17, 31, 0, 360, COR.tinta, .34); aro(x, y, 24, 24, 6, aceso(o.v, 24, COR.lume, 1, .34), { e: 3, c: 8, cm: 11 }); } }
// anel deitado no chao em volta da coluna alvo (24 marcas; raylib: DrawLine3D com largura por render_plane_3d, 2 cm acima do solo)
function anelChao(x, y, rx, ry, o = {}) { const n = 24, c = o.c || COR.osso, g = UI.g; for (const [k, a, e] of [[COR.tinta, .5, 6], [c, 1, 3]]) for (let i = 0; i < n; i++) { const an = (i * 360 / n) * grau, m = i % 6 === 0 ? .80 : .88, ok = o.v === undefined || i / n < o.v; linha(x + Math.sin(an) * rx * m, y - Math.cos(an) * ry * m, x + Math.sin(an) * rx, y - Math.cos(an) * ry, k === COR.tinta ? e : (i % 6 === 0 ? 4 : e), k === COR.tinta ? k : ok ? k : COR.osso, k === COR.tinta ? a : ok ? a : .5); } }
// projecao de um ponto do mundo na maquete (no jogo: GetWorldToScreen). H = altura da camera, pit = graus para baixo, f = foco em px, corte = recorte do fundo
function camera({ H, pit, f, x0 = 0, y0 = 0, z = 1 }) { const s = Math.sin(pit * grau), c = Math.cos(pit * grau); return (X, Y, Z) => { const d = -(Y - H) * s + Z * c, u = (Y - H) * c + Z * s, k = Math.max(UI.VW / 1920, UI.VH / 1080); return [UI.VW / 2 + ((960 + f * X / d - x0) * z - 960) * k, UI.VH / 2 + ((540 - f * u / d - y0) * z - 540) * k]; }; }
// anel deitado no chao em volta da coluna alvo: 24 marcas de 60 cm de raio, 2 cm acima do solo. v = progresso
function anelAlvo(P, X, Z, o = {}) { const n = 24, r = o.r || .66, y = o.y || .02, c = o.c || COR.osso; for (const calco of [1, 0]) for (let i = 0; i < n; i++) { const an = i * 360 / n * grau, m = i % 6 === 0, q = r * (m ? .74 : .86), a = P(X + Math.sin(an) * q, y, Z + Math.cos(an) * q), b = P(X + Math.sin(an) * r, y, Z + Math.cos(an) * r), v = o.v === undefined || i / n < o.v; linha(...a, ...b, (m ? 4.4 : 3.2) + (calco ? 3 : 0), calco ? COR.tinta : v ? c : COR.osso, calco ? .55 : v ? 1 : .45); } }
// bloco que vai ser colocado: 1 m, arestas em linha, base cheia fraca. c = lume (cabe) ou ambar (nao cabe)
function blocoFantasma(P, X, Z, o = {}) { const c = o.c || COR.lume, y0 = o.y || 0, h = .5, q = [[-h, -h], [h, -h], [h, h], [-h, h]], b = q.map(([a, d]) => P(X + a, y0, Z + d)), t = q.map(([a, d]) => P(X + a, y0 + 1, Z + d)), g = UI.g, face = (l, a) => { g.fillStyle = rgba(c, a); g.beginPath(); l.forEach((p, i) => i ? g.lineTo(...p) : g.moveTo(...p)); g.closePath(); g.fill(); }; face(t, .22); face([b[0], b[1], t[1], t[0]], .14); for (const [k, a, e] of [[COR.tinta, .45, 5], [c, 1, 2.4]]) for (let i = 0; i < 4; i++) { const j = (i + 1) % 4; linha(...b[i], ...b[j], e, k, a * (i === 2 ? .5 : 1)); linha(...t[i], ...t[j], e, k, a); linha(...b[i], ...t[i], e, k, a * (i > 1 ? .5 : 1)); } }
// nome do que esta na mira: so para o que se procura (minerio, gelo, cristal, item no chao), nunca para solo comum
function nomeAlvo(x, y, ic, s, o = {}) { const w = medir(s, TX.apoio); capsula(x - w / 2 - 30, y - 17, w + 48, 34, .72); icone(ic, x - w / 2 - 12, y, 24, o.c || (ELEM[ic] ? ELEM[ic][1] : COR.osso)); txt(s, x - w / 2 + 6, y + 7, { t: TX.apoio, semSombra: true }); }

// ---------- roda de acoes ----------
// 8 setores fixos. Cada acao mora sempre no mesmo lugar, a pe e no rover; o que nao da para fazer fica apagado e diz por que.
const RODA_PE = [
  { ic: 'traje', n: 'Reparar o traje', d: 'De 78% para 100%', custo: [['metal', 5], ['componentes', 3]] },
  { ic: 'refinar', n: 'Refinar liga', nao: 'Mire numa Oficina.' },
  { ic: 'componentes', n: 'Fabricar componentes', nao: 'Mire numa Oficina.' },
  { ic: 'aprimorar', n: 'Aprimorar módulo', nao: 'Mire num módulo da base.' },
  { ic: 'pistola', n: 'Aprimorar a pistola', nao: 'Chegue perto de uma Oficina.' },
  { ic: 'bussola', n: 'Alcance do mapa local', d: 'Agora 128 m', d2: 'Troca para 256 m' },
  { ic: 'voltar_base', n: 'Voltar à base', d: 'A base está a 640 m' },
  { ic: 'rover', n: 'Chamar o rover', nao: 'Vá até a vaga do rover, na base.' },
];
const RODA_ROVER = [
  { ic: 'escudo', n: 'Reparar o casco', d: 'De 63% para 88%', custo: [['metal', 5], ['componentes', 3]] },
  ...RODA_PE.slice(1, 5).map(a => ({ ...a, nao: 'Saia do rover primeiro.' })),
  RODA_PE[5],
  { ic: 'voltar_base', n: 'Voltar à base', d: 'Você e o rover, a 640 m' },
  { ic: 'rover', n: 'Desvirar o rover', d: 'Põe de pé no lugar firme mais perto' },
];
function roda(itens, sel, o = {}) {
  const cx = o.cx ?? UI.VW / 2, cy = o.cy ?? UI.VH / 2 - 20, g = UI.g, R = 292;
  { const d = g.createRadialGradient(cx, cy, R * .9, cx, cy, R * 2.1); d.addColorStop(0, rgba(COR.tinta, .42)); d.addColorStop(1, rgba(COR.tinta, 0)); g.fillStyle = d; g.fillRect(cx - R * 2.1, cy - R * 2.1, R * 4.2, R * 4.2); }
  disco(cx, cy, R + 12, COR.tinta, .70); anel(cx, cy, R + 10.6, R + 12, 0, 360, COR.osso, .20);
  const s = itens[sel], cor = s ? (s.nao ? COR.ambar : COR.lume) : COR.osso; // 72 marcas, 9 por setor; a marca longa separa os setores
  aro(cx, cy, R, 72, 9, i => sel >= 0 && Math.floor(i / 9) === sel ? [cor, 1] : [COR.osso, .34], { a0: -22.5, a1: 337.5, e: 2.4, c: 9, cm: 17 });
  itens.forEach((it, i) => {
    const an = (i * 45 - 90) * grau, px = cx + Math.cos(an) * 206, py = cy + Math.sin(an) * 206, e = i === sel, nao = !!it.nao, k = e ? cor : COR.osso;
    disco(px, py, 38, COR.tinta, e ? .92 : .55); anel(px, py, e ? 34.5 : 36, 38, 0, 360, k, e ? 1 : nao ? .26 : .80); icone(it.ic, px, py, e ? 40 : 34, nao && !e ? COR.osso3 : k, nao && !e ? .85 : 1);
    if (o.nomes === false) return; const lx = cx + Math.cos(an) * (R + 34), ly = cy + Math.sin(an) * (R + 34), w = medir(it.n, TX.apoio), al = Math.abs(Math.cos(an)) < .1 ? .5 : Math.cos(an) > 0 ? 0 : 1, x0 = lx - w * al - (al === .5 ? 0 : al ? -2 : 2), yy = ly + (al === .5 ? Math.sign(Math.sin(an)) * 6 : 0);
    capsula(x0 - 16, yy - 17, w + 32, 34, e ? .88 : .80); txt(it.n, x0, yy + 7, { t: TX.apoio, c: e ? cor : nao ? COR.osso3 : COR.osso, semSombra: true });
  });
  if (!s) { txt('Ações', cx, cy - 8, { t: TX.item, al: .5, semSombra: true }); txt('Incline o analógico', cx, cy + 24, { t: TX.apoio, al: .5, c: COR.osso2, semSombra: true }); return; }
  { const an = (sel * 45 - 90) * grau; g.save(); g.translate(cx + Math.cos(an) * 148, cy + Math.sin(an) * 148); g.rotate(an + Math.PI / 2); tri([0, -9, 8, 5, -8, 5], cor); g.restore(); }
  const l = quebra(s.n, TX.item, 220), ds = s.nao ? [[s.nao, COR.ambar]] : [[s.d, COR.osso], ...(s.d2 ? [[s.d2, COR.osso2]] : [])], li = []; for (const [q, c] of ds) for (const z of quebra(q, TX.apoio, 226)) li.push([z, c]);
  let y = cy - (l.length * 34 + 6 + li.length * 26 + (s.custo && !s.nao ? 38 : 0)) / 2 + 26; for (const q of l) { txt(q, cx, y, { t: TX.item, al: .5, semSombra: true }); y += 34; } y += 2; for (const [q, c] of li) { txt(q, cx, y, { t: TX.apoio, al: .5, c, semSombra: true }); y += 26; }
  if (s.custo && !s.nao) { let w = -18; for (const [, n] of s.custo) w += 30 + medir(String(n), TX.corpo) + 18; let c = cx - w / 2; y += 8; for (const [ic, n] of s.custo) { icone(ic, c + 13, y - 8, 26, ELEM[ic][1]); c += 30; c += txt(String(n), c, y, { t: TX.corpo, semSombra: true }) + 18; } }
}

// ---------- desenho do controle ----------
// O corpo e uma imagem de linhas (icones/desenho_*.svg), tingida em osso; os botoes sao os mesmos glifos das dicas, por cima.
// Pontos em unidades do desenho, 640 x 420.
const DESENHO = {
  xbox: { sul: [464, 184], leste: [500, 148], oeste: [428, 148], norte: [464, 112], ls: [176, 148], rs: [392, 236], cruz: [248, 236], view: [286, 148], menu: [354, 148], l1: [150, 74], r1: [490, 74], l2: [158, 26], r2: [482, 26] },
  play: { sul: [484, 186], leste: [520, 150], oeste: [448, 150], norte: [484, 114], ls: [232, 238], rs: [408, 238], cruz: [156, 150], view: [227, 94], menu: [413, 94], l1: [150, 60], r1: [490, 60], l2: [146, 22], r2: [494, 22] },
};
const TB = { sul: 38, leste: 38, oeste: 38, norte: 38, ls: 66, rs: 66, cruz: 84, view: 26, menu: 26, l1: 0, r1: 0, l2: 0, r2: 0 };
function desenhoControle(x, y, k, foco = []) {
  UI.g.drawImage(UI.img.desenho, x, y, 640 * k, 420 * k); const D = DESENHO[TIPO];
  for (const n in D) { const [a, b] = D[n], c = foco.includes(n) ? COR.lume : COR.osso, t = TB[n] * k; if (!t) continue; botao((B[n] || '#pad_cruz').slice(1), x + a * k, y + b * k, t, { c }); }
}
// legenda em grupos: cada grupo tem um colchete fino e uma linha ate a peca no desenho
function legenda(x, y, k, esquerda, direita, topo) {
  const D = DESENHO[TIPO], P = 48, V = 22;
  for (const [lado, gr] of [[-1, esquerda], [1, direita]]) {
    const H = gr.reduce((h, q) => h + q.l.length * P, 0) + (gr.length - 1) * V, gx = lado < 0 ? x - 44 : x + 640 * k + 44; let yy = y + 210 * k - H / 2 + P / 2; gr.sort((q, z) => D[q.p][1] - D[z.p][1]); // de cima para baixo, como no controle: as linhas nunca se cruzam
    for (const q of gr) { const y0 = yy, y1 = yy + (q.l.length - 1) * P, ym = (y0 + y1) / 2, kx = gx - lado * 30;
      for (const [b, s, ap] of q.l) { botao(B[b].slice(1), gx, yy, 34, ap ? { c: COR.osso3 } : {}); txt(s, gx + lado * 32, yy + 8, { t: TX.corpo - 2, al: lado < 0 ? 1 : 0, c: ap ? COR.osso3 : COR.osso }); yy += P; }
      if (q.l.length > 1) linha(kx, y0 - 14, kx, y1 + 14, 2, COR.osso, .45); const [a, b] = D[q.p], px = x + a * k + lado * (q.r ?? 0) * k, py = y + b * k; linha(kx, ym, kx - lado * 16, ym, 1.8, COR.osso, .45); linha(kx - lado * 16, ym, px, py, 1.8, COR.osso, .45); disco(px, py, 3.4, COR.osso); yy += V; }
  }
  for (const [n, s, lado] of topo) { const [a, b] = D[n], px = x + a * k, py = y + b * k, ty = y - 26, tx = x + (320 + lado * 62) * k, w = medir(s, TX.corpo - 2); botao(B[n].slice(1), tx, ty, 34); txt(s, tx + lado * 28, ty + 8, { t: TX.corpo - 2, al: lado < 0 ? 1 : 0 }); linha(tx, ty + 21, tx, ty + 34, 1.8, COR.osso, .45); linha(tx, ty + 34, px, py - 14 * k, 1.8, COR.osso, .45); }
}

// ---------- teste dos analogicos (aba Controle) ----------
function analogico(cx, cy, R, zona, px, py, s) { const m = Math.hypot(px, py), vivo = m > zona; disco(cx, cy, R * 1.14, COR.tinta, .60); anel(cx, cy, R * 1.14 - 1.4, R * 1.14, 0, 360, COR.osso, .20); aro(cx, cy, R, 40, 10, i => { const v = vivo && Math.abs(((i * 9 - (Math.atan2(px, -py) / grau) + 540) % 360) - 180) < 14; return v ? [COR.lume, 1] : [COR.osso, .5]; }, { e: 2.2, c: 8, cm: 14 }); disco(cx, cy, R * zona, COR.osso, .16); anel(cx, cy, R * zona - 1, R * zona + 1, 0, 360, COR.osso, .75); linha(cx, cy, cx + px * R * .9, cy + py * R * .9, 2, vivo ? COR.lume : COR.osso, .7); disco(cx + px * R * .9, cy + py * R * .9, 9, COR.tinta, .8); disco(cx + px * R * .9, cy + py * R * .9, 6.5, vivo ? COR.lume : COR.osso); txt(s, cx, cy + R * 1.14 + 32, { t: TX.apoio, al: .5, c: COR.osso2 }); }

// ---------- abas de Configuracoes, agora seis ----------
const ABAS_CFG = [['jogo', 'engrenagem', 'Jogo'], ['video', 'video', 'Vídeo'], ['audio', 'audio', 'Áudio'], ['controle', 'jogo', 'Controle'], ['botoes', 'botoes', 'Botões'], ['teclado', 'controles', 'Teclado']];
function abas(sel) { let x = 96; const y = 198; for (const [k, ic, s] of ABAS_CFG) { const e = k === sel, w = 40 + medir(s, TX.corpo); icone(ic, x + 14, y, 28, e ? COR.lume : COR.osso2); txt(s, x + 40, y + 9, { t: TX.corpo, c: e ? COR.osso : COR.osso2 }); if (e) regua(x, y + 38, w, 12, 12, () => [COR.lume, 1], { h: 6, hm: 6, e: 2.4 }); else linha(x, y + 37, x + w, y + 37, 2, COR.osso, .25); x += w + 44; } }
