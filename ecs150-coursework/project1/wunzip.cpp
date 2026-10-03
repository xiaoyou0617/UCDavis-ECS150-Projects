#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <string>
#include <iostream>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#define MAX_LEN 1000

/*
wunzip.cpp:
arguments: one or more compressed filenames
output   : expand each 5-byte entry (a 4-byte count and a character)
           and write the result to standard output
*/

int write_all(int fd, const char *buf, int n) {
    // keep writing until all n bytes are written or an error occurs
    if (n < 0 || (n > 0 && buf == nullptr)) {
        return -1;
    }

    const char *data = static_cast<const char *>(buf);
    int written = 0;

    while (written < n) {
        ssize_t ret = write(fd, data + written, n - written);

        if (ret > 0) {
            written += ret;
        } else if (ret == -1 && errno == EINTR) {
            continue;  // Interrupted before writing; try again.
        } else if (ret == 0) {
            errno = EIO; // Avoid an infinite loop.
            return -1;
        } else {
            return -1;
        }
    }

    return written;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        write(1, "wunzip: file1 [file2 ...]\n", 26);
        exit(1);
    }

    for (int i = 1; i < argc; i++) {
        int fd = open(argv[i], O_RDONLY);
        if (fd < 0) {
            write(1, "wunzip: cannot open file\n", 25);
            exit(1);
        }

        char buf[MAX_LEN];
        std::string window;
        // keep incomplete entries between read() calls
        while (true) {
            int rd = read(fd, buf, MAX_LEN);
            if (rd < 0) {
                write(1, "wunzip: read failed\n", 20);
                exit(1);
            } else if (rd == 0) {
                break;
            }

            for (int i = 0; i < rd; i++) {
                window.push_back(buf[i]);
                if (window.size() == 5) {
                    // decode the little-endian count; char may be signed
                    std::uint32_t dup_time =
                        std::uint32_t(static_cast<unsigned char>(window[0])) |
                        (std::uint32_t(static_cast<unsigned char>(window[1])) << 8) |
                        (std::uint32_t(static_cast<unsigned char>(window[2])) << 16) |
                        (std::uint32_t(static_cast<unsigned char>(window[3])) << 24);
                    std::string output;
                    for (std::uint32_t j = 0; j < dup_time; j++) {
                        output.push_back(window[4]);
                    }
                    int wt = write_all(1, output.data(), output.size());
                    if (wt < 0) {
                        write(1, "wunzip: write failed\n", 21);
                        exit(1);
                    }
                    window.resize(0);
                }
            }
        }
        close(fd);
    }

}
