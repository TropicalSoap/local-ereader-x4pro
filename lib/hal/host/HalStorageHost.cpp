#ifdef AURELIUS_HOST_SIM

#include <HalStorage.h>
#include <Logging.h>
#include <dirent.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <vector>

namespace {
std::string simRoot() {
  const char* env = std::getenv("AURELIUS_SIM_SD");
  if (env && env[0]) return env;
  return "sim-sd";
}

bool unsafePath(const std::string& path) {
  if (path.find('\\') != std::string::npos) return true;
  for (size_t i = 0; i < path.size(); ++i) {
    if (path.compare(i, 2, "..") == 0) {
      const bool left = i == 0 || path[i - 1] == '/';
      const bool right = i + 2 == path.size() || path[i + 2] == '/';
      if (left && right) return true;
    }
  }
  return false;
}

bool mapPath(const char* in, std::string& out) {
  if (!in) return false;
  std::string path = in[0] ? in : "/";
  if (path[0] != '/') path.insert(path.begin(), '/');
  if (unsafePath(path)) {
    LOG_ERR("SD", "Rejected path %s", in);
    return false;
  }
  out = simRoot();
  if (path != "/") out += path;
  return true;
}

bool ensureParents(const std::string& hostPath) {
  for (size_t i = 1; i < hostPath.size(); ++i) {
    if (hostPath[i] != '/') continue;
    const std::string dir = hostPath.substr(0, i);
    if (mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) return false;
  }
  return true;
}

bool isDirPath(const std::string& hostPath) {
  struct stat st{};
  return stat(hostPath.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

uint32_t fileMtime(const std::string& hostPath) {
  struct stat st{};
  if (stat(hostPath.c_str(), &st) != 0) return 0;
  return static_cast<uint32_t>(st.st_mtime);
}
}  // namespace

class HalStorage::StorageLock {
 public:
  StorageLock() { xSemaphoreTakeRecursive(HalStorage::getInstance().storageMutex, portMAX_DELAY); }
  ~StorageLock() { xSemaphoreGiveRecursive(HalStorage::getInstance().storageMutex); }
};

class HalFile::Impl {
 public:
  FILE* fp = nullptr;
  bool directory = false;
  std::string hostPath;
  std::string name;
  std::vector<std::string> entries;
  size_t entryIndex = 0;
  ~Impl() {
    if (fp) std::fclose(fp);
  }
};

HalStorage HalStorage::instance;

HalStorage::HalStorage() { storageMutex = xSemaphoreCreateRecursiveMutex(); }

bool HalStorage::begin() {
  const std::string root = simRoot();
  if (::mkdir(root.c_str(), 0755) != 0 && errno != EEXIST) {
    LOG_ERR("SD", "Cannot create %s", root.c_str());
    return false;
  }
  initialized = true;
  LOG_INF("SD", "Host folder %s", root.c_str());
  return true;
}

bool HalStorage::ready() const { return initialized; }
void HalStorage::prepareForDeepSleep() {}
bool HalStorage::beginUsbDrive() { return false; }
bool HalStorage::disconnectUsbDriveHost() { return false; }
void HalStorage::endUsbDrive() {}
UsbDriveState HalStorage::usbDriveState() const { return UsbDriveState::Unsupported; }
bool HalStorage::usbDriveHostSuspended() const { return false; }

std::vector<String> HalStorage::listFiles(const char* path, int maxFiles) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::opens;
  std::vector<String> names;
  std::string host;
  if (!mapPath(path ? path : "/", host)) return names;
  DIR* dir = opendir(host.c_str());
  if (!dir) return names;
  while (const dirent* ent = readdir(dir)) {
    if (ent->d_name[0] == '.') continue;
    if (static_cast<int>(names.size()) >= maxFiles) break;
    names.emplace_back(ent->d_name);
  }
  closedir(dir);
  return names;
}

String HalStorage::readFile(const char* path) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::opens;
  std::string host;
  if (!mapPath(path, host)) return String();
  FILE* fp = std::fopen(host.c_str(), "rb");
  if (!fp) return String();
  std::string data;
  char buf[256];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) data.append(buf, n);
  std::fclose(fp);
  return String(data);
}

