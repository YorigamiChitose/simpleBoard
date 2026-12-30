# Verilator 虚拟 RISC-V 开发板

仿照 NJU nvboard 实现的轻量级 Verilator 仿真平台：

- 外设接口对齐官方线上平台：`key[7:0]`、`sw[63:0]`、`led[31:0]`
- `seg[63:0]`：8 位七段数码管，每位 8 bit（`A~G + DP` 小数点）
- 额外提供一块**虚拟双端口存储器**：A、B 口均可读可写（支持 4 位字节使能）
- SDL2 图形界面：可点击开关、按住按键、显示 32 LED、8 位七段数码管和内存状态
- 保留命令行/REPL 和 `.coe` 加载、内存查看/写入/导出，方便无显示环境自动测试

## 目录结构（框架 / 用户分离）

```text
.
├── .gitignore
├── Makefile                     # 统一构建入口
├── README.md
├── LICENSE
├── THIRD_PARTY_NOTICES.md
├── framework/                   # 框架自带部分（不需要放用户 CPU 代码）
│   ├── resources/FreeMono.ttf   # GNU FreeFont 字体（见 THIRD_PARTY_NOTICES.md）
│   ├── rtl/
│   │   └── vboard_top.sv        # 平台固定顶层，例化 student_top
│   └── src/
│       ├── vboard.hpp/.cpp      # 外设、双端口内存、Verilator 调度
│       ├── gui.hpp/.cpp         # SDL2 图形界面
│       └── main.cpp             # CLI/GUI 主循环与 REPL
├── user/                        # 用户自编写部分
│   ├── README.md
│   ├── rtl/
│   │   └── student_top_demo.sv  # 演示顶层，也是用户接口模板
│   └── examples/
│       └── demo.coe             # 演示用 .coe 文件
```

接入自己的 CPU/SoC 时只需要修改 `user/` 下的文件，`framework/` 不需要改动。

## 环境依赖（Ubuntu 24.04 示例）

```bash
sudo apt update
sudo apt install -y \
  build-essential \
  verilator \
  pkg-config \
  libsdl2-dev \
  libsdl2-ttf-dev \
  python3
```

确认版本：

```bash
verilator --version
pkg-config --modversion sdl2 SDL2_ttf
```

> 代码需要支持 SystemVerilog 和 `-std=c++20` 的 Verilator 5.x；Ubuntu 24.04 软件源中的 `verilator`、`libsdl2-dev`、`libsdl2-ttf-dev` 可以直接使用。其他发行版安装对应的 Verilator、SDL2、SDL2_ttf 和 pkg-config 即可。

## 构建

```bash
make
```

默认编译：

- `framework/rtl/vboard_top.sv`
- `user/rtl/student_top_demo.sv`
- `framework/src/vboard.cpp`
- `framework/src/gui.cpp`
- `framework/src/main.cpp`

产物在 `build/Vboard`。

清理：

```bash
make clean
```

## 运行

### 图形界面

```bash
make run
# 等价于：
./build/Vboard --gui --coe user/examples/demo.coe
```

### 无图形自动运行

```bash
make run-headless ARGS='--cycles 80'
# 或：
./build/Vboard --coe user/examples/demo.coe --sw 0x12345678 --key 0xFE --cycles 80
```

### 交互式 REPL（无 GUI）

```bash
./build/Vboard --coe user/examples/demo.coe
```

常用命令：

```text
status                 显示 SW/KEY/LED/SEG
sw <hex64>             设置开关
key <hex8>             设置按键
step [n] / run [n]     推进 n 个周期
reset                  复位
mem <addr> [words]     查看内存
write <addr> <value>   写一个 32 位字
load <file>            加载 .coe / hex
dump <file>            导出 .coe
trace on|off           逐周期 trace
quit                   退出
```

## 用户顶层接口

用户实现 `student_top`，平台固定顶层 `framework/rtl/vboard_top.sv` 负责例化：

```systemverilog
module student_top (
    input  logic        clk,
    input  logic        rst,

    input  logic [7:0]  key,
    input  logic [63:0] sw,
    output logic [31:0] led,
    output logic [63:0] seg,

    // 虚拟双端口存储器 A 口：读写
    output logic        mem_a_en,
    output logic        mem_a_we,
    output logic [3:0]  mem_a_be,
    output logic [31:0] mem_a_addr,
    output logic [31:0] mem_a_wdata,
    input  logic [31:0] mem_a_rdata,

    // 虚拟双端口存储器 B 口：读写
    output logic        mem_b_en,
    output logic        mem_b_we,
    output logic [3:0]  mem_b_be,
    output logic [31:0] mem_b_addr,
    output logic [31:0] mem_b_wdata,
    input  logic [31:0] mem_b_rdata
);
```

`seg[63:0]` 是 8 位 × 8 bit：第 i 位位于 `seg[8*i +: 8]`，`bit0..6 = A..G`，`bit7 = DP`。

使用自己的 RTL：

```bash
make clean
make USER_RTL=user/rtl/student_top.sv
make run USER_RTL=user/rtl/student_top.sv
```

## 虚拟双端口存储器语义

- 默认容量 `64 KiB`，可通过 `--mem-size` 修改（要求 2 的幂）
- 32 位小端字，字节地址按 `addr & ~3` 对齐
- 读：两个端口均为组合读，当前周期给出地址且 `en=1` 即返回数据
- 写：时钟上升沿按对应端口的 `en`、`we`、`be` 提交，下一周期对两个端口可见
- A、B 口均可读可写；若同一周期两端口写入同一地址，B 口的写优先
- `rst=1` 期间忽略写请求

## 图形界面操作

- **SEG**：8 位数码管，每位 8 bit（A~G + DP），第 i 位对应 `seg[8*i +: 8]`
- **LED**：32 位 LED，bit i 对应 `led[i]`
- **SW**：8×8 网格共 64 个开关，鼠标点击切换对应 bit
- **KEY**：2×4 网格共 8 个按键，鼠标按住或键盘数字键 `0~7`；低有效，按下为 0、未按为 1
- **RST 按钮 / R 键**：复位 DUT，清零周期和内存统计，并短暂停留约 200ms 便于观察
- **Esc / 关闭窗口**：退出

## 命令行选项

```text
--coe FILE / --load FILE  加载 .coe 或十六进制字列表到内存
--sw HEX                  设置 64 位 SW
--key HEX                 设置 8 位 KEY
--mem-size BYTES          虚拟内存大小（2 的幂，默认 65536）
--cycles N                无交互运行 N 周期后退出
--gui                     打开 SDL 图形界面
--gui-frames N            渲染 N 帧后退出（0 = 直到关闭窗口）
--batch N                 每次 GUI tick 推进的仿真周期数（默认 256）
--trace                   每周期打印一行状态
--help                    帮助
```

## 开源许可

项目代码基于 MIT 许可证发布，全文见 `LICENSE`。
第三方资源（NVBoard、GNU FreeFont）说明见 `THIRD_PARTY_NOTICES.md`；其中 `FreeMono.ttf` 单独遵循 GPLv3 + 字体嵌入例外，不受项目 MIT 许可证影响。

## 演示例程

`user/rtl/student_top_demo.sv`：

```systemverilog
assign seg = sw;              // 64 个 SW 直接对应 8 位数码管的 8 段（A~G + DP）
assign led = {24'b0, ~key};   // KEY 低有效，按下时点亮前 8 个 LED
```

双端口存储器端口在演示中保持空闲；接入 CPU 时按平台接口连接即可。
