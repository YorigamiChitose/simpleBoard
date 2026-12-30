#include "vboard.hpp"

#include <verilated.h>
#include "Vvboard_top.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <regex>
#include <sstream>

namespace {

bool is_power_of_two(std::size_t x) {
    return x != 0 && (x & (x - 1)) == 0;
}

std::string strip_comments(const std::string& text) {
    std::istringstream iss(text);
    std::string line, out;
    while (std::getline(iss, line)) {
        auto p = line.find("//");
        if (p != std::string::npos) line.resize(p);
        auto h = line.find('#');
        if (h != std::string::npos) line.resize(h);
        out += line;
        out += '\n';
    }
    return out;
}

char decode_seg7(unsigned pat) {
    if ((pat & 0x7Fu) == 0) return '-';
    static const struct { unsigned pat; char ch; } tbl[] = {
        {0x3F, '0'}, {0x06, '1'}, {0x5B, '2'}, {0x4F, '3'},
        {0x66, '4'}, {0x6D, '5'}, {0x7D, '6'}, {0x07, '7'},
        {0x7F, '8'}, {0x6F, '9'}, {0x77, 'A'}, {0x7C, 'b'},
        {0x39, 'C'}, {0x5E, 'd'}, {0x79, 'E'}, {0x71, 'F'},
    };
    for (auto& e : tbl) {
        if (e.pat == (pat & 0x7F)) return e.ch;
    }
    return '?';
}

} // namespace

std::uint32_t VirtualDualPortMemory::normalize_addr(std::uint32_t addr) {
    return addr & ~3u;
}

VirtualDualPortMemory::VirtualDualPortMemory(std::size_t bytes) {
    if (!is_power_of_two(bytes) || bytes < 4) {
        throw std::invalid_argument("memory size must be a power of two >= 4");
    }
    data_.assign(bytes, 0);
    mask_ = static_cast<std::uint32_t>(bytes - 1);
}

void VirtualDualPortMemory::write_byte(std::uint32_t addr, std::uint8_t data) {
    data_[addr & mask_] = data;
}

std::uint32_t VirtualDualPortMemory::read32(std::uint32_t addr) const {
    const std::uint32_t a = normalize_addr(addr) & mask_;
    const std::uint32_t a0 = a & mask_;
    const std::uint32_t a1 = (a + 1) & mask_;
    const std::uint32_t a2 = (a + 2) & mask_;
    const std::uint32_t a3 = (a + 3) & mask_;
    return static_cast<std::uint32_t>(data_[a0])
         | (static_cast<std::uint32_t>(data_[a1]) << 8)
         | (static_cast<std::uint32_t>(data_[a2]) << 16)
         | (static_cast<std::uint32_t>(data_[a3]) << 24);
}

void VirtualDualPortMemory::write32(std::uint32_t addr, std::uint32_t data, std::uint8_t byte_en) {
    const std::uint32_t a = normalize_addr(addr) & mask_;
    for (int i = 0; i < 4; ++i) {
        if (byte_en & (1u << i)) {
            data_[((a + static_cast<std::uint32_t>(i)) & mask_)] =
                static_cast<std::uint8_t>((data >> (8 * i)) & 0xFFu);
        }
    }
}

