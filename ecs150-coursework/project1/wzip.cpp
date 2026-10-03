#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <iostream>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#define MAX_LEN 1000

/*
wzip.cpp:
arguments: one or more filenames
output   : compress consecutive equal characters into 5-byte entries
           (a 4-byte count followed by the character)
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
            continue;
        } else if (ret == 0) {
            errno = EIO;
            return -1;
        } else {
            return -1;
        }
    }
    return written;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        const char *msg = "wzip: file1 [file2 ...]\n";
        write(1, msg, strlen(msg));
        exit(1);
    }

    // keep one run across read chunks and file boundaries
    char prev_ch;
    bool has_prev = false;
    uint32_t count = 0;
    char buf[MAX_LEN];

    for (int i = 1; i < argc; ++i) {
        int fd = open(argv[i], O_RDONLY);
        if (fd < 0) {
            const char *msg = "wzip: cannot open file\n";
            write(1, msg, strlen(msg));
            exit(1);
        }

        int rd;
        while ((rd = read(fd, buf, MAX_LEN)) > 0) {
            for (int j = 0; j < rd; ++j) {
                char ch = buf[j];
                if (!has_prev) {
                    prev_ch = ch;
                    count = 1;
                    has_prev = true;
                } else {
                    if (ch == prev_ch) {
                        count++;
                    } else {
                        // the character changed, so write the completed run
                        char out[5];
                        out[0] = static_cast<char>(count & 0xFF);
                        out[1] = static_cast<char>((count >> 8) & 0xFF);
                        out[2] = static_cast<char>((count >> 16) & 0xFF);
                        out[3] = static_cast<char>((count >> 24) & 0xFF);
                        out[4] = prev_ch;

                        int wt = write_all(1, out, 5);
                        if (wt < 0) {
                            const char *msg = "wzip: write failed\n";
                            write(1, msg, strlen(msg));
                            exit(1);
                        }
                        prev_ch = ch;
                        count = 1;
                    }
                }
            }
        }

        if (rd < 0) {
            const char *msg = "wzip: read failed\n";
            write(1, msg, strlen(msg));
            exit(1);
        }
        // close this file, but keep the current run for the next file
        close(fd);
    }

    // write the final run after all files have been read
    if (has_prev) {
        char out[5];
        out[0] = static_cast<char>(count & 0xFF);
        out[1] = static_cast<char>((count >> 8) & 0xFF);
        out[2] = static_cast<char>((count >> 16) & 0xFF);
        out[3] = static_cast<char>((count >> 24) & 0xFF);
        out[4] = prev_ch;

        int wt = write_all(1, out, 5);
        if (wt < 0) {
            const char *msg = "wzip: write failed\n";
            write(1, msg, strlen(msg));
            exit(1);
        }
    }

    return 0;
}
