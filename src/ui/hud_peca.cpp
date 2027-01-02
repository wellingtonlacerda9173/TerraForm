#include "hud_interno.h"

#include "camera.h"
#include "inventory_crafting.h"

#include <cmath>
#include <cstdio>

namespace ui {

namespace {

const Elemento kElementos[] = {
    {Block::Dirt, "Terra", "terra", {214, 150, 108, 255}},
    {Block::Stone, "Pedra", "pedra", {204, 196, 186, 255}},
    {Block::Iron, "Ferro", "ferro", {170, 200, 232, 255}},
    {Block::Copper, "Cobre", "cobre", {255, 160, 100, 255}},
    {Block::Coal, "Carvão", "carvao", {188, 184, 180, 255}},
    {Block::Wood, "Madeira", "madeira", {222, 184, 132, 255}},
    {Block::Sand, "Areia", "areia", {240, 206, 140, 255}},
    {Block::Ice, "Gelo", "gelo", {176, 226, 250, 255}},
    {Block::Crystal, "Cristal", "cristal", {216, 184, 255, 255}},
    {Block::Metal, "Metal", "metal", {224, 230, 236, 255}},
    {Block::Components, "Componentes", "componentes", {150, 226, 196, 255}},
    {Block::Organic, "Orgânico", "organico", {172, 220, 130, 255}},
    {Block::RefinedAlloy, "Liga refinada", "liga", {255, 220, 140, 255}},
};

}  // namespace

const Elemento* elemento(Block b) {
    for (const Elemento& e : kElementos) {
        if (e.bloco == b) return &e;
    }
    return nullptr;
}
const char* nome_do_elemento(Block b) { return elemento(b) ? elemento(b)->nome : ""; }
Color cor_do_elemento(Block b) { return elemento(b) ? elemento(b)->cor : kOsso; }

const char* nome_do_modulo(Block b) {
    switch (b) {
        case Block::SolarPanel: return "Painel solar";
        case Block::EnergyGenerator: return "Gerador de energia";
        case Block::WaterExtractor: return "Extrator de água";
        case Block::OxygenGenerator: return "Gerador de oxigênio";
        case Block::Greenhouse: return "Estufa";
        case Block::CO2Factory: return "Fábrica de CO₂";
        case Block::Habitat: return "Habitat";
        case Block::Workshop: return "Oficina";
        case Block::TerraformerBeacon: return "Terraformador";
        default: return "Módulo";
    }
}

const char* icone_do_modulo(Block b) {
    switch (b) {
        case Block::SolarPanel: return "painel_solar";
        case Block::EnergyGenerator: return "gerador";
        case Block::WaterExtractor: return "extrator_agua";
        case Block::OxygenGenerator: return "gerador_o2";
        case Block::Greenhouse: return "estufa";
        case Block::CO2Factory: return "fabrica_co2";
        case Block::Habitat: return "habitat";
        case Block::Workshop: return "oficina";
        case Block::TerraformerBeacon: return "terraformador";
        default: return "modulo";
    }
}

std::vector<Parcela> parcelas(const CraftCost& c) {
    std::vector<Parcela> pedidas;
    for (const Parcela& p : {Parcela{Block::Stone, c.stone}, {Block::Iron, c.iron}, {Block::Coal, c.coal}, {Block::Wood, c.wood},
                             {Block::Copper, c.copper}, {Block::Ice, c.ice}, {Block::Crystal, c.crystal}, {Block::Metal, c.metal},
                             {Block::Organic, c.organic}, {Block::Components, c.components}})
        if (p.quanto > 0) pedidas.push_back(p);
    return pedidas;
}

namespace {

std::string por_extenso(const std::vector<Parcela>& lista) {
    std::string s;
    for (const Parcela& p : lista) s += (s.empty() ? "" : ", ") + std::to_string(p.quanto) + " " + elemento(p.bloco)->nome;
    return s;
}

}  // namespace

std::string texto_custo(const CraftCost& c) { return por_extenso(parcelas(c)); }

std::string texto_falta(const CraftCost& c) {
    std::vector<Parcela> faltam;
    for (const Parcela& p : parcelas(c))
        if (const int falta = p.quanto - g_inventory[(int)p.bloco]; falta > 0) faltam.push_back({p.bloco, falta});
    return por_extenso(faltam);
}

std::string milhar(float v, int casas) {
    char texto[24];
    std::snprintf(texto, sizeof(texto), "%.*f", casas, v);
    std::string s = texto;
    const size_t p = s.find('.');
    if (p != std::string::npos) s[p] = ',';
    return s;
}

Camada::Camada(float alfa, float dx, float dy) {
    opacidade(alfa);
    rlPushMatrix();
    rlTranslatef(dx, dy, 0.0f);
}

Camada::~Camada() {
    rlPopMatrix();
    opacidade(1.0f);
}

float entrada(const Transicao& t) { return t.entrando ? (1.0f - t.alfa()) * 12.0f : 0.0f; }

bool projetar(const Vec3& mundo, float& x, float& y) {
    if (!world_to_screen(mundo, g_q.largura, g_q.altura, x, y)) return false;
    x = x / escala() - g_q.margem;
    y = y / escala();
    return true;
}

bool mouse_em(float x, float y, float w, float h) {
    return g_q.mx >= x && g_q.mx <= x + w && g_q.my >= y && g_q.my <= y + h;
}

bool mouse_no_circulo(float cx, float cy, float r) {
    return (g_q.mx - cx) * (g_q.mx - cx) + (g_q.my - cy) * (g_q.my - cy) <= r * r;
}

void instrumento(float x, float y, float r, const char* ic, const Instr& o) {
    constexpr float e = 3.5f;
    if (o.larg > 0) capsula(o.lado > 0 ? x - r : x - r - o.larg, y - r, 2 * r + o.larg, 2 * r, 0.72f * o.a);
    else if (o.fundo) disco(x, y, r, kTinta, 0.72f * o.a);
    if (o.partes > 0) {
        const float p = 360.0f / o.partes;
        for (int i = 0; i < o.partes; ++i) {
            anel(x, y, r - e, r, i * p + 4, (i + 1) * p - 4, i < o.acesas ? o.cor : kOsso, (i < o.acesas ? 1.0f : 0.28f) * o.a);
        }
    } else {
        anel(x, y, r - e, r, 0, 360, kOsso, 0.26f * o.a);
        if (o.nivel > 0) anel(x, y, r - e, r, 0, 360 * std::min(1.0f, o.nivel), o.cor, o.a);
    }
    icone(ic, x, y, o.t > 0 ? o.t : std::round(r * 0.94f), o.cor, o.a * o.alfa_icone);
}

float largura_placa(const Placa& p) {
    const float primeira = medir(p.rotulo, kTxRotulo, 2) + (p.extra.empty() ? 0 : medir(p.extra, kTxRotulo) + 20);
    return std::max(primeira, medir(p.texto, kTxCorpo)) + 36;
}

void placa(float x, float y, const char* ic, const Placa& p) {
    const float cauda = largura_placa(p), lr = medir(p.rotulo, kTxRotulo, 2);
    const float d = (float)p.instr.lado, al = d > 0 ? 0.0f : 1.0f;
    if (p.centro) x = x - (60 + cauda) / 2 + 30;
    Instr i = p.instr;
    i.larg = cauda;
    instrumento(x, y, 30, ic, i);
    const float tx = x + d * 44;
    txt(p.rotulo, tx, y - 8, {kTxRotulo, kOsso2, al, 2, i.a, false});
    if (!p.extra.empty()) num(p.extra, tx + d * (lr + 20), y - 8, {kTxRotulo, kOsso, al, 0, i.a, false});
    txt(p.texto, tx, y + 18, {kTxCorpo, kOsso, al, 0, i.a, false});
}

}  // namespace ui
