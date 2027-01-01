// Translations loaded from the app's JSON locale files.
#pragma once

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace drop::i18n {

void init(const std::string& localeOverride = {});
// The locale actually loaded ("en" when English).
const std::string& locale();

std::string tr(const std::string& key);
std::string tr(const std::string& key, std::initializer_list<std::pair<std::string_view, std::string_view>> args);
std::string trn(const std::string& key, uint64_t n);

// Replaces every "{name}" in `pattern`.
std::string format(std::string_view pattern,
                   std::initializer_list<std::pair<std::string_view, std::string_view>> args);

// Locales the app ships, e.g. "de", "zh-CN".
std::vector<std::string> availableLocales();

} // namespace drop::i18n
