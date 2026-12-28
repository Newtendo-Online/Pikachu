#include <switch.h>
#include <curl/curl.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>

#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

#include "config.hpp"
#include "lang.hpp"
#include "ui.hpp"
#include "updater.hpp"
#include "network.hpp"

static const SDL_Color WHITE{255, 255, 255, 255};
static Mix_Music* gBackgroundMusic = nullptr;

static bool startBackgroundMusic() {
    int inited = Mix_Init(MIX_INIT_MP3);
    if ((inited & MIX_INIT_MP3) == 0) {
        return false;
    }

    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) != 0) {
        Mix_Quit();
        return false;
    }

    const char* candidates[] = {
        "romfs:/music.mp3",
        "romfs:/background.mp3",
        "romfs:/audio/music.mp3",
        "romfs:/audio/background.mp3"
    };

    for (const char* path : candidates) {
        Mix_Music* music = Mix_LoadMUS(path);
        if (music) {
            gBackgroundMusic = music;
            Mix_VolumeMusic(MIX_MAX_VOLUME / 3);
            Mix_PlayMusic(gBackgroundMusic, -1);
            return true;
        }
    }

    Mix_CloseAudio();
    Mix_Quit();
    return false;
}

static void stopBackgroundMusic() {
    if (gBackgroundMusic) {
        Mix_HaltMusic();
        Mix_FreeMusic(gBackgroundMusic);
        gBackgroundMusic = nullptr;
    }
    Mix_CloseAudio();
    Mix_Quit();
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

static std::string fmtMB(double bytes) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f", bytes / (1024.0 * 1024.0));
    return buf;
}

static void getLocalTime(tm& out) {
    u64 posix = 0;
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_LocalSystemClock, &posix))) {
        time_t t = (time_t)posix;
        gmtime_r(&t, &out);
    } else {
        time_t t = time(nullptr);
        localtime_r(&t, &out);
    }
}

static void drawHeader(UI& ui, const Lang& lang) {
    tm t;
    getLocalTime(t);

    char hhmmss[16];
    snprintf(hhmmss, sizeof(hhmmss), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);

    std::string date = lang.t("date_format");
    date = replaceAll(date, "{wd}", lang.item("days", t.tm_wday));
    date = replaceAll(date, "{d}",  std::to_string(t.tm_mday));
    date = replaceAll(date, "{m}",  lang.item("months", t.tm_mon));
    date = replaceAll(date, "{y}",  std::to_string(t.tm_year + 1900));

    ui.drawText(hhmmss, FontSize::L, UI::W / 2, 14, WHITE, Align::Center);
    ui.drawText(date,   FontSize::S, UI::W / 2, 66, {255, 255, 255, 225}, Align::Center);

    ui.drawText(std::string("v") + APP_VERSION, FontSize::S, 28, 22, {255, 255, 255, 190});
    std::string code = lang.code();
    for (auto& ch : code) ch = (char)toupper(ch);
    ui.drawText(code, FontSize::S, UI::W - 28, 22, {255, 255, 255, 190}, Align::Right);
}

static void drawStatus(UI& ui, const Lang& lang, const std::string& msg) {
    ui.begin();
    drawHeader(ui, lang);
    ui.drawText(msg, FontSize::M, UI::W / 2, UI::H / 2 - 20, WHITE, Align::Center);
    ui.end();
}

static void drawUpdateScreen(UI& ui, const Lang& lang, const UpdateInfo& info, double now, double total) {
    ui.begin();
    drawHeader(ui, lang);

    const float px = 190, py = 190, pw = 900, ph = 330;
    ui.drawRoundedRect(px, py + 8, pw, ph, 36, {0, 0, 0, 60}, {0, 0, 0, 60});
    ui.drawRoundedRect(px, py, pw, ph, 36, {30, 8, 70, 215}, {70, 20, 110, 215});

    ui.drawText(lang.t("update_title"), FontSize::L, UI::W / 2, (int)py + 28, WHITE, Align::Center);
    ui.drawText(lang.t("installed") + " v" + APP_VERSION + "   ->   v" + info.latest,
                FontSize::M, UI::W / 2, (int)py + 96, {255, 190, 235, 255}, Align::Center);

    float frac = total > 0 ? (float)(now / total) : 0.f;
    ui.drawProgressBar(px + 60, py + 170, pw - 120, 34, frac);

    std::string mb = lang.t("mb");
    std::string line = lang.t("downloading") + "  " + fmtMB(now) + " / " +
                       (total > 0 ? fmtMB(total) : "?") + " " + mb;
    ui.drawText(line, FontSize::M, UI::W / 2, (int)py + 225, WHITE, Align::Center);

    char pct[16];
    snprintf(pct, sizeof(pct), "%d%%", (int)(frac * 100.f));
    ui.drawText(pct, FontSize::S, UI::W / 2, (int)py + 275, {255, 255, 255, 220}, Align::Center);

    ui.end();
}

struct Rect { float x, y, w, h; };

static const Rect BTN[2] = {
    {110.f, 320.f, 500.f, 230.f},   // Nintendo Online
    {670.f, 320.f, 500.f, 230.f},   // Newtendo Online
};

