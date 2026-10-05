#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <string>
#include <vector>
#include <map>

enum class FontSize { S = 0, M = 1, L = 2, XL = 3 };
enum class Align    { Left, Center, Right };

inline SDL_Color lerpColor(SDL_Color a, SDL_Color b, float t) {
    if (t < 0.f) t = 0.f;
    if (t > 1.f) t = 1.f;
    return SDL_Color{
        (Uint8)(a.r + (b.r - a.r) * t),
        (Uint8)(a.g + (b.g - a.g) * t),
        (Uint8)(a.b + (b.b - a.b) * t),
        (Uint8)(a.a + (b.a - a.a) * t)};
}

class UI {
public:
    static constexpr int W = 1280;
    static constexpr int H = 720;

    bool init();
    void shutdown();

    void begin();
    void end();

    void drawText(const std::string& s, FontSize f, int x, int y, SDL_Color c,
                  Align al = Align::Left, bool shadow = true);
    int  textWidth(const std::string& s, FontSize f);

    void drawRoundedRect(float x, float y, float w, float h, float r,
                         SDL_Color top, SDL_Color bottom);
    void drawProgressBar(float x, float y, float w, float h, float frac);

    void drawLogo(int cx, int y, int maxH, const std::string& fallbackTitle);

private:
    struct Star {
        float x, y, size, speed, rot, rotSpeed, phase, depth;
    };
    struct TextTex {
        SDL_Texture* tex;
        int w, h;
    };

    void respawnStar(Star& s, bool initial);
    void updateStars(float dt);
    void drawBackground();
    void drawStars();
    void drawStarShape(float cx, float cy, float R, float rot,
                       SDL_Color center, SDL_Color tip, SDL_Color inner);
    TextTex* getText(const std::string& s, FontSize f);

    SDL_Window*   win_  = nullptr;
    SDL_Renderer* ren_  = nullptr;
    TTF_Font*     fonts_[4] = {nullptr, nullptr, nullptr, nullptr};
    SDL_Texture*  logo_ = nullptr;
    int           logoW_ = 0, logoH_ = 0;
    std::vector<Star> stars_;
    std::map<std::string, TextTex> cache_;
    Uint32 last_ = 0;
    float  time_ = 0.f;
};