bool HalStorage::readFileToStream(const char* path, Print& out, size_t chunkSize) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::opens;
  std::string host;
  if (!mapPath(path, host)) return false;
  FILE* fp = std::fopen(host.c_str(), "rb");
  if (!fp) return false;
  if (chunkSize == 0 || chunkSize > 512) chunkSize = 256;
  std::vector<uint8_t> buf(chunkSize);
  size_t n = 0;
  while ((n = std::fread(buf.data(), 1, buf.size(), fp)) > 0) out.write(buf.data(), n);
  std::fclose(fp);
  return true;
}

size_t HalStorage::readFileToBuffer(const char* path, char* buffer, size_t bufferSize, size_t maxBytes) {
  if (!buffer || bufferSize == 0) return 0;
  HalStorage::StorageLock lock;
  ++HalStorageOps::opens;
  std::string host;
  if (!mapPath(path, host)) return 0;
  FILE* fp = std::fopen(host.c_str(), "rb");
  if (!fp) return 0;
  size_t cap = bufferSize - 1;
  if (maxBytes > 0 && maxBytes < cap) cap = maxBytes;
  const size_t n = std::fread(buffer, 1, cap, fp);
  buffer[n] = '\0';
  std::fclose(fp);
  return n;
}

bool HalStorage::writeFile(const char* path, const String& content) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::opens;
  ++HalStorageOps::writes;
  std::string host;
  if (!mapPath(path, host) || !ensureParents(host)) return false;
  FILE* fp = std::fopen(host.c_str(), "wb");
  if (!fp) return false;
  const size_t n = std::fwrite(content.c_str(), 1, content.length(), fp);
  std::fclose(fp);
  return n == content.length();
}

bool HalStorage::ensureDirectoryExists(const char* path) { return mkdir(path, true); }

HalFile::HalFile() = default;
HalFile::HalFile(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}
HalFile::~HalFile() = default;
HalFile::HalFile(HalFile&&) = default;
HalFile& HalFile::operator=(HalFile&&) = default;

HalFile HalStorage::open(const char* path, oflag_t oflag) {
  HalStorage::StorageLock lock;
  auto impl = std::make_unique<HalFile::Impl>();
  if (!path || !mapPath(path, impl->hostPath)) return HalFile(std::move(impl));
  const char* slash = std::strrchr(path, '/');
  impl->name = slash ? slash + 1 : path;
  if (isDirPath(impl->hostPath)) {
    ++HalStorageOps::opens;
    impl->directory = true;
    DIR* dir = opendir(impl->hostPath.c_str());
    if (dir) {
      while (const dirent* ent = readdir(dir)) {
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
        impl->entries.emplace_back(ent->d_name);
      }
      closedir(dir);
    }
    return HalFile(std::move(impl));
  }
  const int acc = oflag & O_ACCMODE;
  ++HalStorageOps::opens;
  if (acc != O_RDONLY || (oflag & O_CREAT) != 0) ++HalStorageOps::writes;
  const bool trunc = (oflag & O_TRUNC) != 0;
  const bool append = (oflag & O_APPEND) != 0 || (oflag & O_AT_END) != 0;
  const bool creat = (oflag & O_CREAT) != 0;
  const char* mode = "rb";
  if (acc == O_WRONLY) {
    mode = append ? "ab" : "wb";
  } else if (acc == O_RDWR || creat) {
    if (trunc)
      mode = "w+b";
    else if (append)
      mode = "a+b";
    else
      mode = "r+b";
  }
  if (creat) ensureParents(impl->hostPath);
  impl->fp = std::fopen(impl->hostPath.c_str(), mode);
  if (!impl->fp && creat && std::strcmp(mode, "r+b") == 0) impl->fp = std::fopen(impl->hostPath.c_str(), "w+b");
  return HalFile(std::move(impl));
}

