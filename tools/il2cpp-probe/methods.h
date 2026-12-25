// This reader is specific to the verified metadata pair. The 24.1 layout has
// per-method indices in a single table, unlike later per-assembly layouts.
#pragma once
#include "translate.h"
#include <set>

namespace probe {
inline bool collect(const Bytes &meta, const Image &pe, csh cs, std::vector<Query> &out) {
    const auto *h = meta.data();
    if (read<uint32_t>(h) != 0xfab11baf || read<uint32_t>(h + 4) != 24 || read<uint32_t>(h + 8) != 272)
        return false;
    auto table = [&](int n) { return h + read<uint32_t>(h + 8 + n * 8); };
    auto length = [&](int n) { return read<uint32_t>(h + 12 + n * 8); };
    auto text = [&](const uint8_t *row) {
        return reinterpret_cast<const char *>(table(2) + read<uint32_t>(row));
    };
    auto methods = table(5);
    auto images = table(21);
    uint32_t indexed = 0;
    for (size_t off = 0; off < length(5); off += 52)
        if (read<int32_t>(methods + off + 20) >= 0)
            ++indexed;
    const uint8_t *image = nullptr;
    for (size_t off = 0; off < length(21); off += 40)
        if (!strcmp(text(images + off), "__mainWisp.dll"))
            image = images + off;
    if (!image)
        return false;
    const uint32_t start = read<uint32_t>(image + 8);
    const uint32_t end = start + read<uint32_t>(image + 12);
    const auto *opt = pe.file.data() + read<uint32_t>(pe.file.data() + 60) + 24;
    const uint64_t base = read<uint64_t>(opt + 24);
    const uint8_t *pointers = nullptr;
    for (int i = 0; i < pe.count; ++i) {
        auto section = pe.sections + 40 * i;
        if (memcmp(section, ".rdata\0", 7))
            continue;
        const auto *p = pe.file.data() + read<uint32_t>(section + 20);
        const auto *limit = p + read<uint32_t>(section + 16);
        for (; p + 16 <= limit; p += 8) {
            if (read<uint64_t>(p) != indexed)
                continue;
            uint64_t va = read<uint64_t>(p + 8);
            if (va < base || va - base > UINT32_MAX || pointers)
                return false;
            pointers = pe.at(va - base);
        }
    }
    if (!pointers)
        return false;
    unsigned getters = 0, accepted = 0;
    std::set<uint32_t> bodies;
    for (uint32_t t = start; t < end; ++t) {
        auto type = table(19) + 100 * t;
        uint32_t first = read<uint32_t>(type + 48);
        for (unsigned j = 0; j < read<uint16_t>(type + 76); ++j) {
            auto row = methods + 52 * (first + j);
            if (read<uint32_t>(row + 4) != t)
                return false;
            int id = read<int32_t>(row + 20);
            if (id < 0 || (read<uint16_t>(row + 44) & 16) || read<uint16_t>(row + 50) ||
                strncmp(text(row), "get_", 4))
                continue;
            if (static_cast<unsigned>(id) >= indexed)
                return false;
            ++getters;
            uint32_t rva = read<uint64_t>(pointers + id * 8) - base;
            auto q = translate(cs, pe, "m" + to_string(id), rva);
            if (q.width) {
                out.push_back(q);
                bodies.insert(rva);
                ++accepted;
            }
        }
    }
    fprintf(stderr, "METHODS table=%u candidates=%u compiled=%u distinct=%zu\n", indexed, getters, accepted,
            bodies.size());
    return accepted > 0;
}
} // namespace probe
