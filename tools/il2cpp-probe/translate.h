// Experiment only. Accept a complete, bounded, read-only Win64 getter or reject it.
// Only a verified PE image is passed to this code. No addresses from a game build.
#pragma once
#include <capstone/capstone.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace probe {
using Bytes = std::vector<uint8_t>;
using std::string;
using std::to_string;

template <typename T> T read(const uint8_t *p) {
    T v;
    memcpy(&v, p, sizeof(v));
    return v;
}

// The experiment pins the input hash before parsing. This is not an untrusted PE reader.
struct Image {
    const uint8_t *sections;
    const Bytes &file;
    int count;
    std::map<string, uint32_t> exports;

    const uint8_t *at(uint32_t rva) const {
        for (int i = 0; i < count; ++i) {
            auto s = sections + 40 * i;
            uint32_t delta = rva - read<uint32_t>(s + 12);
            if (delta < read<uint32_t>(s + 16))
                return file.data() + read<uint32_t>(s + 20) + delta;
        }
        return nullptr;
    }
    explicit Image(const Bytes &bytes) : file(bytes) {
        auto pe = bytes.data() + read<uint32_t>(bytes.data() + 60);
        count = read<uint16_t>(pe + 6);
        sections = pe + 24 + read<uint16_t>(pe + 20);
        auto dir = at(read<uint32_t>(pe + 24 + 112));
        auto entries = at(read<uint32_t>(dir + 28));
        auto names = at(read<uint32_t>(dir + 32));
        auto ordinals = at(read<uint32_t>(dir + 36));
        for (uint32_t i = 0; i < read<uint32_t>(dir + 24); ++i) {
            string name(reinterpret_cast<const char *>(at(read<uint32_t>(names + 4 * i))));
            if (name.rfind("il2cpp_", 0) == 0)
                exports[name] = read<uint32_t>(entries + 4 * read<uint16_t>(ordinals + 2 * i));
        }
    }
};

struct Query {
    string name;
    string expression;
    unsigned width;
    bool address;
};

// One pointer argument (RCX), no stores or control transfer except the final RET.
// Normalize narrow results at the ABI boundary. No PE globals or host imports.
inline Query translate(csh cs, const Image &pe, const string &name, uint32_t start) {
    const uint8_t *code = pe.at(start);
    size_t bytes = 32;
    uint64_t ip = start;
    cs_insn *insn = cs_malloc(cs);
    Query q{};
    string value;
    unsigned width = 0;
    bool isAddress = false;
    while (cs_disasm_iter(cs, &code, &bytes, &ip, insn)) {
        const auto &x = insn->detail->x86;
        auto a = x.operands[0], b = x.operands[1];
        if (value.empty()) {
            if (x.op_count != 2 || a.type != X86_OP_REG || (a.reg != X86_REG_RAX && a.reg != X86_REG_EAX) ||
                b.type != X86_OP_MEM || b.mem.base != X86_REG_RCX || b.mem.segment != X86_REG_INVALID ||
                b.mem.index != X86_REG_INVALID || b.mem.disp < 0 || b.mem.disp + b.size > 4096)
                break;
            string addr = "(p+" + to_string(b.mem.disp) + ")";
            width = a.size;
            if (insn->id == X86_INS_LEA && width == 8) {
                value = "(U64)" + addr;
                isAddress = true;
                continue;
            }
            bool sign = insn->id == X86_INS_MOVSX || insn->id == X86_INS_MOVSXD;
            if (!sign && insn->id != X86_INS_MOV && insn->id != X86_INS_MOVZX)
                break;
            if (b.size != 1 && b.size != 2 && b.size != 4 && b.size != 8)
                break;
            value = string("(*(") + (sign ? "I" : "U") + to_string(8 * b.size) + "*)" + addr + ")";
        } else if (insn->id == X86_INS_RET && !x.op_count) {
            q = {name, value, width, isAddress};
            break;
        } else {
            if (isAddress || a.type != X86_OP_REG || (a.reg != X86_REG_EAX && a.reg != X86_REG_AL) ||
                a.size > width)
                break;
            if (a.reg == X86_REG_AL) {
                if (width != 1 && insn->id != X86_INS_AND && insn->id != X86_INS_SHR)
                    break;
                value = "((U8)" + value + ")";
            }
            width = a.size;
            if (insn->id == X86_INS_NOT) {
                value = "(~" + value + ")";
            } else if (x.op_count == 2 && b.type == X86_OP_IMM &&
                       (insn->id == X86_INS_SHR || insn->id == X86_INS_AND)) {
                if (b.imm < 0 || b.imm > 31)
                    break;
                value = "(" + value + (insn->id == X86_INS_SHR ? " >> " : " & ") + to_string(b.imm) + ")";
            } else
                break;
        }
    }
    cs_free(insn, 1);
    return q;
}

inline string source(const std::vector<Query> &queries) {
    string c = "typedef unsigned char U8; typedef signed char I8; typedef unsigned short U16;"
               "typedef short I16; typedef unsigned int U32; typedef int I32;"
               "typedef unsigned long long U64; typedef long long I64;\n";
    for (auto &q : queries)
        c += "U" + to_string(q.width * 8) + " " + q.name + "(const U8 *p){return " + q.expression + ";}\n";
    return c;
}
} // namespace probe
