#include "vboard.hpp"
#include "gui.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

struct Options {
    std::string load_file;
    std::uint64_t sw = 0;
    std::uint8_t key = 0xFF;
    std::size_t mem_size = 64 * 1024;
    long long cycles = -1;
    bool trace = false;
    bool gui = false;
    int gui_frames = 0;
    int batch = 256;
};

void print_usage(const char* argv0) {
    std::cout
        << "Usage: " << argv0 << " [options]\n"
        << "  --coe FILE        memory initialization file (.coe or hex word list)\n"
        << "  --load FILE       same as --coe\n"
        << "  --sw HEX          64-bit switch value, e.g. 0x1234 (default 0)\n"
        << "  --key HEX         8-bit key value, active-low by convention, default 0xFF\n"
        << "  --mem-size BYTES  virtual memory size, power of two (default 65536)\n"
        << "  --cycles N        run N cycles headless and exit\n"
        << "  --gui             open SDL graphical board window\n"
        << "  --gui-frames N    render N GUI frames then exit (0 = until window closed)\n"
        << "  --batch N         simulation cycles per GUI tick (default 256)\n"
        << "  --trace           print one line per simulated cycle\n"
        << "  --help            show this help\n";
}

bool parse_u64(const std::string& s, std::uint64_t& out) {
    try {
        std::size_t idx = 0;
        out = std::stoull(s, &idx, 0);
        if (idx == s.size()) return true;
    } catch (...) {
    }
    try {
        std::size_t idx = 0;
        out = std::stoull(s, &idx, 16);
        return idx == s.size();
    } catch (...) {
        return false;
    }
}

void print_status(const SimPlatform& p) {
    std::cout << "cycle = " << p.cycle() << "\n"
              << p.board().format_status() << "\n";
}

void print_help() {
    std::cout
        << "Interactive commands:\n"
        << "  status                 show SW/KEY/LED/SEG\n"
        << "  sw <hex64>             set switches\n"
        << "  key <hex8>             set keys (default active-low: 0xFF = none)\n"
        << "  step [n]               advance n cycles (default 1)\n"
        << "  run [n]                advance n cycles (default 1), print final status\n"
        << "  reset                  reset DUT for 5 cycles\n"
        << "  mem <addr> [words]     show memory words at byte address\n"
        << "  write <addr> <value>   write one 32-bit word\n"
        << "  load <file>            load .coe / hex words into memory\n"
        << "  dump <file>            dump memory as .coe\n"
        << "  trace on|off           per-cycle trace\n"
        << "  help                   show this help\n"
        << "  quit                   exit\n";
}

