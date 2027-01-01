#include "model.h"

#include "base/file.h"
#include "base/paths.h"
#include "base/uuid.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <random>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace drop {

static std::mt19937& rng()
{
    static std::mt19937 engine(std::random_device{}());
    return engine;
}

std::string uuid()
{
    return cutefish::base::Uuid::generate().toString();
}

uint64_t nowMs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

std::string randomAlias()
{
    static const char* adjectives[] = {
        "Adorable", "Beautiful", "Big", "Bright", "Clean", "Clever", "Cool", "Cute", "Cunning", "Determined",
        "Energetic", "Efficient", "Fantastic", "Fast", "Fine", "Fresh", "Good", "Gorgeous", "Great", "Handsome",
        "Hot", "Kind", "Lovely", "Mystic", "Neat", "Nice", "Patient", "Pretty", "Powerful", "Rich", "Secret",
        "Smart", "Solid", "Special", "Strategic", "Strong", "Tidy", "Wise",
    };
    static const char* fruits[] = {
        "Apple", "Avocado", "Banana", "Blackberry", "Blueberry", "Broccoli", "Carrot", "Cherry", "Coconut",
        "Grape", "Lemon", "Lettuce", "Mango", "Melon", "Mushroom", "Onion", "Orange", "Papaya", "Peach", "Pear",
        "Pineapple", "Potato", "Pumpkin", "Raspberry", "Strawberry", "Tomato", "Watermelon",
    };
    std::uniform_int_distribution<size_t> a(0, std::size(adjectives) - 1);
    std::uniform_int_distribution<size_t> f(0, std::size(fruits) - 1);
    return std::string(adjectives[a(rng())]) + " " + fruits[f(rng())];
}

std::string deviceModel()
{
    return "Linux";
}

std::string toLower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}

std::string trim(std::string_view text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return std::string(text.substr(begin, end - begin));
}

bool startsWith(std::string_view text, std::string_view prefix)
{
    return text.size() >= prefix.size() && text.substr(0, prefix.size()) == prefix;
}

bool endsWith(std::string_view text, std::string_view suffix)
{
    return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

std::string fileTypeOf(const std::string& name)
{
    const size_t slash = name.find_last_of('/');
    const std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    if (dot == std::string::npos)
        return "other";
    const std::string ext = toLower(base.substr(dot + 1));
    static const char* images[] = {"jpg", "jpeg", "png", "gif", "bmp", "webp", "svg", "heic", "heif", "tiff", "tif", "ico"};
    static const char* videos[] = {"mp4", "mkv", "mov", "avi", "webm", "m4v", "flv", "wmv", "3gp", "mpg", "mpeg"};
    static const char* texts[] = {"txt", "md", "log", "csv", "json", "xml", "yaml", "yml", "ini", "conf", "tsv"};
    for (const char* e : images)
        if (ext == e)
            return "image";
    for (const char* e : videos)
        if (ext == e)
            return "video";
    for (const char* e : texts)
        if (ext == e)
            return "text";
    if (ext == "pdf")
        return "pdf";
    if (ext == "apk")
        return "apk";
    return "other";
}

std::string fileTypeGlyph(const std::string& fileType)
{
    if (fileType == "image")
        return "image";
    if (fileType == "text")
        return "drop-text";
    if (fileType == "video")
        return "drop-video";
    if (fileType == "pdf")
        return "drop-pdf";
    if (fileType == "apk")
        return "drop-app";
    return "drop-file";
}

std::string formatSize(uint64_t bytes)
{
    if (bytes < 1024)
        return std::to_string(bytes) + " B";
    static const char* units[] = {"KB", "MB", "GB", "TB"};
    double value = double(bytes);
    int unit = -1;
    do {
        value /= 1024.0;
        ++unit;
    } while (value >= 1024.0 && unit < 3);
    char buffer[32];
    if (value >= 100)
        std::snprintf(buffer, sizeof buffer, "%.0f %s", value, units[unit]);
    else if (value >= 10)
        std::snprintf(buffer, sizeof buffer, "%.1f %s", value, units[unit]);
    else
        std::snprintf(buffer, sizeof buffer, "%.2f %s", value, units[unit]);
    std::string out(buffer);
    // Trim trailing zeros of "1.50 MB" -> "1.5 MB".
    if (out.find('.') != std::string::npos) {
        const size_t space = out.find(' ');
        size_t end = space;
        while (end > 0 && out[end - 1] == '0')
            --end;
        if (end > 0 && out[end - 1] == '.')
            --end;
        out = out.substr(0, end) + out.substr(space);
    }
    return out;
}

std::string formatTimestamp(uint64_t millis)
{
    const time_t seconds = time_t(millis / 1000);
    struct tm local {};
    localtime_r(&seconds, &local);
    char buffer[64];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d %H:%M", &local);
    return buffer;
}

std::string formatRemaining(double seconds)
{
    if (seconds < 0 || seconds > 86400 * 9)
        return "--:--";
    const int total = int(seconds + 0.5);
    const int minutes = total / 60;
    const int secs = total % 60;
    char buffer[32];
    if (minutes >= 60)
        std::snprintf(buffer, sizeof buffer, "%d:%02d:%02d", minutes / 60, minutes % 60, secs);
    else
        std::snprintf(buffer, sizeof buffer, "%d:%02d", minutes, secs);
    return buffer;
}

std::string sanitizeComponent(const std::string& name)
{
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7f)
            continue;
        switch (c) {
        case '/':
        case '\\':
        case ':':
        case '*':
        case '?':
        case '"':
        case '<':
        case '>':
        case '|':
            out.push_back('_');
            break;
        default:
            out.push_back(char(c));
            break;
        }
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' '))
        out.pop_back();
    while (!out.empty() && out.front() == ' ')
        out.erase(out.begin());
    if (out.empty() || out == "." || out == "..")
        out = "file";
    return out;
}

