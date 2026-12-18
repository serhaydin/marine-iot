#pragma once
#include "DurableJournal.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <limits.h>
#include <errno.h>
#include <stdint.h>

namespace marineStorage {
// POSIX VFS backend. Mount an existing filesystem first. Explicit file
// creation is separate from ordinary open; no O_TRUNC or automatic format.
// Directory entry persistence on creation must be established by provisioning.
class PosixJournalFile final : public ByteStore {
public:
  PosixJournalFile() = default;
  PosixJournalFile(const PosixJournalFile&) = delete;
  PosixJournalFile& operator=(const PosixJournalFile&) = delete;
  ~PosixJournalFile() { if (fd_ >= 0) ::close(fd_); }
  bool openExisting(const char* path) { return openFile(path, O_RDWR); }
  bool createExclusive(const char* path) { return openFile(path, O_RDWR | O_CREAT | O_EXCL); }
  bool size(size_t& out) override {
    struct stat info = {};
    if (fd_ < 0 || ::fstat(fd_, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_size < 0 || uintmax_t(info.st_size) > SIZE_MAX) return false;
    out = static_cast<size_t>(info.st_size);
    return true;
  }
  bool read(size_t offset, uint8_t* out, size_t count) override {
    size_t length = 0;
    if ((!out && count) || !size(length) || offset > length || count > length - offset ||
        !seek(offset)) return false;
    while (count) {
      const size_t chunk = count > size_t(SSIZE_MAX) ? size_t(SSIZE_MAX) : count;
      const ssize_t n = ::read(fd_, out, chunk);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;
      out += n; count -= static_cast<size_t>(n);
    }
    return true;
  }
  bool append(const uint8_t* data, size_t count) override {
    size_t length = 0;
    if ((!data && count) || !size(length) || count > SIZE_MAX - length ||
        !seek(length) || !representable(length + count)) return false;
    while (count) {
      const size_t chunk = count > size_t(SSIZE_MAX) ? size_t(SSIZE_MAX) : count;
      const ssize_t n = ::write(fd_, data, chunk);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;
      data += n; count -= static_cast<size_t>(n);
    }
    return ::fsync(fd_) == 0;
  }
  bool sync() override { return fd_ >= 0 && ::fsync(fd_) == 0; }
  bool truncate(size_t length) override {
    size_t old = 0;
    return size(old) && length <= old && representable(length) &&
           ::ftruncate(fd_, static_cast<off_t>(length)) == 0 && ::fsync(fd_) == 0;
  }
private:
  static bool representable(size_t n) {
    const off_t converted = static_cast<off_t>(n);
    return converted >= 0 && uintmax_t(converted) == uintmax_t(n);
  }
  bool seek(size_t n) { return fd_ >= 0 && representable(n) && ::lseek(fd_, static_cast<off_t>(n), SEEK_SET) == static_cast<off_t>(n); }
  bool openFile(const char* path, int flags) {
    if (fd_ >= 0 || !path || !*path) return false;
    fd_ = ::open(path, flags, 0600);
    if (fd_ < 0) return false;
    size_t ignored = 0;
    if (!size(ignored) || ((flags & O_CREAT) && ::fsync(fd_) != 0)) {
      ::close(fd_); fd_ = -1; return false;
    }
    return true;
  }
  int fd_ = -1;
};
}
