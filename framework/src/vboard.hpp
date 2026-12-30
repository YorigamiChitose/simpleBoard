#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Vvboard_top;
class VerilatedContext;

// 简单虚拟双端口存储器后端：
// - 小端 32 位字
// - 64 KiB 默认容量（可通过 --mem-size 修改，要求 2 的幂）
// - 两个端口均可读可写：读为组合读，写为时钟上升沿提交
class VirtualDualPortMemory {
public:
    explicit VirtualDualPortMemory(std::size_t bytes = 64 * 1024);

    std::size_t size() const { return data_.size(); }
    std::uint32_t read32(std::uint32_t addr) const;
    void write32(std::uint32_t addr, std::uint32_t data, std::uint8_t byte_en = 0xF);
    void write_byte(std::uint32_t addr, std::uint8_t data);

    // 支持 Vivado .coe（radix 16/10/2）以及普通十六进制/十进制字列表
    bool load_file(const std::string& path, std::uint32_t base_addr = 0, std::string* err = nullptr);
    bool dump_coe(const std::string& path, std::uint32_t base_addr = 0, std::size_t words = 0) const;

private:
    std::vector<std::uint8_t> data_;
    std::uint32_t mask_;
    static std::uint32_t normalize_addr(std::uint32_t addr);
};

struct BoardState {
    std::uint64_t sw = 0;
    std::uint8_t  key = 0xFF;
    std::uint32_t led = 0;
    std::uint64_t seg = 0; // 8 位 × 8 bit：每位 A..G + DP

    // 8 个十六进制位：digits[0] = 最低位，digits[7] = 最高位
    char digits[8] = {'-', '-', '-', '-', '-', '-', '-', '-'};
    // 8 个位的原始段码（bit0..6 = A..G，bit7 = DP，直接来自 seg[63:0]）
    std::uint8_t seg_pat[8] = {};
    bool seg_dp[8] = {};

    std::string format_status() const;
    std::string format_seg_display() const;
    void reset_digits();
    void update_digits_from_seg();
};

class SimPlatform {
public:
    explicit SimPlatform(std::size_t mem_size = 64 * 1024);
    ~SimPlatform();

    void reset(int cycles = 5);
    void step_cycle();
    void run_cycles(std::uint64_t n);

    void set_sw(std::uint64_t v) { state_.sw = v; }
    void set_key(std::uint8_t v) { state_.key = v; }
    void set_trace(bool on) { trace_ = on; }
    bool trace() const { return trace_; }
    std::uint64_t cycle() const { return cycle_; }

    struct MemStats {
        std::uint64_t reads = 0;
        std::uint64_t writes = 0;
        std::uint32_t last_waddr = 0;
        std::uint32_t last_wdata = 0;
        std::uint8_t last_wbe = 0;
    };
    const MemStats& mem_stats() const { return stats_; }

    VirtualDualPortMemory& memory() { return mem_; }
    const VirtualDualPortMemory& memory() const { return mem_; }
    BoardState& board() { return state_; }
    const BoardState& board() const { return state_; }

private:
    VerilatedContext* ctx_ = nullptr;
    Vvboard_top* top_ = nullptr;
    VirtualDualPortMemory mem_;
    BoardState state_;
    std::uint64_t cycle_ = 0;
    bool trace_ = false;
    MemStats stats_;

    void drive_inputs();
    void drive_memory_reads();
    void update_board_from_top();
};
