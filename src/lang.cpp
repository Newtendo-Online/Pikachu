#include "lang.hpp"
#include <switch.h>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

std::string detectSystemLangCode() {
    std::string out = "en";
    if (R_FAILED(setInitialize())) return out;

    u64 code = 0;
    SetLanguage lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setGetSystemLanguage(&code)) &&
        R_SUCCEEDED(setMakeLanguage(code, &lang))) {
        switch (lang) {
            case SetLanguage_FR:
            case SetLanguage_FRCA:   out = "fr"; break;
            case SetLanguage_ES:
            case SetLanguage_ES419:  out = "es"; break;
            case SetLanguage_DE:     out = "de"; break;
            case SetLanguage_IT:     out = "it"; break;
            case SetLanguage_PT:
            case SetLanguage_PTBR:   out = "pt"; break;
            case SetLanguage_NL:     out = "nl"; break;
            case SetLanguage_ENUS:
            case SetLanguage_ENGB:
            default:                 out = "en"; break;
        }
    }
    setExit();
    return out;
}

bool Lang::load(const std::string& path, const std::string& code) {
    std::ifstream f(path);
    if (!f) return false;

    std::stringstream ss;
    ss << f.rdbuf();
    json root = json::parse(ss.str(), nullptr, false);
    if (root.is_discarded() || !root.is_object() || !root.contains("en")) return false;

    en_ = root["en"];
    if (root.contains(code) && root[code].is_object()) {
        cur_  = root[code];
        code_ = code;
    } else {
        cur_  = en_;
        code_ = "en";
    }
    return true;
}

std::string Lang::t(const std::string& key) const {
    if (cur_.contains(key) && cur_[key].is_string()) return cur_[key].get<std::string>();
    if (en_.contains(key)  && en_[key].is_string())  return en_[key].get<std::string>();
    return key;
}

std::string Lang::item(const std::string& key, size_t i) const {
    const json* src = nullptr;
    if (cur_.contains(key) && cur_[key].is_array() && i < cur_[key].size()) src = &cur_[key];
    else if (en_.contains(key) && en_[key].is_array() && i < en_[key].size()) src = &en_[key];
    if (!src) return "";
    return (*src)[i].get<std::string>();
}