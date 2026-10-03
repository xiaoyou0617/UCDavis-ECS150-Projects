#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <string>
#include <iostream>
#include <vector>
#define MAX_LEN 1024

/*
wgrep.cpp:
arguments: a search term and zero or more files to grep through. 
It should go through each line and see if the search term is in it; 
if so, the line should be printed, and if not, the line should be skipped.
The matching is case sensitive. 

If wgrep encounters a file that it cannot open, 
it should print "wgrep: cannot open file" and exit with status 1.
In all other cases, wgrep should exit with return code 0.
*/

void make_kmp(std::vector<int>& next, const char* pattern) {
    /*
    build the next array of the pattern
    help implement the KMP algorithm
    */
    int len = strlen(pattern);
    next.resize(len);
    if (len == 0) return;
    next[0] = 0;

    int j = 0;
    for (int i = 1; i < len; ++i) {
        while (j > 0 && pattern[i] != pattern[j]) {
            j = next[j - 1];
        }
        if (pattern[i] == pattern[j]) {
            j++;
        }
        next[i] = j;
    }
}

bool match(const char* pattern, const std::string& text) {
    /*
    implements the KMP algorithm
    */
    // for an empty search term, choose to match no lines
    if (pattern[0] == '\0') return false;

    std::vector<int> next;
    make_kmp(next, pattern);

    int n = text.size();
    int m = strlen(pattern);
    int i = 0, j = 0;
    while (i < n) {
        if (text[i] == pattern[j]) {
            i++; j++;
            if (j == m) {
                return true;
            }
        } else {
            if (j == 0) i++;
            else j = next[j - 1];
        }
    }
    return false;
}

int grep_pattern(int fd, const char* pattern) {
    std::string line;
    char buf[MAX_LEN];

    // read the file in chunks; a line may span multiple chunks
    while (true) {
        int rd = read(fd, buf, MAX_LEN - 1);
        if (rd < 0) {
            return -1;
        } else if (rd == 0) {
            // encountering EOF
            break;
        }

        for (int i = 0; i < rd; i++) {
            line.push_back(buf[i]);
            if (buf[i] == '\n') {
                // check and print a complete line immediately
                if (match(pattern, line)) {
                    write(1, line.data(), line.size());
                }
                line.clear();
            }
        }
    }

    // the final line may not end with '\n'
    if (!line.empty() && match(pattern, line)) {
        write(1, line.data(), line.size());
    }

    return 0;
}

int main(int argc, char *argv[]) {
    if (argc == 1) {
        /*
        If wgrep is passed no command-line arguments, 
        it should print "wgrep: searchterm [file ...]" and exit with status 1.
        */
        write(1, "wgrep: searchterm [file ...]\n", 29);
        exit(1);
    } else if (argc == 2) {
        /*
        If a search term, but no file, is specified, wgrep should work, 
        but instead of reading from a file, wgrep should read from standard input. 
        */
        grep_pattern(0, argv[1]);
    } else {
        for (int i = 2; i < argc; i++) {
            int fd = open(argv[i], O_RDONLY);
            if (fd < 0) {
                write(1, "wgrep: cannot open file\n", 24);
                exit(1);
            }
            grep_pattern(fd, argv[1]);
            close(fd);
        }
    }
}
