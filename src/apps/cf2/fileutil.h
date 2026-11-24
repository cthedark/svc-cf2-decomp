// SPDX-License-Identifier: MIT
// cf2 app: file helpers with UTF-8 paths on every OS, crash-safe writes, CRC-32.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace cf2app {

// A UTF-8 string as a path (Windows needs the wide form for non-ASCII names).
std::filesystem::path u8path(const std::string &s);
std::string u8string(const std::filesystem::path &p);

std::FILE *open_file(const std::string &path, const char *mode);
bool read_file(const std::string &path, std::vector<uint8_t> *out);

// Writes `path` so that a crash or power loss leaves either the old file or the
// new one, never a mix: the bytes go to path.tmp, which is flushed to disk and
// renamed over path (MoveFileEx with REPLACE_EXISTING|WRITE_THROUGH on Windows;
// rename + a directory fsync elsewhere).
bool write_file_atomic(const std::string &path, const void *data, size_t size, std::string *err);

uint32_t crc32(const uint8_t *data, size_t size);

// Windows window programs have no console: when started from one, write
// stdout/stderr there. Does nothing elsewhere.
void attach_parent_console();

} // namespace cf2app
