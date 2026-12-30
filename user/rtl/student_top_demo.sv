`timescale 1ns / 1ps

// 演示用 student_top：
// - 64 个 SW 直接驱动 8 位七段数码管 SEG[63:0]
//   每位 8 bit：bit0..6 = A..G，bit7 = DP（小数点）
//   第 i 位对应 seg[8*i +: 8]
// - 8 个 KEY 控制前 8 个 LED（物理按键低有效，按下=0 -> 点亮对应 LED）
// - 虚拟双端口存储器端口保持空闲，接入 CPU 时自行使用
module student_top (
    input  logic        clk,
    input  logic        rst,
    input  logic [7:0]  key,
    input  logic [63:0] sw,
    output logic [31:0] led,
    output logic [63:0] seg,

    output logic        mem_a_en,
    output logic        mem_a_we,
    output logic [3:0]  mem_a_be,
    output logic [31:0] mem_a_addr,
    output logic [31:0] mem_a_wdata,
    input  logic [31:0] mem_a_rdata,

    output logic        mem_b_en,
    output logic        mem_b_we,
    output logic [3:0]  mem_b_be,
    output logic [31:0] mem_b_addr,
    output logic [31:0] mem_b_wdata,
    input  logic [31:0] mem_b_rdata
);

    // 64 位 SW 一一对应 8 位数码管的 8 段（A~G + DP）
    assign seg = sw;

    // KEY 低有效：按下对应位为 0，取反后点亮 LED[7:0]
    assign led = {24'b0, ~key};

    // 双端口存储器在演示中不使用，接入 CPU 时替换本文件
    assign mem_a_en    = 1'b0;
    assign mem_a_we    = 1'b0;
    assign mem_a_be    = 4'd0;
    assign mem_a_addr  = 32'd0;
    assign mem_a_wdata = 32'd0;
    assign mem_b_en    = 1'b0;
    assign mem_b_we    = 1'b0;
    assign mem_b_be    = 4'd0;
    assign mem_b_addr  = 32'd0;
    assign mem_b_wdata = 32'd0;

    // 未使用信号占位，避免综合/仿真优化告警
    wire _unused = &{1'b0, clk, rst, mem_a_rdata, mem_b_rdata};

endmodule
