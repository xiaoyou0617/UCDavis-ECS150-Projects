#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <cerrno>
#include <cctype>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

#define MODE_BATCH 0
#define MODE_INTERACTIVE 1

char error_message[30] = "An error has occurred\n";
int mode = MODE_INTERACTIVE;

// External commands are searched in these directories, in order.
// The built-in 'path' command replaces this list.
std::vector<std::string> paths = {"/bin"};

typedef struct Command {
    /*
    Store one command from an input line.
    args contains the executable name and its arguments;
    redirection information is kept separately from those arguments.
    */
    std::vector<std::string> args;
    bool redirect = false;
    std::string output_file;
} Cmd;

std::vector<std::string> split(const std::string &s) {
    /*
    Split an input line into words and operator tokens.
    '&' and '>' are separate tokens even when no spaces surround them.
    */
    std::vector<std::string> tokens;
    int len= s.size();
    int i = 0;

    while (i < len) {
        while (i < len && isspace(s[i])) {
            i++;
        }
        if (i >= len) break;

        if (s[i] == '&' || s[i] == '>') {
            tokens.push_back(std::string(1, s[i]));
            ++i;
        } else {
            size_t start = i;
            while (i < len
                && !isspace(s[i])
                && s[i] != '&' 
                && s[i] != '>'
            ) {
                ++i;
            }
            tokens.push_back(s.substr(start, i - start));
        }
    }
    return tokens;
}

bool configure_command(std::vector<std::string>& args, Cmd& cmd) {
    /*
    Validate one command segment and extract its optional redirection.
    A valid '>' must follow the command arguments and have exactly
    one output filename after it.
    */
    int argc = args.size();
    // If redirection is present, '>' must be the penultimate token.
    int valid_pos = argc - 2;

    for (int i = 0; i < argc; i++) {
        if ((i != valid_pos || i == 0) && args[i] == ">") {
            return false;
        }
    }

    if (valid_pos > 0 && args[valid_pos] == ">") {
        cmd.redirect = true;
        cmd.output_file = args[argc - 1];
        // The output filename and '>' are shell syntax, not exec arguments.
        args.pop_back();
        args.pop_back();
        cmd.args = args;
    } else {
        cmd.args = args;
    }

    return true;
}

bool parse_line(
    const std::string& line,
    std::vector<Cmd>& commands
) { 
    /*
    Parse an input line into commands separated by '&'.
    Return false if any segment is invalid; otherwise publish all
    commands at once, so a partially parsed line is never executed.
    */
    commands.clear();
    std::vector<std::string> tokens = split(line);

    int token_num = tokens.size();
    std::vector<std::string> args;
    std::vector<Cmd> parsed;
    bool has_ampersand = false;

    // Accumulate one command segment until an '&' separates it from the next.
    for (int i = 0; i < token_num; i++) {
        if (tokens[i] == "&") {
            has_ampersand = true;
            // Empty segments (including a trailing '&') do nothing.
            if (!args.empty()) {
                Cmd new_cmd;
                if (!configure_command(args, new_cmd)) return false;
                parsed.push_back(new_cmd);
                args.clear();
            }
        } else {
            args.push_back(tokens[i]);
        }
    }

    // The last segment is not followed by an '&'.
    if (!args.empty()) {
        Cmd new_cmd;
        if (!configure_command(args, new_cmd)) return false;
        parsed.push_back(new_cmd);
    }

    // Built-ins change the shell itself. Our policy is to reject a line
    // that mixes a built-in with '&', rather than run it in a child.
    if (has_ampersand) {
        for (const Cmd& cmd : parsed) {
            const std::string& name = cmd.args[0];
            if (name == "exit" || name == "cd" || name == "path") {
                return false;
            }
        }
    }

    // Publish commands only after the entire line has passed validation.
    commands.swap(parsed);
    return true;
}


