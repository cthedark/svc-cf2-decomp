// SPDX-License-Identifier: MIT
#include "fileutil.h"

#include <cerrno>
#include <cstring>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace cf2app {

fs::path u8path(const std::string &s)
{
	return fs::path(std::u8string(s.begin(), s.end()));
}

std::string u8string(const fs::path &p)
{
	const std::u8string u = p.u8string();
	return std::string(u.begin(), u.end());
}

std::FILE *open_file(const std::string &path, const char *mode)
{
#ifdef _WIN32
	std::wstring wmode(mode, mode + std::strlen(mode));
	return _wfopen(u8path(path).c_str(), wmode.c_str());
#else
	return std::fopen(path.c_str(), mode);
#endif
}

bool read_file(const std::string &path, std::vector<uint8_t> *out)
{
	std::FILE *f = open_file(path, "rb");
	if (!f)
		return false;
	out->clear();
	uint8_t buf[65536];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		out->insert(out->end(), buf, buf + n);
	const bool ok = !std::ferror(f);
	std::fclose(f);
	return ok;
}

bool write_file_atomic(const std::string &path, const void *data, size_t size, std::string *err)
{
	auto fail = [&](const std::string &what) {
		if (err)
			*err = what + ": " + path + ": " + std::strerror(errno);
		return false;
	};
	const std::string tmp = path + ".tmp";
	std::error_code ec;
	const fs::path parent = u8path(path).parent_path();
	if (!parent.empty())
		fs::create_directories(parent, ec);
	std::FILE *f = open_file(tmp, "wb");
	if (!f)
		return fail("cannot write");
	bool ok = std::fwrite(data, 1, size, f) == size && std::fflush(f) == 0;
#ifdef _WIN32
	ok = ok && _commit(_fileno(f)) == 0;
#else
	ok = ok && fsync(fileno(f)) == 0;
#endif
	ok = (std::fclose(f) == 0) && ok;
	if (!ok) {
		fail("write failed");
		fs::remove(u8path(tmp), ec);
		return false;
	}
#ifdef _WIN32
	if (!MoveFileExW(u8path(tmp).c_str(), u8path(path).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		if (err)
			*err = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
		return false;
	}
#else
	if (std::rename(tmp.c_str(), path.c_str()) != 0)
		return fail("cannot replace");
	// the rename itself must reach the disk too
	const std::string dir = parent.empty() ? std::string(".") : parent.string();
	const int fd = ::open(dir.c_str(), O_RDONLY);
	if (fd >= 0) {
		fsync(fd);
		::close(fd);
	}
#endif
	return true;
}

void attach_parent_console()
{
#ifdef _WIN32
	if (GetStdHandle(STD_ERROR_HANDLE) == nullptr && AttachConsole(ATTACH_PARENT_PROCESS)) {
		std::FILE *f = nullptr;
		f = std::freopen("CONOUT$", "w", stdout);
		f = std::freopen("CONOUT$", "w", stderr);
		(void)f;
	}
#endif
}

uint32_t crc32(const uint8_t *data, size_t size)
{
	static uint32_t table[256];
	static bool init = false;
	if (!init) {
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k)
				c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
		init = true;
	}
	uint32_t c = 0xffffffffu;
	for (size_t i = 0; i < size; ++i)
		c = table[(c ^ data[i]) & 0xff] ^ (c >> 8);
	return c ^ 0xffffffffu;
}

} // namespace cf2app
