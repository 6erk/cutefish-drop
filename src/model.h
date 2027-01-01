// Pure helpers: names, file types, paths and formatting.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace drop {

std::string uuid();
uint64_t nowMs();
std::string randomAlias();
std::string deviceModel();

// "image", "video", "pdf", "text", "apk" or "other".
std::string fileTypeOf(const std::string& name);
// A glyph name for a file type.
std::string fileTypeGlyph(const std::string& fileType);
std::string formatSize(uint64_t bytes);
std::string formatTimestamp(uint64_t millis);
std::string formatRemaining(double seconds);

std::string trim(std::string_view text);
std::string toLower(std::string text);
bool startsWith(std::string_view text, std::string_view prefix);
bool endsWith(std::string_view text, std::string_view suffix);

// One path component that is safe on every filesystem.
std::string sanitizeComponent(const std::string& name);
// Splits a peer supplied relative name into safe components. Returns an empty
// list when the name tries to escape the destination (.. or absolute).
std::vector<std::string> sanitizeRelative(const std::string& name);

// Creates the parent directories under `destination` and returns a free path
// for `relativeName`, numbering duplicates as "name (1).ext". Empty on error.
std::string uniqueSavePath(const std::string& destination, const std::string& relativeName);

// Decodes the whole content of a small text file as UTF-8. Returns nullopt when
// the file is larger than `limit` or not valid UTF-8.
std::optional<std::string> readTextPreview(const std::string& path, uint64_t limit = 16 * 1024);
bool validUtf8(std::string_view text);

// "file:///home/a%20b.png" or a plain path to a local path.
std::string fileUrlToPath(const std::string& url);
std::string encodeQueryComponent(const std::string& text);

// Last dotted part of an IPv4 address, the whole address otherwise.
std::string visualId(const std::string& ip);
// Local non-loopback IPv4 addresses, sorted.
std::vector<std::string> localAddresses();

std::string homeDir();
std::string downloadsDir();
std::string runtimeSubdir();
bool atomicWriteFile(const std::string& path, std::string_view contents);
bool readFile(const std::string& path, std::string& out);
bool pathExists(const std::string& path);
bool pathIsDirectory(const std::string& path);
bool pathIsFile(const std::string& path);
uint64_t fileSize(const std::string& path);

// Adds a file or recursively a directory (as "folder/relative/path" names).
struct SelectionInput
{
    std::string path;
    std::string name;
    uint64_t size = 0;
    std::string type;
};
std::vector<SelectionInput> collectPath(const std::string& path);

} // namespace drop
