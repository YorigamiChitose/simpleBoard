#include "gui.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include <unistd.h>
#include <limits.h>

namespace {

constexpr int kDigitW = 72;
constexpr int kDigitH = 110;
constexpr int kDigitGap = 14;
constexpr int kDigitGroupGap = 10;
constexpr int kDigitX0 = 36;
constexpr int kDigitY0 = 78;
constexpr SDL_Rect kResetRect{788, 500, 90, 34};

struct DigitLayout {
    SDL_Rect box[8];
};

DigitLayout make_digit_layout() {
    DigitLayout l{};
    for (int col = 0; col < 8; ++col) {
        int x = kDigitX0 + col * (kDigitW + kDigitGap) + (col / 2) * kDigitGroupGap;
        l.box[col] = SDL_Rect{x, kDigitY0, kDigitW, kDigitH};
    }
    return l;
}

} // namespace

BoardGui::BoardGui(SimPlatform& sim, int max_frames)
    : sim_(sim), max_frames_(max_frames) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    if (TTF_Init() != 0) {
        std::string err = TTF_GetError();
        SDL_Quit();
        throw std::runtime_error(std::string("TTF_Init failed: ") + err);
    }

    window_ = SDL_CreateWindow(
        "Virtual RISC-V Board",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WINDOW_W, WINDOW_H, SDL_WINDOW_SHOWN);
    if (!window_) {
        std::string err = SDL_GetError();
        TTF_Quit();
        SDL_Quit();
        throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + err +
                                 " (no display? try SDL_VIDEODRIVER=dummy)");
    }

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) {
        std::string err = SDL_GetError();
        SDL_DestroyWindow(window_);
        TTF_Quit();
        SDL_Quit();
        throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + err);
    }

    auto find_font = [&]() -> std::string {
        std::vector<std::string> candidates;
        if (const char* env = std::getenv("VBOARD_RESOURCE_DIR")) {
            candidates.emplace_back(std::string(env) + "/FreeMono.ttf");
        }
        candidates.emplace_back("framework/resources/FreeMono.ttf");
        candidates.emplace_back("resources/FreeMono.ttf");
        char exe[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if (n > 0) {
            exe[n] = '\0';
            std::string dir(exe);
            auto slash = dir.rfind('/');
            if (slash != std::string::npos) dir.resize(slash);
            candidates.emplace_back(dir + "/../framework/resources/FreeMono.ttf");
            candidates.emplace_back(dir + "/framework/resources/FreeMono.ttf");
            candidates.emplace_back(dir + "/resources/FreeMono.ttf");
            candidates.emplace_back(dir + "/../resources/FreeMono.ttf");
        }
        candidates.emplace_back("../framework/resources/FreeMono.ttf");
        candidates.emplace_back("../resources/FreeMono.ttf");
        for (const auto& c : candidates) {
            if (access(c.c_str(), R_OK) == 0) return c;
        }
        return candidates.front();
    };
    const std::string font_path = find_font();
    font_title_ = TTF_OpenFont(font_path.c_str(), 20);
    font_text_  = TTF_OpenFont(font_path.c_str(), 15);
    font_small_ = TTF_OpenFont(font_path.c_str(), 10);
    if (!font_title_ || !font_text_ || !font_small_) {
        std::string err = TTF_GetError();
        if (font_title_) TTF_CloseFont(font_title_);
        if (font_text_) TTF_CloseFont(font_text_);
        if (font_small_) TTF_CloseFont(font_small_);
        font_title_ = font_text_ = font_small_ = nullptr;
        SDL_DestroyRenderer(renderer_);
        SDL_DestroyWindow(window_);
        TTF_Quit();
        SDL_Quit();
        throw std::runtime_error("failed to load font " + font_path + ": " + err);
    }

    // 8x8 开关网格
    for (int i = 0; i < 64; ++i) {
        const int col = i % 8;
        const int row = i / 8;
        sw_rects_[i] = SDL_Rect{36 + col * 34, 350 + row * 42, 24, 32};
    }
    // 2x4 按键网格
    for (int i = 0; i < 8; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        key_rects_[i] = SDL_Rect{380 + col * 160, 350 + row * 66, 130, 50};
    }
    key_held_.fill(false);

    boot_us_ = now_us();
    last_frame_us_ = boot_us_;
    render();
}

