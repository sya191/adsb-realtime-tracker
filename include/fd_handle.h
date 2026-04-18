#include <string>

class FdHandle {
    public:
        explicit FdHandle(const char* path);
        ~FdHandle();
        int get();
    private:
        int fd;
};