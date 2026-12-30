`timescale 1ns / 1ps

// 平台固定顶层：把“线上平台外设接口 + 虚拟双端口存储器接口”接到用户的 student_top。
// 用户只需要实现 user/rtl/student_top_*.sv 中同名的 student_top 模块，或修改 Makefile 的 RTL_SRCS。
module vboard_top (
    input  logic        clk,
    input  logic        rst,

    // 线上平台同款虚拟外设（SEG 改为 8 位 × 8 bit：A~G + DP）
    input  logic [7:0]  key,
    input  logic [63:0] sw,
    output logic [31:0] led,
    output logic [63:0] seg,

    // 虚拟双端口存储器：A、B 口均可读可写（32 位字，4 位字节使能）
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

    student_top u_student (
        .clk(clk),
        .rst(rst),
        .key(key),
        .sw(sw),
        .led(led),
        .seg(seg),

        .mem_a_en(mem_a_en),
        .mem_a_we(mem_a_we),
        .mem_a_be(mem_a_be),
        .mem_a_addr(mem_a_addr),
        .mem_a_wdata(mem_a_wdata),
        .mem_a_rdata(mem_a_rdata),

        .mem_b_en(mem_b_en),
        .mem_b_we(mem_b_we),
        .mem_b_be(mem_b_be),
        .mem_b_addr(mem_b_addr),
        .mem_b_wdata(mem_b_wdata),
        .mem_b_rdata(mem_b_rdata)
    );

endmodule