std::vector<std::string> sanitizeRelative(const std::string& name)
{
    if (!name.empty() && name.front() == '/')
        return {};
    std::vector<std::string> components;
    size_t start = 0;
    while (start <= name.size()) {
        size_t slash = name.find('/', start);
        const std::string part = name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part == "..")
            return {};
        if (!part.empty() && part != "." && part != "..")
            components.push_back(sanitizeComponent(part));
        if (slash == std::string::npos)
            break;
        start = slash + 1;
    }
    if (components.empty())
        components.push_back("file");
    return components;
}

static bool existsNoFollow(const fs::path& path)
{
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(path, ec);
    return !ec && status.type() != fs::file_type::not_found;
}

std::string uniqueSavePath(const std::string& destination, const std::string& relativeName)
{
    std::vector<std::string> components = sanitizeRelative(relativeName);
    if (components.empty())
        return {};
    fs::path dir = fs::path(destination);
    for (size_t i = 0; i + 1 < components.size(); ++i)
        dir /= components[i];
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
        return {};
    const std::string fileName = components.back();
    const size_t dot = fileName.find_last_of('.');
    const std::string stem = dot == std::string::npos || dot == 0 ? fileName : fileName.substr(0, dot);
    const std::string ext = dot == std::string::npos || dot == 0 ? std::string() : fileName.substr(dot);
    fs::path candidate = dir / fileName;
    int counter = 1;
    while (existsNoFollow(candidate)) {
        candidate = dir / (stem + " (" + std::to_string(counter) + ")" + ext);
        ++counter;
    }
    return candidate.string();
}

bool validUtf8(std::string_view text)
{
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        int length = 0;
        uint32_t code = 0;
        if ((c & 0xE0) == 0xC0) {
            length = 2;
            code = c & 0x1F;
        } else if ((c & 0xF0) == 0xE0) {
            length = 3;
            code = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            length = 4;
            code = c & 0x07;
        } else {
            return false;
        }
        if (i + length > text.size())
            return false;
        for (int k = 1; k < length; ++k) {
            const unsigned char cc = static_cast<unsigned char>(text[i + k]);
            if ((cc & 0xC0) != 0x80)
                return false;
            code = (code << 6) | (cc & 0x3F);
        }
        if ((length == 2 && code < 0x80) || (length == 3 && code < 0x800) || (length == 4 && code < 0x10000))
            return false;
        if (code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
            return false;
        i += length;
    }
    return true;
}

std::optional<std::string> readTextPreview(const std::string& path, uint64_t limit)
{
    std::error_code ec;
    const uint64_t size = fs::file_size(path, ec);
    if (ec || size > limit)
        return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return std::nullopt;
    std::string content(size, '\0');
    if (size > 0) {
        file.read(content.data(), std::streamsize(size));
        if (size_t(file.gcount()) != size)
            return std::nullopt;
    }
    if (!validUtf8(content))
        return std::nullopt;
    return content;
}

