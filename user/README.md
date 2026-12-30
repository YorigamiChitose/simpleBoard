# 用户区（自编写部分）

本目录只放用户自己的实现，与 `framework/` 平台代码分开：

```text
user/
├── rtl/
│   └── student_top_demo.sv   # 演示顶层，也是 student_top 接口模板
└── examples/
    └── demo.coe              # 演示用内存初始化数据
```

## 接入自己的设计

1. 在 `user/rtl/` 下新建自己的顶层文件，例如 `student_top.sv`；
2. 实现 `student_top` 模块，端口与 `framework/rtl/vboard_top.sv` 中的例化保持一致；
3. 编译时指定：

```bash
make clean
make USER_RTL=user/rtl/student_top.sv
```

也可以先保留 `student_top_demo.sv` 作为参考。

## 接口

```systemverilog
module student_top (
    input  logic        clk,
    input  logic        rst,

    input  logic [7:0]  key,
    input  logic [63:0] sw,
    output logic [31:0] led,
    output logic [63:0] seg,

    // A 口读写
    output logic        mem_a_en,
    output logic        mem_a_we,
    output logic [3:0]  mem_a_be,
    output logic [31:0] mem_a_addr,
    output logic [31:0] mem_a_wdata,
    input  logic [31:0] mem_a_rdata,

    // B 口读写
    output logic        mem_b_en,
    output logic        mem_b_we,
    output logic [3:0]  mem_b_be,
    output logic [31:0] mem_b_addr,
    output logic [31:0] mem_b_wdata,
    input  logic [31:0] mem_b_rdata
);
```

`seg[63:0]` 是 8 位 × 8 bit：第 i 位位于 `seg[8*i +: 8]`，bit0..6 = A..G，bit7 = DP。

平台固定在 `framework/rtl/vboard_top.sv`，用户代码只通过上述端口与平台交互。
