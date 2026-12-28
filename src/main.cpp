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
    tm t{};
    getLocalTime(t);
    char clock[16];
    snprintf(clock, sizeof(clock), "%02d:%02d", t.tm_hour, t.tm_min);
    std::string date = lang.t("date_format");
    date = replaceAll(date, "{wd}", lang.item("days", t.tm_wday));
    date = replaceAll(date, "{d}", std::to_string(t.tm_mday));
    date = replaceAll(date, "{m}", lang.item("months", t.tm_mon));
    date = replaceAll(date, "{y}", std::to_string(t.tm_year + 1900));

    ui.drawText("Pikachu", FontSize::L, 72, 32, WHITE, Align::Left, false);
    ui.drawText(std::string("v") + APP_VERSION, FontSize::S, 73, 91,
                {153, 165, 185, 255}, Align::Left, false);
    ui.drawText(clock, FontSize::M, UI::W - 72, 34, WHITE, Align::Right, false);
    ui.drawText(date, FontSize::S, UI::W - 72, 76,
                {153, 165, 185, 255}, Align::Right, false);
    ui.drawRoundedRect(72, 132, UI::W - 144, 1, 0,
                       {53, 62, 78, 255}, {53, 62, 78, 255});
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
    ui.drawRoundedRect(px, py, pw, ph, 36, {29, 36, 49, 255}, {29, 36, 49, 255});

    ui.drawText(lang.t("update_title"), FontSize::L, UI::W / 2, (int)py + 28, WHITE, Align::Center);
    ui.drawText(lang.t("installed") + " v" + APP_VERSION + "   ->   v" + info.latest,
                FontSize::M, UI::W / 2, (int)py + 96, {245, 196, 74, 255}, Align::Center);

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
    {72.f, 300.f, 552.f, 210.f},
    {656.f, 300.f, 552.f, 210.f}
};

static void drawButton(UI& ui, const Rect& r, bool selected,
                       const std::string& title, const std::string& sub, SDL_Color accent) {
    SDL_Color border = selected ? accent : SDL_Color{52, 63, 81, 255};
    ui.drawRoundedRect(r.x, r.y, r.w, r.h, 16, border, border);
    SDL_Color fill = lerpColor({29, 36, 49, 255}, accent, selected ? 0.19f : 0.09f);
    ui.drawRoundedRect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 14, fill, fill);
    ui.drawRoundedRect(r.x + 28, r.y + 20, 42, 4, 2, accent, accent);
    ui.drawText(title, FontSize::L, (int)r.x + 28, (int)r.y + 48, WHITE, Align::Left, false);
    ui.drawText(sub, FontSize::M, (int)r.x + 28, (int)r.y + 112,
                {168, 180, 198, 255}, Align::Left, false);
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

        ui.begin();
        drawHeader(ui, lang);
        ui.drawText(lang.t("subtitle"), FontSize::L, 72, 186, WHITE, Align::Left, false);
        drawButton(ui, BTN[0], sel == 0, "Nintendo Online", lang.t("nintendo_sub"), {255, 116, 113, 255});
        drawButton(ui, BTN[1], sel == 1, "Newtendo Online", lang.t("newtendo_sub"), {168, 139, 255, 255});

        if (SDL_GetTicks() < toastUntil) {
            ui.drawText(toast, FontSize::S, 72, 550, {245, 196, 74, 255}, Align::Left, false);
        }
        ui.drawRoundedRect(72, 630, UI::W - 144, 1, 0,
                           {53, 62, 78, 255}, {53, 62, 78, 255});
        ui.drawText(lang.t("hint"), FontSize::S, 72, 650,
                    {153, 165, 185, 255}, Align::Left, false);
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