bool parse_hex_arg(const std::string& s, std::uint64_t& v) {
    if (s.empty()) return false;
    return parse_u64(s, v);
}

} // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "missing argument for " << name << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (a == "--coe" || a == "--load") {
            opt.load_file = need(a.c_str());
        } else if (a == "--sw") {
            std::uint64_t v = 0;
            const std::string s = need("--sw");
            if (!parse_hex_arg(s, v)) {
                std::cerr << "invalid --sw value: " << s << "\n";
                return 2;
            }
            opt.sw = v;
        } else if (a == "--key") {
            std::uint64_t v = 0;
            const std::string s = need("--key");
            if (!parse_hex_arg(s, v)) {
                std::cerr << "invalid --key value: " << s << "\n";
                return 2;
            }
            opt.key = static_cast<std::uint8_t>(v & 0xFF);
        } else if (a == "--mem-size") {
            const std::string s = need("--mem-size");
            std::uint64_t v = 0;
            if (!parse_hex_arg(s, v) || v < 4 || (v & (v - 1)) != 0) {
                std::cerr << "invalid --mem-size (power of two >= 4): " << s << "\n";
                return 2;
            }
            opt.mem_size = static_cast<std::size_t>(v);
        } else if (a == "--cycles") {
            const std::string s = need("--cycles");
            try {
                opt.cycles = std::stoll(s, nullptr, 0);
            } catch (...) {
                std::cerr << "invalid --cycles: " << s << "\n";
                return 2;
            }
        } else if (a == "--gui") {
            opt.gui = true;
        } else if (a == "--gui-frames") {
            const std::string s = need("--gui-frames");
            try {
                opt.gui_frames = std::stoi(s, nullptr, 0);
            } catch (...) {
                std::cerr << "invalid --gui-frames: " << s << "\n";
                return 2;
            }
        } else if (a == "--batch") {
            const std::string s = need("--batch");
            try {
                opt.batch = std::max(1, std::stoi(s, nullptr, 0));
            } catch (...) {
                std::cerr << "invalid --batch: " << s << "\n";
                return 2;
            }
        } else if (a == "--trace") {
            opt.trace = true;
        } else {
            std::cerr << "unknown option: " << a << "\n";
            print_usage(argv[0]);
            return 2;
        }
    }

    try {
        SimPlatform platform(opt.mem_size);
        platform.set_sw(opt.sw);
        platform.set_key(opt.key);
        platform.set_trace(opt.trace);

        if (!opt.load_file.empty()) {
            std::string err;
            if (!platform.memory().load_file(opt.load_file, 0, &err)) {
                std::cerr << "load failed: " << err << "\n";
                return 1;
            }
            std::cout << "loaded: " << opt.load_file << " ("
                      << platform.memory().size() << " bytes memory)\n";
        }

        platform.reset(5);

        if (opt.gui) {
            if (opt.cycles > 0) {
                platform.run_cycles(static_cast<std::uint64_t>(opt.cycles));
            }
            BoardGui gui(platform, opt.gui_frames);
            while (gui.update()) {
                if (!gui.in_reset_hold()) {
                    platform.run_cycles(static_cast<std::uint64_t>(opt.batch));
                }
            }
            return 0;
        }

        if (opt.cycles >= 0) {
            platform.run_cycles(static_cast<std::uint64_t>(opt.cycles));
            print_status(platform);
            return 0;
        }

        std::cout << "Virtual RISC-V board (Verilator) - online-platform peripherals + dual-port memory\n"
                  << "type 'help' for commands, 'quit' to exit\n";
        print_status(platform);

        std::string line;
        while (std::getline(std::cin, line)) {
            std::istringstream iss(line);
            std::string cmd;
            if (!(iss >> cmd)) continue;

            if (cmd == "help" || cmd == "?") {
                print_help();
            } else if (cmd == "status") {
                print_status(platform);
            } else if (cmd == "sw") {
                std::string s; std::uint64_t v = 0;
                if ((iss >> s) && parse_hex_arg(s, v)) platform.set_sw(v);
                else std::cerr << "usage: sw <hex64>\n";
                print_status(platform);
            } else if (cmd == "key") {
                std::string s; std::uint64_t v = 0;
                if ((iss >> s) && parse_hex_arg(s, v)) platform.set_key(static_cast<std::uint8_t>(v));
                else std::cerr << "usage: key <hex8>\n";
                print_status(platform);
            } else if (cmd == "step" || cmd == "run") {
                long long n = 1;
                if (iss >> n) {
                    if (n < 0) n = 0;
                }
                platform.run_cycles(static_cast<std::uint64_t>(n));
                print_status(platform);
            } else if (cmd == "reset") {
                platform.reset(5);
                print_status(platform);
            } else if (cmd == "trace") {
                std::string s;
                if (iss >> s) {
                    if (s == "on") platform.set_trace(true);
                    else if (s == "off") platform.set_trace(false);
                    else std::cerr << "usage: trace on|off\n";
                }
                std::cout << "trace = " << (platform.trace() ? "on" : "off") << "\n";
            } else if (cmd == "mem") {
                std::string as, ws;
                std::uint64_t addr = 0, words = 8;
                if (!(iss >> as) || !parse_hex_arg(as, addr)) {
                    std::cerr << "usage: mem <addr> [words]\n";
                    continue;
                }
                if (iss >> ws) {
                    if (!parse_hex_arg(ws, words) || words == 0) words = 1;
                }
                for (std::uint64_t i = 0; i < words; ++i) {
                    const std::uint32_t a = static_cast<std::uint32_t>(addr + i * 4);
                    std::cout << "0x" << std::hex << std::setw(8) << std::setfill('0') << a
                              << ": 0x" << std::setw(8)
                              << platform.memory().read32(a) << std::dec << "\n";
                }
            } else if (cmd == "write") {
                std::string as, vs;
                std::uint64_t addr = 0, val = 0;
                if ((iss >> as) && (iss >> vs) && parse_hex_arg(as, addr) && parse_hex_arg(vs, val)) {
                    platform.memory().write32(static_cast<std::uint32_t>(addr),
                                              static_cast<std::uint32_t>(val), 0xF);
                    std::cout << "written\n";
                } else {
                    std::cerr << "usage: write <addr> <value>\n";
                }
            } else if (cmd == "load") {
                std::string path;
                if (iss >> path) {
                    std::string err;
                    if (platform.memory().load_file(path, 0, &err))
                        std::cout << "loaded: " << path << "\n";
                    else
                        std::cerr << "load failed: " << err << "\n";
                } else {
                    std::cerr << "usage: load <file>\n";
                }
            } else if (cmd == "dump") {
                std::string path;
                if (iss >> path) {
                    if (platform.memory().dump_coe(path))
                        std::cout << "dumped: " << path << "\n";
                    else
                        std::cerr << "dump failed\n";
                } else {
                    std::cerr << "usage: dump <file>\n";
                }
            } else if (cmd == "quit" || cmd == "exit") {
                break;
            } else {
                std::cerr << "unknown command: " << cmd << " (type 'help')\n";
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