BoardGui::~BoardGui() {
    if (font_title_) TTF_CloseFont(font_title_);
    if (font_text_) TTF_CloseFont(font_text_);
    if (font_small_) TTF_CloseFont(font_small_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    TTF_Quit();
    SDL_Quit();
}

std::uint64_t BoardGui::now_us() const {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

void BoardGui::set_color(std::uint32_t rgb) const {
    SDL_SetRenderDrawColor(renderer_,
        static_cast<Uint8>((rgb >> 16) & 0xFF),
        static_cast<Uint8>((rgb >> 8) & 0xFF),
        static_cast<Uint8>(rgb & 0xFF), 255);
}

void BoardGui::draw_text(int x, int y, const std::string& text,
                         std::uint32_t rgb, TTF_Font* font) const {
    if (text.empty() || !font) return;
    SDL_Color fg{
        static_cast<Uint8>((rgb >> 16) & 0xFF),
        static_cast<Uint8>((rgb >> 8) & 0xFF),
        static_cast<Uint8>(rgb & 0xFF),
        255};
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), fg);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer_, surf);
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer_, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

void BoardGui::update_key_pins() {
    std::uint8_t value = 0xFF; // 物理板按键低有效
    for (int i = 0; i < 8; ++i) {
        if (key_held_[i]) value &= static_cast<std::uint8_t>(~(1u << i));
    }
    sim_.set_key(value);
}

void BoardGui::do_reset() {
    sim_.reset(10);
    key_held_.fill(false);
    update_key_pins();
    last_frame_us_ = 0; // 强制下一帧立即刷新复位后的状态
    hold_until_us_ = now_us() + 200000; // 复位后停留约 200ms 便于观察
}

namespace {
int key_index_from_sym(SDL_Keycode sym) {
    if (sym >= SDLK_0 && sym <= SDLK_7) return static_cast<int>(sym - SDLK_0);
    if (sym >= SDLK_KP_0 && sym <= SDLK_KP_7) return static_cast<int>(sym - SDLK_KP_0);
    return -1;
}
} // namespace

void BoardGui::poll_events() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT:
            quit_ = true;
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.event == SDL_WINDOWEVENT_CLOSE) quit_ = true;
            if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !key_held_.empty()) {
                bool any = false;
                for (bool v : key_held_) any |= v;
                if (any) {
                    key_held_.fill(false);
                    update_key_pins();
                }
            }
            break;
        case SDL_MOUSEBUTTONDOWN: {
            if (ev.button.button != SDL_BUTTON_LEFT) break;
            const int x = ev.button.x;
            const int y = ev.button.y;
            if (x >= kResetRect.x && x < kResetRect.x + kResetRect.w &&
                y >= kResetRect.y && y < kResetRect.y + kResetRect.h) {
                do_reset();
                break;
            }
            bool consumed = false;
            for (int i = 0; i < 64; ++i) {
                const SDL_Rect& r = sw_rects_[i];
                if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
                    sim_.set_sw(sim_.board().sw ^ (std::uint64_t{1} << i));
                    consumed = true;
                    break;
                }
            }
            if (consumed) break;
            for (int i = 0; i < 8; ++i) {
                const SDL_Rect& r = key_rects_[i];
                if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
                    key_held_[i] = true;
                    update_key_pins();
                    break;
                }
            }
            break;
        }
        case SDL_MOUSEBUTTONUP:
            if (ev.button.button == SDL_BUTTON_LEFT) {
                bool any = false;
                for (bool v : key_held_) any |= v;
                if (any) {
                    key_held_.fill(false);
                    update_key_pins();
                }
            }
            break;
        case SDL_KEYDOWN: {
            const int ki = key_index_from_sym(ev.key.keysym.sym);
            if (ki >= 0) {
                if (!key_held_[ki]) {
                    key_held_[ki] = true;
                    update_key_pins();
                }
                break;
            }
            if (ev.key.repeat) break;
            if (ev.key.keysym.sym == SDLK_ESCAPE) {
                quit_ = true;
            } else if (ev.key.keysym.sym == SDLK_r) {
                do_reset();
            }
            break;
        }
        case SDL_KEYUP: {
            const int ki = key_index_from_sym(ev.key.keysym.sym);
            if (ki >= 0) {
                key_held_[ki] = false;
                update_key_pins();
            }
            break;
        }
        default:
            break;
        }
    }
}