bool VirtualDualPortMemory::load_file(const std::string& path, std::uint32_t base_addr, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (err) *err = "cannot open file: " + path;
        return false;
    }
    std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::string text = strip_comments(raw);

    int radix = 16;
    std::smatch m;
    std::regex radix_re(R"(memory_initialization_radix\s*=\s*([0-9]+))", std::regex::icase);
    if (std::regex_search(text, m, radix_re)) {
        radix = std::stoi(m[1].str());
    }
    if (radix != 2 && radix != 10 && radix != 16) {
        if (err) *err = "unsupported radix in .coe: " + std::to_string(radix);
        return false;
    }

    std::string body = text;
    std::regex vec_re(R"(memory_initialization_vector\s*=)", std::regex::icase);
    if (std::regex_search(text, m, vec_re)) {
        body = text.substr(static_cast<std::size_t>(m.position() + m.length()));
        auto semi = body.find(';');
        if (semi != std::string::npos) body.resize(semi);
    }

    std::string cleaned = body;
    for (char& c : cleaned) {
        if (std::isspace(static_cast<unsigned char>(c)) ||
            c == ',' || c == ';' || c == '[' || c == ']' || c == '{' || c == '}') {
            c = ' ';
        }
    }
    std::istringstream iss(cleaned);
    std::string tok;
    std::uint32_t word_index = 0;
    bool any = false;
    try {
        while (iss >> tok) {
            if (tok.rfind("radix", 0) == 0) continue;
            if (!tok.empty() && tok[0] == '@') {
                std::string off = tok.substr(1);
                word_index = static_cast<std::uint32_t>(std::stoul(off, nullptr, 16));
                continue;
            }
            // 跳过 Verilog 仿真中可能出现的 x / z
            if (tok.find_first_of("xXzZ") != std::string::npos) continue;
            if (tok.find('=') != std::string::npos) continue;
            std::size_t pos = 0;
            const unsigned long long parsed = std::stoull(tok, &pos, radix);
            if (pos != tok.size()) {
                throw std::invalid_argument("invalid token: " + tok);
            }
            std::uint32_t v = static_cast<std::uint32_t>(parsed);
            write32(base_addr + word_index * 4u, v, 0xF);
            ++word_index;
            any = true;
        }
    } catch (const std::exception& e) {
        if (err) *err = std::string("parse error in ") + path + ": " + e.what();
        return false;
    }
    if (!any) {
        if (err) *err = "no data found in " + path;
        return false;
    }
    return true;
}

bool VirtualDualPortMemory::dump_coe(const std::string& path, std::uint32_t base_addr, std::size_t words) const {
    std::ofstream f(path);
    if (!f) return false;
    const std::size_t total = data_.size() / 4;
    if (words == 0 || words > total) words = total;
    f << "memory_initialization_radix=16;\n";
    f << "memory_initialization_vector=\n";
    for (std::size_t i = 0; i < words; ++i) {
        const std::uint32_t v = read32(base_addr + static_cast<std::uint32_t>(i * 4));
        f << std::hex << std::setw(8) << std::setfill('0') << v;
        if (i + 1 != words) f << ',';
        f << '\n';
    }
    f << ";\n";
    return true;
}

std::string BoardState::format_seg_display() const {
    std::string s;
    for (int i = 7; i >= 0; --i) s.push_back(digits[i]);
    return s;
}

void BoardState::reset_digits() {
    for (char& c : digits) c = '-';
    for (int i = 0; i < 8; ++i) {
        seg_pat[i] = 0;
        seg_dp[i] = false;
    }
}

void BoardState::update_digits_from_seg() {
    // seg[8*i +: 8] = 第 i 位：bit0..6 = A..G，bit7 = DP
    for (int i = 0; i < 8; ++i) {
        const unsigned g = static_cast<unsigned>((seg >> (8 * i)) & 0xFFu);
        seg_pat[i] = static_cast<std::uint8_t>(g & 0x7Fu);
        seg_dp[i] = (g >> 7) & 1u;
        digits[i] = decode_seg7(seg_pat[i]);
    }
}

std::string BoardState::format_status() const {
    std::ostringstream oss;
    oss << "SW  = 0x" << std::hex << std::setw(16) << std::setfill('0') << sw << "\n";
    oss << "KEY = 0x" << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<unsigned>(key) << "\n";
    oss << "LED = 0x" << std::hex << std::setw(8) << std::setfill('0') << led << "\n";
    oss << "SEG(raw64) = 0x" << std::hex << std::setw(16) << std::setfill('0')
        << seg << "\n";
    oss << "SEG(hex8)  = " << format_seg_display();
    return oss.str();
}

SimPlatform::SimPlatform(std::size_t mem_size) : mem_(mem_size) {
    ctx_ = new VerilatedContext;
    ctx_->traceEverOn(false);
    top_ = new Vvboard_top{ctx_};
    top_->clk = 0;
    top_->rst = 1;
    top_->key = state_.key;
    top_->sw = state_.sw;
    top_->mem_a_en = 0;
    top_->mem_a_we = 0;
    top_->mem_a_be = 0;
    top_->mem_a_addr = 0;
    top_->mem_a_wdata = 0;
    top_->mem_a_rdata = 0;
    top_->mem_b_en = 0;
    top_->mem_b_we = 0;
    top_->mem_b_be = 0;
    top_->mem_b_addr = 0;
    top_->mem_b_wdata = 0;
    top_->mem_b_rdata = 0;
    top_->eval();
}

