#pragma once
#include <string>
#include <nlohmann/json.hpp>

std::string detectSystemLangCode();

class Lang {
public:
    bool load(const std::string& path, const std::string& code);

    std::string t(const std::string& key) const;
    std::string item(const std::string& key, size_t index) const;
    const std::string& code() const { return code_; }

private:
    nlohmann::json cur_, en_;
    std::string    code_ = "en";
};