bool HalStorage::mkdir(const char* path, bool pFlag) {
  HalStorage::StorageLock lock;
  std::string host;
  if (!mapPath(path, host)) return false;
  if (!pFlag) return ::mkdir(host.c_str(), 0755) == 0 || errno == EEXIST;
  if (!ensureParents(host + "/")) return false;
  if (isDirPath(host)) return true;
  ++HalStorageOps::meta;
  return ::mkdir(host.c_str(), 0755) == 0 || errno == EEXIST;
}

bool HalStorage::exists(const char* path) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::stats;
  std::string host;
  if (!mapPath(path, host)) return false;
  struct stat st{};
  return stat(host.c_str(), &st) == 0;
}

bool HalStorage::remove(const char* path) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::meta;
  std::string host;
  if (!mapPath(path, host)) return false;
  return ::remove(host.c_str()) == 0;
}

bool HalStorage::rename(const char* oldPath, const char* newPath) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::meta;
  std::string from;
  std::string to;
  if (!mapPath(oldPath, from) || !mapPath(newPath, to)) return false;
  ensureParents(to);
  return ::rename(from.c_str(), to.c_str()) == 0;
}

bool HalStorage::rmdir(const char* path) {
  HalStorage::StorageLock lock;
  ++HalStorageOps::meta;
  std::string host;
  if (!mapPath(path, host)) return false;
  return ::rmdir(host.c_str()) == 0;
}

bool HalStorage::openFileForRead(const char* moduleName, const char* path, HalFile& file) {
  (void)moduleName;
  file = open(path, O_RDONLY);
  return static_cast<bool>(file);
}

bool HalStorage::openFileForRead(const char* moduleName, const std::string& path, HalFile& file) {
  return openFileForRead(moduleName, path.c_str(), file);
}
bool HalStorage::openFileForRead(const char* moduleName, const String& path, HalFile& file) {
  return openFileForRead(moduleName, path.c_str(), file);
}

bool HalStorage::openFileForWrite(const char* moduleName, const char* path, HalFile& file) {
  (void)moduleName;
  file = open(path, O_RDWR | O_CREAT | O_TRUNC);
  return static_cast<bool>(file);
}
bool HalStorage::openFileForWrite(const char* moduleName, const std::string& path, HalFile& file) {
  return openFileForWrite(moduleName, path.c_str(), file);
}
bool HalStorage::openFileForWrite(const char* moduleName, const String& path, HalFile& file) {
  return openFileForWrite(moduleName, path.c_str(), file);
}

namespace {
bool removeTree(const std::string& host) {
  if (!isDirPath(host)) return ::remove(host.c_str()) == 0;
  DIR* dir = opendir(host.c_str());
  if (!dir) return false;
  while (const dirent* ent = readdir(dir)) {
    if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
    removeTree(host + "/" + ent->d_name);
  }
  closedir(dir);
  return ::rmdir(host.c_str()) == 0;
}
}  // namespace

bool HalStorage::removeDir(const char* path) {
  HalStorage::StorageLock lock;
  std::string host;
  if (!mapPath(path, host)) return false;
  return removeTree(host);
}

void HalFile::flush() {
  HalStorage::StorageLock lock;
  if (impl && impl->fp) std::fflush(impl->fp);
}

bool HalFile::sync() {
  HalStorage::StorageLock lock;
  if (!impl || !impl->fp) return false;
  return std::fflush(impl->fp) == 0;
}

size_t HalFile::getName(char* name, size_t len) {
  HalStorage::StorageLock lock;
  if (!name || len == 0 || !impl) return 0;
  std::snprintf(name, len, "%s", impl->name.c_str());
  return std::strlen(name);
}

namespace {
size_t fileBytes(FILE* fp) {
  if (!fp) return 0;
  const long pos = std::ftell(fp);
  if (std::fseek(fp, 0, SEEK_END) != 0) return 0;
  const long end = std::ftell(fp);
  if (pos >= 0) std::fseek(fp, pos, SEEK_SET);
  return end > 0 ? static_cast<size_t>(end) : 0;
}
}  // namespace

