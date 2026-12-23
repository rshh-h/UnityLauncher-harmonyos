// Reuse upstream's stage ordering, validation and binding rules without a CLI process.
#define main pmhlslcc_cli
#include "pmhlslcc.cpp"
#undef main

extern "C" bool oh_translate(const char *const *data, const size_t *lengths, size_t count,
                             unsigned flags, void *out, void (*emit)(void *, const char *, size_t))
{
    if (!count || count > 6) return false;
    std::vector<std::string> stages, glsl;
    for (size_t i = 0; i < count; ++i) stages.emplace_back(data[i], lengths[i]);
    std::string log;
    if (!translate(stages, flags, LANG_150, glsl, log)) {
        emit(out, log.data(), log.size());
        return false;
    }
    for (const auto &text : glsl) emit(out, text.data(), text.size());
    return true;
}
