#include <string>

class FileHandle {
    public:
        FileHandle(const std::string& path);
        FileHandle(int port);
        ~FileHandle();

        // Owns the fd: copying would double-close. Movable so the handle can be
        // stored/returned (e.g. in std::optional) without duplicating the fd.
        FileHandle(const FileHandle&) = delete;
        FileHandle& operator=(const FileHandle&) = delete;
        FileHandle(FileHandle&& other) noexcept;
        FileHandle& operator=(FileHandle&& other) noexcept;

        int get();
    private:
        int fd;
};