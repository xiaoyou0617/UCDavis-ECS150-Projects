#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <iostream>
#define MAX_LEN 1024

/*
wcat.cpp:
arguments: arbitary number of filenames
output   : print out the contents of these files
*/

int main(int argc, char *argv[]) {
    
    for (int i = 1; i < argc; i++) {
        int fd = open(argv[i], O_RDONLY);

        if (fd < 0) {
            // indicates an error with reading
            // can be inferred from project1/initial-utilities/wcat/tests/6.out
            // that the error message "wcat: cannot open file" is printed through stdout
            write(1, "wcat: cannot open file\n", 23);

            // can be inferred from project1/initial-utilities/wcat/tests/6.rc
            // that a failed read should exit with value 1
            // and that no further reading should be carried out
            exit(1);
        }

        // if read() succeeded, copy its contents to buf and then print out its contents
        // read MAX_LEN bytes each time until it reaches EOF
        char buf[MAX_LEN] = {0};
        while (true) {
            int rd = read(fd, buf, MAX_LEN - 1);
            if (rd == 0) {
                // read() returns with value 0 if it encounters EOF
                break;
            } else if (rd < 0) {
                // read() fails due to unexpected events
                write(1, "wcat: cannot open file\n", 23);
                exit(1);
            } else {
                write(1, buf, rd);
            }
        }
        close(fd);
    }

    // all files are read and printed successfully
    // return with exit code 0
    exit(0);
}