int main(int argc, char *argv[]) {

    /*
    Use standard input in interactive mode and the supplied file in
    batch mode. An invalid invocation or unreadable batch file is fatal.
    */
    std::ifstream batch_file;
    std::istream *input = &std::cin;
    if (argc > 2) {
        write(STDERR_FILENO, error_message, strlen(error_message)); 
        exit(1);
    } else if (argc == 2) {
        batch_file.open(argv[1]);
        if (!batch_file) {
            write(STDERR_FILENO, error_message, strlen(error_message)); 
            exit(1);
        }

        mode = MODE_BATCH;
        input = &batch_file;
    }

    /*
    Read and handle one input line per iteration. A malformed line
    reports an error but does not terminate the shell.
    */
    while (true) {
        // Only interactive mode displays the prompt.
        if (mode) {
            std::cout << "wish> ";
        }

        // getline accepts lines of arbitrary length; EOF ends the shell.
        std::string line;
        if (!std::getline(*input, line)) break;

        std::vector<Cmd> commands;
        bool b = parse_line(line, commands);
        if (!b) {
            write(STDERR_FILENO, error_message, strlen(error_message)); 
            // A bad command line does not terminate the shell.
            continue;
        }

        // Built-ins must run in the shell process, before any fork.
        if (commands.size() == 1 && commands[0].args[0] == "exit") {
            if (commands[0].args.size() == 1) break;
            else {
                write(STDERR_FILENO, error_message, strlen(error_message)); 
                continue;
            }
        }

        if (commands.size() == 1 && commands[0].args[0] == "cd") {
            if (commands[0].args.size() == 2) {
                int cd = chdir(commands[0].args[1].data());
                if (cd < 0) {
                    write(STDERR_FILENO, error_message, strlen(error_message)); 
                }
                continue;
            } else {
                write(STDERR_FILENO, error_message, strlen(error_message)); 
                continue;
            }
        }

        if (commands.size() == 1 && commands[0].args[0] == "path") {
            // Replace the search path; 'path' alone leaves it empty.
            paths.resize(0);
            for (size_t i = 1; i < commands[0].args.size(); i++) {
                paths.push_back(commands[0].args[i]);
            }
            continue;
        }

        // Start every external command before waiting so '&' is parallel.
        int cmd_num = commands.size();
        std::vector<pid_t> child_pids;

        for (int i = 0; i < cmd_num; i++) {
            pid_t pid = fork();
            if (pid < 0) {
                write(STDERR_FILENO, error_message, strlen(error_message)); 
                continue;
            } 

            if (pid == 0) {
                // execv takes C-string arguments and a final nullptr pointer.
                std::vector<char*> argv;
                for (std::string& arg : commands[i].args) {
                    argv.push_back(arg.data());
                }
                argv.push_back(nullptr);

                if (commands[i].redirect) {
                    // Create or truncate the file; umask may restrict 0666.
                    int fd = open(commands[i].output_file.data(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
                    if (fd < 0) {
                        write(STDERR_FILENO, error_message, strlen(error_message)); 
                        _exit(1);
                    }

                    // Both stdout and stderr must go to the same output file.
                    int d = dup2(fd, STDOUT_FILENO);
                    if (d < 0) {
                        write(STDERR_FILENO, error_message, strlen(error_message)); 
                        _exit(1);
                    }
                    d = dup2(fd, STDERR_FILENO);
                    if (d < 0) {
                        write(STDERR_FILENO, error_message, strlen(error_message)); 
                        _exit(1);
                    }

                    // The duplicated descriptors remain open after closing fd.
                    close(fd);
                }

                // A successful execv never returns. Try the next directory
                // only when the current candidate could not be executed.
                for (const std::string& dir : paths) {
                    std::string executable = dir + "/" + commands[i].args[0];
                    execv(executable.data(), argv.data());
                }

                // No search-path candidate worked; do not return to the shell loop.
                write(STDERR_FILENO, error_message, strlen(error_message)); 
                _exit(1);
            } else {
                // The parent records only children that were actually forked.
                child_pids.push_back(pid);
            }
            
        }

        // A SIGCHLD handler could reap children with waitpid(-1, ..., WNOHANG),
        // but these parallel commands must all finish before the next input line.
        // Waiting for recorded PIDs also avoids a handler racing with these waits.
        int status;
        for (pid_t p: child_pids) {
            int w = 0;
            do {
                w = waitpid(p, &status, 0);
            } while (w == -1 && errno == EINTR);
            // EINTR is retried above; any other wait failure is an error.
            if (w == -1) {
                write(STDERR_FILENO, error_message, strlen(error_message));
            }
        }

    }

    exit(0);

}

    
