#include "ui.hpp"
#include <switch.h>
#include <SDL2/SDL_image.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>

static const float PI_F = 3.14159265358979f;


bool UI::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) return false;
    if (TTF_Init() < 0) return false;
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);

    win_ = SDL_CreateWindow("Pikachu", 0, 0, W, H, 0);
    if (!win_) return false;
    ren_ = SDL_CreateRenderer(win_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren_) return false;

    SDL_RenderSetLogicalSize(ren_, W, H);
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);

    if (R_FAILED(plInitialize(PlServiceType_User))) return false;
    PlFontData fd;
    if (R_FAILED(plGetSharedFontByType(&fd, PlSharedFontType_Standard))) return false;

    const int sizes[4] = {22, 30, 44, 76};
    for (int i = 0; i < 4; i++) {
        fonts_[i] = TTF_OpenFontRW(SDL_RWFromMem(fd.address, fd.size), 1, sizes[i]);
        if (!fonts_[i]) return false;
    }

    SDL_Surface* s = IMG_Load("romfs:/logo.png");
    if (s) {
        logo_  = SDL_CreateTextureFromSurface(ren_, s);
        logoW_ = s->w;
        logoH_ = s->h;
        SDL_FreeSurface(s);
    }

    return true;
}

void UI::shutdown() {
    for (auto& kv : cache_) SDL_DestroyTexture(kv.second.tex);
    cache_.clear();
    if (logo_) SDL_DestroyTexture(logo_);
    for (auto* f : fonts_) if (f) TTF_CloseFont(f);
    if (ren_) SDL_DestroyRenderer(ren_);
    if (win_) SDL_DestroyWindow(win_);
    plExit();
    IMG_Quit();
    TTF_Quit();
    SDL_Quit();
}

void UI::begin() {
    SDL_SetRenderDrawColor(ren_, 20, 25, 35, 255);
    SDL_RenderClear(ren_);
    drawBackground();
}
void UI::end() { SDL_RenderPresent(ren_); }

void UI::drawBackground() {
    SDL_Color top{20, 25, 35, 255};

    SDL_Vertex v[4]{};
    v[0].position = {0.f, 0.f};       v[0].color = top;
    v[1].position = {(float)W, 0.f}; v[1].color = {34, 26, 51, 255};
    v[2].position = {0.f, (float)H}; v[2].color = {28, 38, 51, 255};
    v[3].position = {(float)W, (float)H}; v[3].color = {39, 31, 57, 255};
    const int indices[] = {0, 1, 2, 1, 3, 2};
    SDL_RenderGeometry(ren_, nullptr, v, 4, indices, 6);
}


UI::TextTex* UI::getText(const std::string& s, FontSize f) {
    std::string key = std::to_string((int)f) + "|" + s;
    auto it = cache_.find(key);
    if (it != cache_.end()) return &it->second;

    if (cache_.size() > 300) {
        for (auto& kv : cache_) SDL_DestroyTexture(kv.second.tex);
        cache_.clear();
    }

    SDL_Surface* surf = TTF_RenderUTF8_Blended(fonts_[(int)f], s.c_str(), SDL_Color{255, 255, 255, 255});
    if (!surf) return nullptr;
    TextTex t;
    t.tex = SDL_CreateTextureFromSurface(ren_, surf);
    t.w   = surf->w;
    t.h   = surf->h;
    SDL_FreeSurface(surf);
    if (!t.tex) return nullptr;
    SDL_SetTextureBlendMode(t.tex, SDL_BLENDMODE_BLEND);
    return &(cache_[key] = t);
}

int UI::textWidth(const std::string& s, FontSize f) {
    auto* t = getText(s, f);
    return t ? t->w : 0;
}

void UI::drawText(const std::string& s, FontSize f, int x, int y, SDL_Color c, Align al, bool shadow) {
    if (s.empty()) return;
    TextTex* t = getText(s, f);
    if (!t) return;

    int dx = x;
    if (al == Align::Center) dx = x - t->w / 2;
    else if (al == Align::Right) dx = x - t->w;

    SDL_Rect dst{dx, y, t->w, t->h};
    if (shadow) {
        SDL_Rect sd{dx + 2, y + 2, t->w, t->h};
        SDL_SetTextureColorMod(t->tex, 0, 0, 0);
        SDL_SetTextureAlphaMod(t->tex, (Uint8)(c.a * 0.45f));
        SDL_RenderCopy(ren_, t->tex, nullptr, &sd);
    }
    SDL_SetTextureColorMod(t->tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t->tex, c.a);
    SDL_RenderCopy(ren_, t->tex, nullptr, &dst);
}

void UI::drawRoundedRect(float x, float y, float w, float h, float r,
                         SDL_Color top, SDL_Color bottom) {
    r = std::min(r, std::min(w, h) / 2.f);
    const int seg = 8;

    struct Corner { float cx, cy, a0; };
    Corner cs[4] = {
        {x + w - r, y + r,     -90.f},
        {x + w - r, y + h - r,   0.f},
        {x + r,     y + h - r,  90.f},
        {x + r,     y + r,     180.f},
    };

    std::vector<SDL_Vertex> pts;
    pts.reserve(4 * (seg + 1));
    for (auto& c : cs) {
        for (int i = 0; i <= seg; i++) {
            float a  = (c.a0 + 90.f * i / seg) * PI_F / 180.f;
            float px = c.cx + cosf(a) * r;
            float py = c.cy + sinf(a) * r;
            SDL_Vertex v;
            v.position  = {px, py};
            v.color     = lerpColor(top, bottom, (py - y) / h);
            v.tex_coord = {0.f, 0.f};
            pts.push_back(v);
        }
    }

    SDL_Vertex center;
    center.position  = {x + w / 2.f, y + h / 2.f};
    center.color     = lerpColor(top, bottom, 0.5f);
    center.tex_coord = {0.f, 0.f};

    std::vector<SDL_Vertex> tri;
    tri.reserve(pts.size() * 3);
    for (size_t i = 0; i < pts.size(); i++) {
        tri.push_back(center);
        tri.push_back(pts[i]);
        tri.push_back(pts[(i + 1) % pts.size()]);
    }
    SDL_RenderGeometry(ren_, nullptr, tri.data(), (int)tri.size(), nullptr, 0);
}

void UI::drawProgressBar(float x, float y, float w, float h, float frac) {
    frac = std::min(1.f, std::max(0.f, frac));
    drawRoundedRect(x - 3, y - 3, w + 6, h + 6, (h + 6) / 2, {255, 255, 255, 70}, {255, 255, 255, 70});
    drawRoundedRect(x, y, w, h, h / 2, {29, 36, 49, 255}, {29, 36, 49, 255});
    if (frac > 0.f) {
        float fw = std::max(h, w * frac);
        drawRoundedRect(x, y, fw, h, h / 2, {245, 196, 74, 255}, {245, 196, 74, 255});

    }
}

void UI::drawLogo(int cx, int y, int maxH, const std::string& fallbackTitle) {
    if (logo_ && logoH_ > 0) {
        float sc = (float)maxH / logoH_;
        int w = (int)(logoW_ * sc), h = (int)(logoH_ * sc);
        SDL_Rect dst{cx - w / 2, y, w, h};
        SDL_RenderCopy(ren_, logo_, nullptr, &dst);
    } else {
        drawText(fallbackTitle, FontSize::XL, cx, y + (maxH - 90) / 2, {255, 255, 255, 255}, Align::Center);
    }
}