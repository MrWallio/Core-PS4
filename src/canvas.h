#pragma once
// Draws rounded shapes, text and the logo into memory. The finished picture is then copied to the screen.

#include "graphics.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace core {

constexpr int screen_width = 1920, screen_height = 1080;

class Canvas {
public:
    FT_Face font = nullptr;

    void present(Scene2D& scene) const {
        for (int y = 0; y < screen_height; ++y)
            for (int x = 0; x < screen_width; ++x) scene.DrawPixel(x, y, pixels[y * screen_width + x]);
    }

    void fill(Color color) { std::fill(pixels.begin(), pixels.end(), color); }

    void box(int x, int y, int w, int h, int radius, Color color) {
        for (int row = 0; row < h; ++row)
            for (int column = 0; column < w; ++column) blend(x + column, y + row, color, coverage(column, row, w, h, radius));
    }

    // A rounded box with an outline.
    void card(int x, int y, int w, int h, int radius, Color color, Color outline, int thickness = 2) {
        box(x, y, w, h, radius, outline);
        box(x + thickness, y + thickness, w - 2 * thickness, h - 2 * thickness, radius - thickness, color);
    }

    // Core Launcher's main card: a diagonal gradient with the logo's letter faintly behind it, left of the launch card.
    void hero(int x, int y, int w, int h, int radius, const Color (&stops)[3], Color letter) {
        constexpr int middle = 140;  // Where the second colour sits, out of 255
        constexpr float letter_size = 496, letter_strength = 0.07f * 255;
        const float letter_left = 611, letter_top = (h - letter_size) / 2;
        for (int row = 0; row < h; ++row) {
            for (int column = 0; column < w; ++column) {
                const int t = 255 * column / (2 * w) + 255 * row / (2 * h);
                const bool first = t < middle;
                const Color from = stops[first ? 0 : 1], to = stops[first ? 1 : 2];
                const int amount = first ? 255 * t / middle : 255 * (t - middle) / (255 - middle);
                Color ink = {mix(from.r, to.r, amount), mix(from.g, to.g, amount), mix(from.b, to.b, amount)};
                const float scale = 512 / letter_size;
                const int strength = static_cast<int>(letter_strength * letter_coverage((column - letter_left) * scale, (row - letter_top) * scale));
                ink = {mix(ink.r, letter.r, strength), mix(ink.g, letter.g, strength), mix(ink.b, letter.b, strength)};
                blend(x + column, y + row, ink, coverage(column, row, w, h, radius));
            }
        }
    }

    void play_icon(int x, int y, int size, Color color) {
        for (int row = 0; row < size; ++row) {
            const int width = (size - std::abs(2 * row - size)) * 7 / 8;
            for (int column = 0; column < width; ++column) blend(x + column, y + row, color, 255);
        }
    }

    // `image` is square, 4 bytes per pixel (red, green, blue, unused).
    void picture(int x, int y, int size, int radius, const std::string& image) {
        if (image.size() != static_cast<size_t>(size * size * 4)) return;
        for (int row = 0; row < size; ++row) {
            for (int column = 0; column < size; ++column) {
                const auto* p = reinterpret_cast<const uint8_t*>(image.data()) + (row * size + column) * 4;
                blend(x + column, y + row, {p[0], p[1], p[2]}, coverage(column, row, size, size, radius));
            }
        }
    }

    int width(const std::string& value, int size) { return write(0, 0, value, size, {}, false, false); }

    // Returns the x position after the text. The only bundled font is regular weight, so bold is drawn twice.
    int text(int x, int baseline, const std::string& value, int size, Color color, bool bold = false) {
        return write(x, baseline, value, size, color, bold, true);
    }

    // Shortens text that would not fit.
    std::string fit(std::string value, int size, int max_width) {
        if (width(value, size) <= max_width) return value;
        while (!value.empty() && width(value + "...", size) > max_width) value.pop_back();
        return value + "...";
    }

private:
    std::vector<Color> pixels = std::vector<Color>(screen_width * screen_height);

    static uint8_t mix(uint8_t from, uint8_t to, int amount) {
        return static_cast<uint8_t>((from * (255 - amount) + to * amount + 127) / 255);
    }

    void blend(int x, int y, Color ink, int amount) {
        if (amount == 0 || x < 0 || y < 0 || x >= screen_width || y >= screen_height) return;
        Color& pixel = pixels[y * screen_width + x];
        pixel = amount == 255 ? ink : Color{mix(pixel.r, ink.r, amount), mix(pixel.g, ink.g, amount), mix(pixel.b, ink.b, amount)};
    }

    // How much of a pixel lies inside the rounded box, 0 to 255. Gives smooth corners.
    static int coverage(int column, int row, int w, int h, int radius) {
        const float dx = std::max(radius - column - 0.5f, column + 0.5f - (w - radius));
        const float dy = std::max(radius - row - 0.5f, row + 0.5f - (h - radius));
        if (dx <= 0 || dy <= 0) return 255;
        return static_cast<int>(255 * std::clamp(radius - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f));
    }

    // The logo's C on a 512 x 512 grid: two half circles joined by a line on the left. 0 outside, 1 inside.
    static float letter_coverage(float x, float y) {
        constexpr float centre = 251, top = 192, bottom = 307, radius = 74, half_width = 27;
        float distance = std::abs(x - (centre - radius));
        if (y < top || y > bottom) distance = std::abs(std::hypot(x - centre, y - (y < top ? top : bottom)) - radius);
        return std::clamp(half_width - distance + 0.5f, 0.0f, 1.0f);
    }

    int write(int x, int baseline, const std::string& value, int size, Color color, bool bold, bool draw) {
        FT_Set_Pixel_Sizes(font, 0, size);
        for (char character : value) {
            if (FT_Load_Char(font, static_cast<unsigned char>(character), FT_LOAD_RENDER) != 0) continue;
            const auto glyph = font->glyph;
            const auto& bitmap = glyph->bitmap;
            for (int copy = 0; draw && copy <= (bold ? 1 : 0); ++copy) {
                for (int row = 0; row < static_cast<int>(bitmap.rows); ++row)
                    for (int column = 0; column < static_cast<int>(bitmap.width); ++column)
                        blend(x + copy + glyph->bitmap_left + column, baseline - glyph->bitmap_top + row, color,
                              bitmap.buffer[row * bitmap.pitch + column]);
            }
            x += static_cast<int>(glyph->advance.x >> 6) + (bold ? 1 : 0);
        }
        return x;
    }
};

}  // namespace core
