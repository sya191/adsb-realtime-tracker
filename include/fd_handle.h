#include <string>

class FileHandle {
    public:
        FileHandle(const std::string& path);
        FileHandle(int port);
        ~FileHandle();
        int get();
    private:
        int fd;
};