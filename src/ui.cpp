#include "ui.hpp"
#include <switch.h>
#include <SDL2/SDL_image.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>

static const float PI_F = 3.14159265358979f;

static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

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

    srand((unsigned)SDL_GetTicks());
    stars_.resize(70);
    for (auto& st : stars_) respawnStar(st, true);

    last_ = SDL_GetTicks();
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
    Uint32 now = SDL_GetTicks();
    float dt = (now - last_) / 1000.f;
    last_ = now;
    if (dt > 0.1f) dt = 0.1f;
    time_ += dt;

    updateStars(dt);

    SDL_SetRenderDrawColor(ren_, 0, 0, 0, 255);
    SDL_RenderClear(ren_);
    drawBackground();
    drawStars();
}

void UI::end() { SDL_RenderPresent(ren_); }

void UI::drawBackground() {
    SDL_Color tl{ 70,  20, 140, 255};
    SDL_Color tr{122,  44, 190, 255};
    SDL_Color bl{205,  60, 170, 255};
    SDL_Color br{255, 105, 180, 255};

    SDL_Vertex v[4];
    v[0].position = {0.f,        0.f};        v[0].color = tl;
    v[1].position = {(float)W,   0.f};        v[1].color = tr;
    v[2].position = {0.f,        (float)H};   v[2].color = bl;
    v[3].position = {(float)W,   (float)H};   v[3].color = br;
    for (auto& vv : v) vv.tex_coord = {0.f, 0.f};

    const int idx[6] = {0, 1, 2, 1, 3, 2};
    SDL_RenderGeometry(ren_, nullptr, v, 4, idx, 6);
}

void UI::respawnStar(Star& s, bool initial) {
    s.depth    = frand(0.f, 1.f);
    s.size     = 5.f + s.depth * 17.f;
    s.speed    = 35.f + s.depth * 110.f;
    s.rot      = frand(0.f, 2.f * PI_F);
    s.rotSpeed = frand(-0.8f, 0.8f);
    s.phase    = frand(0.f, 6.28f);

    if (initial) {
        s.x = frand(-40.f, W + 40.f);
        s.y = frand(-40.f, H + 40.f);
    } else if (rand() % 2) {
        s.x = frand(0.f, W + 300.f);
        s.y = -s.size * 2.f;
    } else {
        s.x = W + s.size * 2.f;
        s.y = frand(-60.f, H * 0.7f);
    }
}

void UI::updateStars(float dt) {
    for (auto& s : stars_) {
        s.x -= s.speed * 0.60f * dt;
        s.y += s.speed * dt;
        s.rot += s.rotSpeed * dt;
        if (s.y > H + 50.f || s.x < -50.f) respawnStar(s, false);
    }
}

void UI::drawStarShape(float cx, float cy, float R, float rot,
                       SDL_Color center, SDL_Color tip, SDL_Color inner) {
    const float r = R * 0.45f;
    SDL_FPoint pts[10];
    SDL_Color  cols[10];
    for (int i = 0; i < 10; i++) {
        float ang = rot + i * PI_F / 5.f - PI_F / 2.f;
        float rad = (i % 2 == 0) ? R : r;
        pts[i]  = {cx + cosf(ang) * rad, cy + sinf(ang) * rad};
        cols[i] = (i % 2 == 0) ? tip : inner;
    }
    SDL_Vertex v[30];
    for (int i = 0; i < 10; i++) {
        v[i * 3 + 0].position = {cx, cy};
        v[i * 3 + 0].color    = center;
        v[i * 3 + 1].position = pts[i];
        v[i * 3 + 1].color    = cols[i];
        v[i * 3 + 2].position = pts[(i + 1) % 10];
        v[i * 3 + 2].color    = cols[(i + 1) % 10];
    }
    for (auto& vv : v) vv.tex_coord = {0.f, 0.f};
    SDL_RenderGeometry(ren_, nullptr, v, 30, nullptr, 0);
}

void UI::drawStars() {
    for (auto& s : stars_) {
        float tw = 0.75f + 0.25f * sinf(time_ * 2.f + s.phase);
        float al = (0.28f + 0.55f * s.depth) * tw;
        Uint8 a  = (Uint8)(255.f * al);
        float t  = std::min(1.f, std::max(0.f, s.y / (float)H));

        SDL_Color tip   = lerpColor({255, 170, 225, a}, {175, 120, 255, a}, t);
        SDL_Color inner = lerpColor({255, 120, 200, a}, {130,  80, 230, a}, t);
        SDL_Color cen   = {255, 245, 255, a};

        SDL_Color gt = tip;   gt.a = a / 4;
        SDL_Color gi = inner; gi.a = a / 6;
        SDL_Color gc = cen;   gc.a = a / 3;
        drawStarShape(s.x, s.y, s.size * 1.8f, s.rot, gc, gt, gi);

        drawStarShape(s.x, s.y, s.size, s.rot, cen, tip, inner);
    }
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
    drawRoundedRect(x, y, w, h, h / 2, {20, 5, 50, 190}, {40, 10, 80, 190});
    if (frac > 0.f) {
        float fw = std::max(h, w * frac);
        drawRoundedRect(x, y, fw, h, h / 2, {255, 150, 220, 255}, {190, 110, 255, 255});
        drawRoundedRect(x + 3, y + 2, fw - 6, h * 0.4f, h * 0.2f, {255, 255, 255, 110}, {255, 255, 255, 0});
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