static std::string urlDecode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1]))
            && std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            const std::string hex = text.substr(i + 1, 2);
            out.push_back(char(std::strtol(hex.c_str(), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

std::string fileUrlToPath(const std::string& url)
{
    if (startsWith(url, "file://")) {
        std::string rest = url.substr(7);
        const size_t slash = rest.find('/');
        if (slash == std::string::npos)
            return {};
        const std::string host = rest.substr(0, slash);
        if (!host.empty() && host != "localhost")
            return {};
        rest = rest.substr(slash);
        // Strip query and fragment.
        const size_t cut = rest.find_first_of("?#");
        if (cut != std::string::npos)
            rest = rest.substr(0, cut);
        return urlDecode(rest);
    }
    if (startsWith(url, "file:"))
        return urlDecode(url.substr(5));
    if (url.find("://") != std::string::npos)
        return {};
    return url;
}

std::string encodeQueryComponent(const std::string& text)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(char(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

std::string visualId(const std::string& ip)
{
    const size_t dot = ip.find_last_of('.');
    if (dot != std::string::npos)
        return ip.substr(dot + 1);
    return ip;
}

std::vector<std::string> localAddresses()
{
    // The old app shows and lists IPv4 addresses only (the short visual IDs
    // come from the last octet; IPv6 gave unreadable fragments).
    std::vector<std::string> v4;
    struct ifaddrs* list = nullptr;
    if (getifaddrs(&list) == 0) {
        for (struct ifaddrs* item = list; item; item = item->ifa_next) {
            if (!item->ifa_addr || !(item->ifa_flags & IFF_UP) || (item->ifa_flags & IFF_LOOPBACK))
                continue;
            char buffer[INET_ADDRSTRLEN] = {};
            if (item->ifa_addr->sa_family == AF_INET) {
                auto* addr = reinterpret_cast<struct sockaddr_in*>(item->ifa_addr);
                if (inet_ntop(AF_INET, &addr->sin_addr, buffer, sizeof buffer))
                    v4.emplace_back(buffer);
            }
        }
        freeifaddrs(list);
    }
    std::sort(v4.begin(), v4.end());
    v4.erase(std::unique(v4.begin(), v4.end()), v4.end());
    return v4;
}

std::string homeDir()
{
    const std::string home = cutefish::base::paths::home();
    if (!home.empty())
        return home;
    const char* env = std::getenv("HOME");
    return env ? env : "/tmp";
}

std::string downloadsDir()
{
    std::string dir = cutefish::base::paths::userDirectory(cutefish::base::paths::UserDirectory::Downloads);
    if (dir.empty())
        dir = homeDir() + "/Downloads";
    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        const std::string home = homeDir();
        if (fs::exists(home, ec))
            return home;
    }
    return dir;
}

std::string runtimeSubdir()
{
    std::error_code ec;
    if (const char* overrideDir = std::getenv("DROP_RUNTIME_DIR"); overrideDir && *overrideDir) {
        const std::string dir = std::string(overrideDir);
        fs::create_directories(dir, ec);
        if (!ec || fs::is_directory(dir))
            return dir;
    }
    std::string base = cutefish::base::paths::runtimeDirectory();
    if (base.empty())
        base = "/tmp";
    std::string dir = base + "/cutefish-drop";
    fs::create_directories(dir, ec);
    if (!ec || fs::is_directory(dir))
        return dir;
    dir = "/tmp/cutefish-drop-" + std::to_string(getuid());
    fs::create_directories(dir, ec);
    return dir;
}

bool atomicWriteFile(const std::string& path, std::string_view contents)
{
    return cutefish::base::file::writeAtomically(path, contents);
}

bool readFile(const std::string& path, std::string& out)
{
    const auto data = cutefish::base::file::read(path);
    if (!data)
        return false;
    out = *data;
    return true;
}

bool pathExists(const std::string& path)
{
    struct stat st {};
    return ::lstat(path.c_str(), &st) == 0;
}

bool pathIsDirectory(const std::string& path)
{
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool pathIsFile(const std::string& path)
{
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

uint64_t fileSize(const std::string& path)
{
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0)
        return 0;
    return uint64_t(st.st_size);
}

std::vector<SelectionInput> collectPath(const std::string& path)
{
    std::vector<SelectionInput> out;
    std::error_code ec;
    if (pathIsFile(path)) {
        const std::string name = fs::path(path).filename().string();
        out.push_back({path, name, fileSize(path), fileTypeOf(name)});
        return out;
    }
    if (!pathIsDirectory(path))
        return out;
    const fs::path root(path);
    const std::string folder = root.filename().string().empty() ? "folder" : root.filename().string();
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    if (ec)
        return out;
    for (const auto& entry : it) {
        if (!entry.is_regular_file(ec) || ec)
            continue;
        const fs::path relative = fs::relative(entry.path(), root, ec);
        if (ec)
            continue;
        const std::string name = folder + "/" + relative.generic_string();
        std::error_code size_ec;
        const uint64_t size = entry.file_size(size_ec);
        out.push_back({entry.path().string(), name, size_ec ? 0 : size, fileTypeOf(name)});
    }
    std::sort(out.begin(), out.end(), [](const SelectionInput& a, const SelectionInput& b) { return a.name < b.name; });
    return out;
}

} // namespace drop
