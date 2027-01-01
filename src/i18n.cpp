#include "i18n.h"

#include "base/file.h"
#include "base/json.h"
#include "base/paths.h"
#include "model.h"

#include "embedded_en.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <unistd.h>

namespace drop::i18n {

namespace {

std::map<std::string, std::string> gEnglish;
std::map<std::string, std::string> gLocalized;
std::string gLocale = "en";
std::vector<std::string> gLocales;

void flatten(const cutefish::base::json::Value& value, const std::string& prefix,
             std::map<std::string, std::string>& out)
{
    if (value.isObject()) {
        for (const auto& [key, child] : value.toObject()) {
            const std::string path = prefix.empty() ? key : prefix + "." + key;
            flatten(child, path, out);
        }
    } else if (value.isString()) {
        out[prefix] = value.toString();
    }
    // Arrays (about descriptions, alias generator, ...) are not needed by the app.
}

bool loadInto(const std::string& path, std::map<std::string, std::string>& out)
{
    const auto data = cutefish::base::file::read(path);
    if (!data)
        return false;
    const auto parsed = cutefish::base::json::Value::parse(*data);
    if (!parsed || !parsed->isObject())
        return false;
    out.clear();
    flatten(*parsed, "", out);
    return !out.empty();
}

std::vector<std::string> dataRoots()
{
    std::vector<std::string> roots;
    if (const char* env = std::getenv("DROP_DATA_DIR"); env && *env)
        roots.emplace_back(env);
#ifdef DROP_SOURCE_DATA_DIR
    roots.emplace_back(DROP_SOURCE_DATA_DIR);
#endif
    char exe[4096];
    const ssize_t length = ::readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (length > 0) {
        exe[length] = 0;
        const std::filesystem::path binDir = std::filesystem::path(exe).parent_path();
        roots.emplace_back((binDir / ".." / "share" / "cutefish-drop").lexically_normal().string());
        roots.emplace_back((binDir / "data").lexically_normal().string());
    }
    roots.emplace_back("/usr/share/cutefish-drop");
    roots.emplace_back("/usr/local/share/cutefish-drop");
    return roots;
}

std::string normalizeLocale(std::string tag)
{
    const size_t dot = tag.find('.');
    if (dot != std::string::npos)
        tag = tag.substr(0, dot);
    const size_t at = tag.find('@');
    if (at != std::string::npos)
        tag = tag.substr(0, at);
    std::replace(tag.begin(), tag.end(), '_', '-');
    return tag;
}

void scanLocales()
{
    gLocales.clear();
    for (const std::string& root : dataRoots()) {
        const std::filesystem::path dir = std::filesystem::path(root) / "i18n";
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec))
            continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec))
                continue;
            const std::string name = entry.path().filename().string();
            if (name.size() > 5 && name.substr(name.size() - 5) == ".json") {
                const std::string locale = name.substr(0, name.size() - 5);
                if (locale != "en" && std::find(gLocales.begin(), gLocales.end(), locale) == gLocales.end())
                    gLocales.push_back(locale);
            }
        }
    }
    std::sort(gLocales.begin(), gLocales.end());
}

std::string findLocaleFile(const std::string& locale)
{
    for (const std::string& root : dataRoots()) {
        const std::string path = root + "/i18n/" + locale + ".json";
        if (cutefish::base::file::read(path))
            return path;
    }
    return {};
}

std::string pickLocale(const std::string& requested)
{
    const std::string wanted = normalizeLocale(requested);
    if (wanted.empty())
        return "en";
    const std::string lower = toLower(wanted);
    for (const std::string& available : gLocales) {
        if (toLower(available) == lower)
            return available;
    }
    // "de-DE" -> "de"; "zh" -> first "zh-*" ("zh-CN").
    const std::string language = lower.substr(0, lower.find('-'));
    if (language == "en")
        return "en";
    for (const std::string& available : gLocales) {
        if (toLower(available) == language)
            return available;
    }
    for (const std::string& available : gLocales) {
        if (toLower(available).rfind(language + "-", 0) == 0)
            return available;
    }
    return "en";
}

std::string envLocale()
{
    for (const char* variable : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = std::getenv(variable);
        if (!value || !*value)
            continue;
        std::string text(value);
        if (variable == std::string("LANGUAGE")) {
            const size_t colon = text.find(':');
            if (colon != std::string::npos)
                text = text.substr(0, colon);
        }
        if (text == "C" || text == "POSIX" || text.empty())
            continue;
        return normalizeLocale(text);
    }
    return {};
}

std::string resolve(const std::map<std::string, std::string>& table, const std::string& key)
{
    std::string value = key;
    for (int depth = 0; depth < 6; ++depth) {
        auto it = table.find(value);
        if (it == table.end())
            return {};
        const std::string& text = it->second;
        if (text.rfind("@:", 0) == 0) {
            value = text.substr(2);
            continue;
        }
        return text;
    }
    return {};
}

std::string lookup(const std::string& key)
{
    std::string value = resolve(gLocalized, key);
    if (value.empty())
        value = resolve(gEnglish, key);
    if (value.empty())
        value = key;
    return value;
}

} // namespace

std::string format(std::string_view pattern,
                   std::initializer_list<std::pair<std::string_view, std::string_view>> args)
{
    std::string out(pattern);
    for (const auto& [name, value] : args) {
        const std::string needle = "{" + std::string(name) + "}";
        size_t position = 0;
        while ((position = out.find(needle, position)) != std::string::npos) {
            out.replace(position, needle.size(), value);
            position += value.size();
        }
    }
    return out;
}

void init(const std::string& localeOverride)
{
    gEnglish.clear();
    gLocalized.clear();
    gLocale = "en";

    const auto parsed = cutefish::base::json::Value::parse(DROP_EMBEDDED_EN_JSON);
    if (parsed && parsed->isObject())
        flatten(*parsed, "", gEnglish);

    scanLocales();
    const std::string requested = localeOverride.empty() ? envLocale() : normalizeLocale(localeOverride);
    if (!requested.empty()) {
        const std::string chosen = pickLocale(requested);
        if (chosen != "en") {
            const std::string file = findLocaleFile(chosen);
            if (!file.empty() && loadInto(file, gLocalized))
                gLocale = chosen;
        }
    }
    if (gLocale == "en")
        gLocalized.clear();
}

const std::string& locale()
{
    return gLocale;
}

std::string tr(const std::string& key)
{
    return lookup(key);
}

std::string tr(const std::string& key, std::initializer_list<std::pair<std::string_view, std::string_view>> args)
{
    return format(lookup(key), args);
}

std::string trn(const std::string& key, uint64_t n)
{
    const std::string suffix = n == 1 ? ".one" : ".other";
    std::string value = resolve(gLocalized, key + suffix);
    if (value.empty())
        value = resolve(gEnglish, key + suffix);
    if (value.empty())
        value = lookup(key);
    return format(value, {{"n", std::to_string(n)}});
}

std::vector<std::string> availableLocales()
{
    std::vector<std::string> list = gLocales;
    list.insert(list.begin(), "en");
    return list;
}

} // namespace drop::i18n