size_t HalFile::size() { return impl && impl->fp ? fileBytes(impl->fp) : 0; }
size_t HalFile::fileSize() { return size(); }
uint64_t HalFile::fileSize64() { return size(); }

uint32_t HalFile::modificationTime() {
  HalStorage::StorageLock lock;
  return impl ? fileMtime(impl->hostPath) : 0;
}

bool HalFile::seek(size_t pos) { return seekSet(pos); }
bool HalFile::seek64(uint64_t pos) { return seekSet(static_cast<size_t>(pos)); }
bool HalFile::seekCur(int64_t offset) {
  HalStorage::StorageLock lock;
  return impl && impl->fp && std::fseek(impl->fp, static_cast<long>(offset), SEEK_CUR) == 0;
}
bool HalFile::seekSet(size_t offset) {
  HalStorage::StorageLock lock;
  if (!impl) return false;
  if (impl->directory) {
    if (offset > impl->entries.size()) return false;
    impl->entryIndex = offset;
    return true;
  }
  return impl->fp && std::fseek(impl->fp, static_cast<long>(offset), SEEK_SET) == 0;
}
int HalFile::available() const {
  if (!impl || !impl->fp) return 0;
  const long pos = std::ftell(impl->fp);
  if (std::fseek(impl->fp, 0, SEEK_END) != 0) return 0;
  const long end = std::ftell(impl->fp);
  if (pos >= 0) std::fseek(impl->fp, pos, SEEK_SET);
  return end > pos ? static_cast<int>(end - pos) : 0;
}
size_t HalFile::position() const {
  if (!impl) return 0;
  if (impl->directory) return impl->entryIndex;
  if (!impl->fp) return 0;
  const long pos = std::ftell(impl->fp);
  return pos > 0 ? static_cast<size_t>(pos) : 0;
}
int HalFile::read(void* buf, size_t count) {
  HalStorage::StorageLock lock;
  if (!impl || !impl->fp || !buf) return -1;
  return static_cast<int>(std::fread(buf, 1, count, impl->fp));
}
int HalFile::read() {
  uint8_t b = 0;
  return read(&b, 1) == 1 ? b : -1;
}
size_t HalFile::write(const uint8_t* buf, size_t count) {
  HalStorage::StorageLock lock;
  if (!impl || !impl->fp || !buf) return 0;
  return std::fwrite(buf, 1, count, impl->fp);
}
size_t HalFile::write(const void* buf, size_t count) { return write(static_cast<const uint8_t*>(buf), count); }
size_t HalFile::write(uint8_t b) { return write(&b, 1); }
bool HalFile::rename(const char* newPath) {
  HalStorage::StorageLock lock;
  std::string host;
  if (!impl || !mapPath(newPath, host)) return false;
  if (impl->fp) {
    std::fclose(impl->fp);
    impl->fp = nullptr;
  }
  if (::rename(impl->hostPath.c_str(), host.c_str()) != 0) return false;
  impl->hostPath = host;
  return true;
}
bool HalFile::isDirectory() const { return impl && impl->directory; }
void HalFile::rewindDirectory() {
  HalStorage::StorageLock lock;
  if (impl) impl->entryIndex = 0;
}
bool HalFile::close() {
  HalStorage::StorageLock lock;
  if (!impl) return false;
  if (impl->fp) {
    std::fclose(impl->fp);
    impl->fp = nullptr;
  }
  impl->directory = false;
  return true;
}
HalFile HalFile::openNextFile() {
  HalStorage::StorageLock lock;
  if (!impl || !impl->directory || impl->entryIndex >= impl->entries.size()) return HalFile();
  const std::string& name = impl->entries[impl->entryIndex++];
  const std::string root = simRoot();
  std::string child =
      impl->hostPath == root ? std::string("/") + name : impl->hostPath.substr(root.size()) + "/" + name;
  return Storage.open(child.c_str(), O_RDONLY);
}
bool HalFile::isOpen() const { return impl && (impl->fp != nullptr || impl->directory); }
HalFile::operator bool() const { return isOpen(); }

#endif
