#include "adapter_art.hpp"
#include "pack.hpp"

namespace {
constexpr std::string_view prefixes[]{"cga/", "ega/", "vga/"};

const def::PackItem* twin_of(const def::PackCatalog& catalog, const def::PackItem& item, unsigned mode) {
    if (!item.name.starts_with(prefixes[mode])) return nullptr;
    return catalog.find(std::string(prefixes[DATA_MODE_VGA]) + item.name.substr(4));
}
template<class Visit>
void each_twin(const def::PackCatalog& catalog, unsigned mode, const Visit& visit) {
    for (const auto& [id, item] : catalog.items())
        if (const auto* vga = twin_of(catalog, item, mode)) visit(item, *vga);
}

} // namespace

def::PackLayer adapter_lights(const def::PackCatalog& catalog, std::span<const def::PackLayer> layers) {
    def::PackLayer twins;
    for (const unsigned mode : {DATA_MODE_CGA, DATA_MODE_EGA})
        each_twin(catalog, mode, [&](const def::PackItem& item, const def::PackItem& vga) {
            if (const auto* lamp = def::pack_light(layers, vga.binding)) twins.lights.emplace(item.binding, *lamp);
            if (const auto* room = def::pack_room_light(layers, vga.binding)) twins.room_lights.emplace(item.binding, *room);
        });
    return twins;
}