void BoardGui::render_digit(int col, std::uint8_t pat, bool dp) const {
    static const DigitLayout layout = make_digit_layout();
    const SDL_Rect& box = layout.box[col];
    const int x = box.x;
    const int y = box.y;
    const int w = box.w;
    const int h = box.h;
    const int t = 8;

    const std::uint32_t on = 0xff4b3e;
    const std::uint32_t off = 0x263238;
    auto draw_rect = [&](int rx, int ry, int rw, int rh, bool lit) {
        set_color(lit ? on : off);
        SDL_Rect r{rx, ry, rw, rh};
        SDL_RenderFillRect(renderer_, &r);
    };

    const int half = h / 2;
    draw_rect(x + t, y, w - 2 * t, t, pat & 0x01);                    // A
    draw_rect(x + w - t, y + t, t, half - t - t / 2, pat & 0x02);     // B
    draw_rect(x + w - t, y + half + t / 2, t, half - t - t / 2, pat & 0x04); // C
    draw_rect(x + t, y + h - t, w - 2 * t, t, pat & 0x08);            // D
    draw_rect(x, y + half + t / 2, t, half - t - t / 2, pat & 0x10);  // E
    draw_rect(x, y + t, t, half - t - t / 2, pat & 0x20);             // F
    draw_rect(x + t, y + half - t / 2, w - 2 * t, t, pat & 0x40);     // G
    // DP 放在数字右下角外侧，与段码留出间隙
    draw_rect(x + w + 4, y + h - 8, 6, 6, dp);
}

