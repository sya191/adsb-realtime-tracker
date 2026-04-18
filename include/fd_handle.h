#include <string>

class FileHandle {
    public:
        explicit FileHandle(const char* path);
        ~FileHandle();
        int get();
    private:
        int fd;
};