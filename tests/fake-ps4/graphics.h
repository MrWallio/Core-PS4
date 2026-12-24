#pragma once
// The same drawing calls as OpenOrbis's Scene2D, drawn into memory with stb_truetype and saved as a PPM picture.
#include "fake.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include <stb/stb_truetype.h>
#pragma GCC diagnostic pop

struct Color { uint8_t r, g, b; };
struct FT_Bitmap { unsigned int rows, width; int pitch; unsigned char* buffer; int pixel_mode; };
struct FT_Slot { FT_Bitmap bitmap; int bitmap_left, bitmap_top; struct { long x; } advance; };
struct FT_FaceRec { std::vector<unsigned char> data; stbtt_fontinfo info; float scale; FT_Slot* glyph; std::vector<unsigned char> pixels; };
using FT_Face = FT_FaceRec*;
enum { FT_LOAD_RENDER = 4, FT_PIXEL_MODE_GRAY = 2 };
inline int FT_Set_Pixel_Sizes(FT_Face f, unsigned, unsigned size) { f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, static_cast<float>(size)); return 0; }
inline int FT_Load_Char(FT_Face f, unsigned long c, int) {
    int advance, bearing, x0, y0, x1, y1;
    stbtt_GetCodepointHMetrics(&f->info, static_cast<int>(c), &advance, &bearing);
    stbtt_GetCodepointBitmapBox(&f->info, static_cast<int>(c), f->scale, f->scale, &x0, &y0, &x1, &y1);
    f->pixels.assign(static_cast<size_t>((x1 - x0) * (y1 - y0) + 1), 0);
    stbtt_MakeCodepointBitmap(&f->info, f->pixels.data(), x1 - x0, y1 - y0, x1 - x0, f->scale, f->scale, static_cast<int>(c));
    *f->glyph = {{static_cast<unsigned>(y1 - y0), static_cast<unsigned>(x1 - x0), x1 - x0, f->pixels.data(), FT_PIXEL_MODE_GRAY},
                 x0, -y0, {static_cast<long>(advance * f->scale * 64)}};
    return 0;
}

class Scene2D {
    int width, height;
    std::vector<Color> pixels;
    int shots = 0;
public:
    Scene2D(int w, int h, int) : width(w), height(h), pixels(static_cast<size_t>(w * h)) {}
    bool Init(size_t, int) { return true; }
    bool InitFont(FT_Face* face, const char* path, int size) {
        auto* f = new FT_FaceRec;
        FILE* file = std::fake_open(path, "rb");
        if (!file) return false;
        unsigned char part[4096];
        for (size_t n; (n = std::fread(part, 1, sizeof(part), file)) > 0;) f->data.insert(f->data.end(), part, part + n);
        std::fclose(file);
        if (!stbtt_InitFont(&f->info, f->data.data(), 0)) return false;
        f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, static_cast<float>(size));
        f->glyph = new FT_Slot{};
        *face = f;
        return true;
    }
    void DrawPixel(int x, int y, Color c) { if (x < 0 || y < 0 || x >= width || y >= height) { std::printf("DRAW OUTSIDE SCREEN\n"); std::exit(3); } pixels[static_cast<size_t>(y * width + x)] = c; }
    void DrawRectangle(int x, int y, int w, int h, Color c) { for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) DrawPixel(i, j, c); }
    void FrameBufferFill(Color c) { DrawRectangle(0, 0, width, height, c); }
    void SubmitFlip(int) {}
    void FrameBufferSwap() {}
    void FrameWait(int frame) {
        if (frame == 0 || !fake::released) return;  // Act once per press-and-release
        if (fake::key >= fake::keys.size()) std::exit(0);
        const char k = fake::keys[fake::key++];
        if (k == '.') Sleep(40);
        if (k == '!') {
            FILE* out = std::fake_open(("/shot" + std::to_string(shots++) + ".ppm").c_str(), "wb");
            std::fprintf(out, "P6\n%d %d\n255\n", width, height);
            std::fwrite(pixels.data(), 3, pixels.size(), out);
            std::fclose(out);
        }
    }
};