void BoardGui::render() {
    set_color(0x0f1f22);
    SDL_RenderClear(renderer_);

    const BoardState& st = sim_.board();
    char buf[160];

    // 标题
    draw_text(36, 18, "Virtual RISC-V Board", 0xf2f7f6, font_title_);

    // 七段数码管
    draw_text(36, 56, "SEG", 0x8fb3ac, font_text_);
    for (int col = 0; col < 8; ++col) {
        const int idx = 7 - col;
        render_digit(col, st.seg_pat[idx], st.seg_dp[idx]);
    }

    // LED
    draw_text(36, 208, "LED", 0x8fb3ac, font_text_);
    for (int i = 0; i < 32; ++i) {
        const int row = i / 16;
        const int col = i % 16;
        const int x = 36 + col * 36;
        const int y = 236 + row * 30;
        const bool on = ((st.led >> i) & 1u) != 0;
        set_color(on ? 0x54ff6a : 0x253436);
        SDL_Rect r{x, y, 24, 14};
        SDL_RenderFillRect(renderer_, &r);
        set_color(on ? 0xc6ffcc : 0x3e5552);
        SDL_RenderDrawRect(renderer_, &r);
    }

    // 开关 8x8
    draw_text(36, 318, "SW  click", 0x8fb3ac, font_text_);
    for (int i = 0; i < 64; ++i) {
        const SDL_Rect& r = sw_rects_[i];
        const bool on = ((st.sw >> i) & 1u) != 0;
        set_color(0x1b2b2d);
        SDL_Rect base{r.x, r.y, r.w, r.h};
        SDL_RenderFillRect(renderer_, &base);
        set_color(on ? 0x4f8f7f : 0x35504c);
        SDL_RenderDrawRect(renderer_, &base);
        set_color(on ? 0x57d38c : 0x9aa5a2);
        SDL_Rect knob{r.x + 3, r.y + (on ? 3 : 16), r.w - 6, 13};
        SDL_RenderFillRect(renderer_, &knob);
    }

    // 按键 2x4
    draw_text(380, 318, "KEY  0-7 / click", 0x8fb3ac, font_text_);
    for (int i = 0; i < 8; ++i) {
        const SDL_Rect& r = key_rects_[i];
        const bool pressed = !((st.key >> i) & 1u);
        set_color(pressed ? 0xffb347 : 0x26383a);
        SDL_Rect btn{r.x, r.y, r.w, r.h};
        SDL_RenderFillRect(renderer_, &btn);
        set_color(pressed ? 0xffe0a3 : 0x4f706b);
        SDL_RenderDrawRect(renderer_, &btn);
        std::snprintf(buf, sizeof(buf), "K%d", i);
        draw_text(r.x + 54, r.y + 17, buf, pressed ? 0x201800 : 0xd8ebe6, font_text_);
    }

    // 右侧信息面板
    const int px = 770;
    const int panel_w = 314;
    set_color(0x14272b);
    SDL_Rect panel{px, 56, panel_w, 598};
    SDL_RenderFillRect(renderer_, &panel);
    set_color(0x2f4e50);
    SDL_RenderDrawRect(renderer_, &panel);

    const int tx = px + 18;
    int ty = 74;
    draw_text(tx, ty, "STATUS", 0x8fb3ac, font_text_); ty += 30;
    std::snprintf(buf, sizeof(buf), "cyc %llu", static_cast<unsigned long long>(sim_.cycle()));
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "SW  %016llx", static_cast<unsigned long long>(st.sw));
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "KEY %02x", static_cast<unsigned>(st.key));
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "LED %08x", st.led);
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "SEG %016llx",
                  static_cast<unsigned long long>(st.seg));
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 42;

    const auto& ms = sim_.mem_stats();
    draw_text(tx, ty, "MEMORY", 0x8fb3ac, font_text_); ty += 30;
    std::snprintf(buf, sizeof(buf), "%zu KiB", sim_.memory().size() / 1024);
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "R %llu  W %llu",
                  static_cast<unsigned long long>(ms.reads),
                  static_cast<unsigned long long>(ms.writes));
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "@ %08x", ms.last_waddr);
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 25;
    std::snprintf(buf, sizeof(buf), "= %08x", ms.last_wdata);
    draw_text(tx, ty, buf, 0xe3f1ed, font_text_); ty += 42;

    // RESET 按钮
    set_color(0x3a4d49);
    SDL_Rect reset_btn{kResetRect.x, kResetRect.y, kResetRect.w, kResetRect.h};
    SDL_RenderFillRect(renderer_, &reset_btn);
    set_color(0x9fe0d1);
    SDL_RenderDrawRect(renderer_, &reset_btn);
    draw_text(kResetRect.x + 17, kResetRect.y + 9, "RST (R)", 0xffffff, font_text_);

    draw_text(tx, 620, "Esc  quit", 0x6f9890, font_small_);

    SDL_RenderPresent(renderer_);
}

bool BoardGui::update() {
    poll_events();
    if (quit_) return false;

    const std::uint64_t now = now_us();
    constexpr std::uint64_t kFrameUs = 1000000 / 60;
    if (last_frame_us_ == 0 || now - last_frame_us_ >= kFrameUs) {
        last_frame_us_ = now;
        render();
        ++frame_count_;
        if (max_frames_ > 0 && frame_count_ >= static_cast<std::uint64_t>(max_frames_)) {
            quit_ = true;
        }
    }
    return !quit_;
}
