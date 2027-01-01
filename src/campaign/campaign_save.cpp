// Bloco CAMP do save e entrada de mundos antigos.

#include "campaign/campaign_state.h"

#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/colony.h"
#include "modules_building.h"
#include "save_format.h"
#include "world.h"

#include <algorithm>

extern int g_base_x, g_base_y;
extern float g_terraform;

namespace campaign {

// A ordem e' o formato: campo novo so' no fim, e quem le' um save mais curto fica com o padrao.
void write(SaveWriter& out) {
    const Progress& p = g_progress;
    out.put((uint8_t)p.mode);
    out.put(p.mission);
    out.put(p.step);
    out.put(p.count);
    out.put(p.wave);
    out.put(p.timer);
    out.put(p.intro);
    out.put(p.used);
    out.put(p.flags);
    out.put(p.choices);
    out.put(p.collectibles);
    out.put((uint8_t)p.killed.size());
    for (const int32_t killed : p.killed) out.put(killed);
    out.put((uint8_t)p.sites.size());
    for (const SitePos& at : p.sites) out.put(at);
    out.put(p.burst);
    out.put(p.thaw);
    out.put(p.fuse);
    out.put(p.eruption);
    out.put(p.nests);
    out.put((uint16_t)p.river.size());
    for (const RiverNode& node : p.river) out.put(node);
    out.put(g_run.object_life);
}

static void read_act_three(SaveReader& in, Progress& p) {
    in.get(p.thaw);
    in.get(p.fuse);
    in.get(p.eruption);
    in.get(p.nests);
    const int nodes = in.read<uint16_t>();
    for (int i = 0; i < nodes && in.ok(); ++i) p.river.push_back(in.read<RiverNode>());
}

std::optional<Progress> read(SaveReader& in) {
    Progress p;
    p.mode = in.read<uint8_t>() == (uint8_t)Mode::Story ? Mode::Story : Mode::Free;
    in.get(p.mission);
    in.get(p.step);
    in.get(p.count);
    in.get(p.wave);
    in.get(p.timer);
    in.get(p.intro);
    in.get(p.used);
    in.get(p.flags);
    in.get(p.choices);
    in.get(p.collectibles);
    const int types = in.read<uint8_t>();
    for (int i = 0; i < types; ++i) {
        const int32_t killed = in.read<int32_t>();
        if (i < (int)p.killed.size()) p.killed[(size_t)i] = killed;
    }
    const int sites = in.read<uint8_t>();
    for (int i = 0; i < sites; ++i) {
        const SitePos at = in.read<SitePos>();
        if (i < kSiteCount) p.sites[(size_t)i] = at;
    }
    if (in.left() >= sizeof(p.burst)) in.get(p.burst);
    if (in.left() >= sizeof(p.thaw)) read_act_three(in, p);
    if (in.left() >= sizeof(p.object_life)) in.get(p.object_life);
    if (!in.ok() || p.mission < 0 || p.mission > (int)missions().size() || p.step < 0) return std::nullopt;
    return p;
}

void restore(const Progress& saved) {
    clear_panels();
    g_progress = saved;
    g_run = {};
    g_run.saves = true;
    // Parou a' espera de uma missao que agora esta' pronta: a historia continua. Missao 0 em jogo livre e'
    // mundo que nunca teve historia, e assim fica.
    if (!story() && g_progress.mission > 0 && g_progress.mission < (int)missions().size() && mission_at(g_progress.mission).ready) {
        g_progress.mode = Mode::Story;
        g_progress.step = 0;
        g_progress.intro = 5.0f;
    }
    // Uma versao com mais locais, ou um save cortado: os que faltam saem do mundo de agora.
    if (story() && std::any_of(g_progress.sites.begin() + 1, g_progress.sites.end(), [](const SitePos& s) { return !s.valid(); })) {
        const Sites fresh = compute_sites(*g_world, g_base_x, g_base_y, &g_progress.sites);
        for (int i = 1; i < kSiteCount; ++i)
            if (!g_progress.sites[(size_t)i].valid()) g_progress.sites[(size_t)i] = fresh[(size_t)i];
    }
    if (story()) prepare_ground();
    prepare_act_three();
    prepare_act_four();
    // Pavio aceso volta ao comeco: salvar colado na carga, no fim da contagem, prenderia o save em morte certa.
    if (g_progress.fuse > 0.0f && !has(kNestsBlown)) plant_charge();
    if (const Mission* mission = current_mission()) {
        g_progress.step = std::min(g_progress.step, (int)mission->steps.size() - 1);
        step_entered(*current_step());
        g_run.object_life = saved.object_life;     // carregar nao conserta a sonda
    }
    refresh_map();
}

void adopt_old_world() {
    Progress p;
    p.flags = kBaseLit;
    const bool grown = g_terraform >= 25.0f || colony::won();   // ja' passou do que o Ato I ensina
    if (!grown) {
        p.mode = Mode::Story;
        p.mission = colony::ever_built(Block::WaterExtractor) && colony::ever_built(Block::OxygenGenerator) ? 2 : 1;
        p.intro = 5.0f;
    }
    restore(p);
}

}  // namespace campaign