static void drawButton(UI& ui, const Rect& r, bool sel, float pulse,
                       SDL_Color top, SDL_Color bot,
                       const std::string& title, const std::string& sub) {
    float sc = sel ? 1.f + 0.035f * pulse : 1.f;
    float w = r.w * sc, h = r.h * sc;
    float x = r.x + (r.w - w) / 2, y = r.y + (r.h - h) / 2;
    float cx = x + w / 2;

    if (sel) {
        for (int i = 4; i >= 1; i--)
            ui.drawRoundedRect(x - i * 8, y - i * 8, w + i * 16, h + i * 16, 38 + i * 8,
                               {255, 255, 255, 18}, {255, 255, 255, 18});
        ui.drawRoundedRect(x - 4, y - 4, w + 8, h + 8, 42, {255, 255, 255, 255}, {255, 255, 255, 255});
    }
    ui.drawRoundedRect(x, y + 10, w, h, 38, {0, 0, 0, 70}, {0, 0, 0, 70}); // shadow
    ui.drawRoundedRect(x, y, w, h, 38, top, bot); // body
    ui.drawRoundedRect(x + 8, y + 8, w - 16, h * 0.45f, 30,
                       {255, 255, 255, 70}, {255, 255, 255, 4}); // highlight

    ui.drawText(title, FontSize::L, (int)cx, (int)(y + h * 0.28f), WHITE, Align::Center);
    ui.drawText(sub, FontSize::M, (int)cx, (int)(y + h * 0.60f), {255, 255, 255, 220}, Align::Center);
}

int main(int argc, char** argv) {
    std::string selfPath = (argc > 0 && argv && argv[0]) ? argv[0] : FALLBACK_NRO_PATH;

    romfsInit();
    timeInitialize();
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    Lang lang;
    lang.load("romfs:/lang.json", detectSystemLangCode());

    UI ui;
    if (!ui.init()) {
        ui.shutdown();
        curl_global_cleanup();
        socketExit();
        romfsExit();
        return 1;
    }

    startBackgroundMusic();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    bool chainload = false;

    drawStatus(ui, lang, lang.t("checking"));
    drawStatus(ui, lang, lang.t("checking"));
    UpdateInfo info = checkForUpdate();

    if (info.checked && info.available) {
        Uint32 lastDraw = 0;
        bool ok = installUpdate(info, selfPath, [&](double now, double total) {
            Uint32 t = SDL_GetTicks();
            if (t - lastDraw < 33 && now < total) return;   // 30 fps max
            lastDraw = t;
            drawUpdateScreen(ui, lang, info, now, total);
        });

        Uint32 until = SDL_GetTicks() + 2200;
        while (SDL_GetTicks() < until && appletMainLoop())
            drawStatus(ui, lang, ok ? lang.t("update_done") : lang.t("update_failed"));

        if (ok && envHasNextLoad()) {
            std::string quoted = "\"" + selfPath + "\"";
            if (R_SUCCEEDED(envSetNextLoad(selfPath.c_str(), quoted.c_str()))) chainload = true;
        }
        if (ok && !chainload) chainload = true;
    }

    int sel = 0;
    std::string toast;
    Uint32 toastUntil = 0;

    auto activate = [&](int i) {
        NetworkResult result = applyNetworkMode(i == 0 ? NetworkMode::Nintendo : NetworkMode::Newtendo);
        toast = result.message;
        toastUntil = SDL_GetTicks() + 6000;
    };

    bool running = !chainload;
    while (running && appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_FINGERDOWN) {
                float tx = ev.tfinger.x * UI::W, ty = ev.tfinger.y * UI::H;
                for (int i = 0; i < 2; i++) {
                    const Rect& r = BTN[i];
                    if (tx >= r.x && tx <= r.x + r.w && ty >= r.y && ty <= r.y + r.h) {
                        sel = i;
                        activate(i);
                    }
                }
            }
        }

        if (down & HidNpadButton_Plus) break;
        if (down & (HidNpadButton_Left  | HidNpadButton_StickLLeft))  sel = 0;
        if (down & (HidNpadButton_Right | HidNpadButton_StickLRight)) sel = 1;
        if (down & HidNpadButton_A) activate(sel);

        float pulse = 0.5f + 0.5f * sinf(SDL_GetTicks() / 280.f);

        ui.begin();
        drawHeader(ui, lang);

        ui.drawLogo(UI::W / 2, 118, 120, "Pikachu");
        ui.drawText(lang.t("subtitle"), FontSize::M, UI::W / 2, 250, {255, 255, 255, 230}, Align::Center);

        drawButton(ui, BTN[0], sel == 0, pulse,
                   {255, 85, 120, 255}, {205, 35, 110, 255},
                   "Nintendo Online", lang.t("nintendo_sub"));
        drawButton(ui, BTN[1], sel == 1, pulse,
                   {150, 95, 255, 255}, {85, 45, 205, 255},
                   "Newtendo Online", lang.t("newtendo_sub"));

        if (SDL_GetTicks() < toastUntil) {
            int tw = ui.textWidth(toast, FontSize::M) + 70;
            ui.drawRoundedRect((UI::W - tw) / 2.f, 598, (float)tw, 52, 26, {20, 5, 50, 215}, {50, 15, 90, 215});
            ui.drawText(toast, FontSize::M, UI::W / 2, 604, WHITE, Align::Center, false);
        }

        ui.drawText(lang.t("hint"), FontSize::S, UI::W / 2, 672, {255, 255, 255, 215}, Align::Center);
        ui.end();
    }

    stopBackgroundMusic();
    ui.shutdown();
    curl_global_cleanup();
    socketExit();
    timeExit();
    romfsExit();
    return 0;
}