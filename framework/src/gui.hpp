#pragma once

#include "vboard.hpp"

#include <SDL.h>
#include <SDL_ttf.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <string>

class BoardGui {
public:
    BoardGui(SimPlatform& sim, int max_frames = 0);
    ~BoardGui();

    BoardGui(const BoardGui&) = delete;
    BoardGui& operator=(const BoardGui&) = delete;

    // Poll events and render at ~60 FPS. Returns false when window is closed
    // or max_frames frames have been rendered.
    bool update();

    bool quit_requested() const { return quit_; }
    std::uint64_t frame_count() const { return frame_count_; }
    // 复位后短暂暂停仿真，让用户能看到复位后的状态
    bool in_reset_hold() const { return now_us() < hold_until_us_; }

private:
    static constexpr int WINDOW_W = 1120;
    static constexpr int WINDOW_H = 700;

    SimPlatform& sim_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    TTF_Font* font_title_ = nullptr;
    TTF_Font* font_text_ = nullptr;
    TTF_Font* font_small_ = nullptr;

    bool quit_ = false;
    int max_frames_ = 0;
    std::uint64_t frame_count_ = 0;
    std::uint64_t last_frame_us_ = 0;
    std::uint64_t boot_us_ = 0;
    std::uint64_t hold_until_us_ = 0;

    std::array<SDL_Rect, 64> sw_rects_{};
    std::array<SDL_Rect, 8> key_rects_{};
    std::array<bool, 8> key_held_{};

    void poll_events();
    void do_reset();
    void render();
    void render_digit(int col, std::uint8_t pat, bool dp) const;
    void draw_text(int x, int y, const std::string& text, std::uint32_t rgb, TTF_Font* font) const;
    void set_color(std::uint32_t rgb) const;
    void update_key_pins();
    std::uint64_t now_us() const;
};