SimPlatform::~SimPlatform() {
    if (top_) {
        top_->final();
        delete top_;
        top_ = nullptr;
    }
    delete ctx_;
    ctx_ = nullptr;
}

void SimPlatform::drive_inputs() {
    top_->key = state_.key;
    top_->sw = state_.sw;
    if (top_->rst) {
        // 复位期间不产生写副作用
        top_->rst = 1;
    }
}

void SimPlatform::drive_memory_reads() {
    // 组合读：地址由 DUT 在当前周期给出
    const std::uint32_t a_addr = top_->mem_a_addr;
    const std::uint32_t b_addr = top_->mem_b_addr;
    if (top_->mem_a_en) {
        top_->mem_a_rdata = mem_.read32(a_addr);
        ++stats_.reads;
    } else {
        top_->mem_a_rdata = 0u;
    }
    if (top_->mem_b_en) {
        top_->mem_b_rdata = mem_.read32(b_addr);
        ++stats_.reads;
    } else {
        top_->mem_b_rdata = 0u;
    }
}

void SimPlatform::update_board_from_top() {
    state_.led = static_cast<std::uint32_t>(top_->led);
    state_.seg = static_cast<std::uint64_t>(top_->seg);
    state_.update_digits_from_seg();
}

void SimPlatform::reset(int cycles) {
    state_.reset_digits();
    state_.led = 0;
    state_.seg = 0;
    top_->rst = 1;
    top_->clk = 0;
    top_->eval();
    for (int i = 0; i < cycles; ++i) {
        step_cycle();
    }
    top_->rst = 0;
    top_->clk = 0;
    top_->eval();
    // 让组合输出在当前输入下稳定
    drive_memory_reads();
    top_->eval();
    update_board_from_top();
    // 复位后逻辑周期从 0 开始，统计也清空
    cycle_ = 0;
    stats_ = {};
}

void SimPlatform::step_cycle() {
    drive_inputs();
    top_->clk = 0;
    top_->eval();

    // 读口：当前周期地址 -> rdata
    drive_memory_reads();
    top_->eval();

    // 在上升沿之前捕获两个端口的写请求
    struct PendingWrite {
        bool valid;
        std::uint32_t addr;
        std::uint32_t data;
        std::uint8_t be;
    };
    const PendingWrite wr_a{
        !top_->rst && top_->mem_a_en && top_->mem_a_we,
        top_->mem_a_addr,
        top_->mem_a_wdata,
        static_cast<std::uint8_t>(top_->mem_a_be & 0xF),
    };
    const PendingWrite wr_b{
        !top_->rst && top_->mem_b_en && top_->mem_b_we,
        top_->mem_b_addr,
        top_->mem_b_wdata,
        static_cast<std::uint8_t>(top_->mem_b_be & 0xF),
    };

    // 上升沿
    top_->clk = 1;
    top_->eval();

    // 写操作在上升沿提交，下一周期可见；同周期同地址冲突时 A 先提交、B 覆盖
    auto commit = [&](const PendingWrite& w) {
        if (!w.valid) return;
        mem_.write32(w.addr, w.data, w.be);
        ++stats_.writes;
        stats_.last_waddr = w.addr;
        stats_.last_wdata = w.data;
        stats_.last_wbe = w.be;
    };
    commit(wr_a);
    commit(wr_b);

    ++cycle_;
    update_board_from_top();

    if (trace_) {
        std::cout << "cyc=" << cycle_
                  << " sw=0x" << std::hex << std::setw(16) << std::setfill('0') << state_.sw
                  << " key=0x" << std::setw(2) << static_cast<unsigned>(state_.key)
                  << " led=0x" << std::setw(8) << state_.led
                  << " seg=" << state_.format_seg_display()
                  << std::dec << "\n";
    }
}

void SimPlatform::run_cycles(std::uint64_t n) {
    for (std::uint64_t i = 0; i < n; ++i) step_cycle();
}
