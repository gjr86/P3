#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <ctype.h>

#ifndef DEBUG
#define DEBUG 0
#endif

// Fork, exec, and wait for a command
static void fork_exec(const char *cmd_path, char *const argv[], int interactive) {
    pid_t pid = fork();
    if (pid == 0) {
        // Child process
        if (!interactive) {
            int fd = open("/dev/null", O_RDONLY);
            if (fd < 0) {
                perror("open /dev/null");
                exit(EXIT_FAILURE);
            }
            if (dup2(fd, STDIN_FILENO) < 0) {
                perror("dup2");
                close(fd);
                exit(EXIT_FAILURE);
            }
            close(fd);
        }

        execv(cmd_path, argv);
        perror("execv");
        exit(EXIT_FAILURE);
    } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
    } else {
        perror("fork");
    }
}

// takes a line of input, parses it into words, and executes built-in commands
static int handle_command(const char *line, int interactive) {
    if (line == NULL) return 0;

    char *line_copy = malloc(strlen(line) + 1);
    if (!line_copy) return 0;
    strcpy(line_copy, line);

    char *words[256];
    int word_count = 0;
    char *token = strtok(line_copy, " \t\r\n");
    while (token != NULL && word_count < 255) {
        words[word_count++] = token;
        token = strtok(NULL, " \t\r\n");
    }
    words[word_count] = NULL;
    if (word_count == 0) {
        free(line_copy);
        return 0;
    }

    // commands
    if (word_count > 0) {
        if (DEBUG){
            printf(" - parsed %d words:\n\t - ", word_count);
            for (int j = 0; j < word_count; j++) {
                printf("%s", words[j]);
                if (j < word_count - 1) printf(" ");
            }
            printf("\n");
        }

        if (strcmp(words[0], "echo") == 0) {
            for (int j = 1; j < word_count; j++) {
                printf("%s", words[j]);
                if (j < word_count - 1) printf(" ");
            }
            printf("\n");
        }
        else if (strcmp(words[0], "cd") == 0) {
            if (word_count < 2) {
                printf("cd: missing operand\n");
            } 
            else if( word_count > 2) {
                printf("cd: too many arguments\n");
            }
            else {
                if(chdir(words[1]) == -1) printf("cd: No such directory\n");
            }
        }
        else if (strcmp(words[0], "pwd") == 0) {
            char cwd[512];
            if (getcwd(cwd, sizeof(cwd)) != NULL) {
                printf("%s\n", cwd);
            }
            else {
                printf("pwd: error retrieving current directory\n");
            }
        }
        else if (strcmp(words[0], "exit") == 0) {
            free(line_copy);
            return 1;
        }
        else if (strcmp(words[0], "die") == 0) {
            for (int j = 1; j < word_count; j++) {
                printf("%s", words[j]);
                if (j < word_count - 1) {
                    printf(" ");
                }
            }
            if (word_count > 1) {
                printf("\n");
            }

            free(line_copy);
            return 2;
        } 
        else if (strcmp(words[0], "which") == 0) {
            // Must have exactly 1 argument
            if (word_count != 2) {
                // fail silently
                free(line_copy);
                return 1;
            }

            char *prog = words[1];

            // fail silently if it's a built-in
            const char *builtins[] = {"cd", "pwd", "exit", "die", "which"};
            for (int i = 0; i < 5; i++) {
                if (strcmp(prog, builtins[i]) == 0) {
                    free(line_copy);
                    return 1; // failure
                }
            }

            // if the argument contains a slash, treat it as a path
            if (strchr(prog, '/') != NULL) {
                if (access(prog, X_OK) == 0) {
                    printf("%s\n", prog);
                    free(line_copy);
                    return 0; // success
                } else {
                    free(line_copy);
                    return 1; // failure
                }
            }

            // search in the correct order: /usr/local/bin, /usr/bin, /bin
            char *dirs[] = {"/usr/local/bin", "/usr/bin", "/bin"};
            int found = 0;
            for (int i = 0; i < 3 && !found; i++) {
                char path[512];
                snprintf(path, sizeof(path), "%s/%s", dirs[i], prog);
                if (access(path, X_OK) == 0) {
                    printf("%s\n", path);
                    found = 1;
                }
            }

            free(line_copy);
            return found ? 0 : 1;
        }
        else {
            // look for the file
            if (strchr(words[0], '/') != NULL) { // Pathnames
                if (DEBUG) printf(" - detected pathname: %s\n", words[0]);
                
                
                int result = access(words[0], R_OK);
                if(result == -1){
                    printf("%s: file not found\n", words[0]);
                } else {
                    fork_exec(words[0], words, interactive);
                }
            } 
            else { // Barenames
                char path1[300 + sizeof("/bin/")], path2[300 + sizeof("/usr/bin/")], path3[300 + sizeof("/usr/local/bin/")];

                // Construct correct full paths without corrupting buffers
                snprintf(path1, sizeof(path1), "bin/%s", words[0]);
                snprintf(path2, sizeof(path2), "usr/bin/%s", words[0]);
                snprintf(path3, sizeof(path3), "usr/local/bin/%s", words[0]);

                // Check executability
                int result1 = access(path1, R_OK), result2 = access(path2, R_OK), result3 = access(path3, R_OK);

                if (DEBUG) {
                    if (result1 == -1) {
                        printf(" - file '%s' not found at %s\n", words[0] , path1);
                    }
                    if (result2 == -1) {
                        printf(" - file '%s' not found at %s\n", words[0] , path2);
                    }
                    if (result3 == -1) {
                        printf(" - file '%s' not found at %s\n", words[0] , path3);
                    }
                }

                char *exec_path = NULL;
                if (result1 != -1) {
                    exec_path = path1;
                } else if (result2 != -1) {
                    exec_path = path2;
                } else if (result3 != -1) {
                    exec_path = path3;
                }

                if(exec_path) {
                    fork_exec(exec_path, words, interactive);
                } else {
                    printf("%s: file not found\n", words[0]);
                }
            }
        }
    }

    free(line_copy);
    return 0;
}

int main(int argc, char *argv[]) {
    int fd;
    if(argc > 2){
        if(DEBUG) printf(" - Added too many files: %s\n", argv[2]);
        return EXIT_FAILURE;
    }
    if(argc == 1){
        // interactive mode
        fd = STDIN_FILENO;
    }
    else{
        // file mode
        char *file = argv[1];
        fd = open(file, O_RDONLY);
        if(fd == -1){
            if (DEBUG) printf(" - Error opening command file: %s\n", file);
            return EXIT_FAILURE;
        }
    }
    int interactive = isatty(fd);
    
    char read_buf[256];
    char line_buf[512];
    int line_len = 0;
    int bytes;

    if (interactive) printf("Welcome to my shell!!!!!!! :)\n");
    for (;;) {
        // print prompt before blocking read so it appears immediately
        if (interactive) {
            printf("mysh> ");
            fflush(stdout);
        }

        bytes = read(fd, read_buf, sizeof(read_buf) - 1);
        if (bytes <= 0) break;

        if (DEBUG) printf(" - got %d bytes\n", bytes);

        // accumulate into line_buf and process complete lines
        for (int i = 0; i < bytes; i++) {
            char c = read_buf[i];
            
            if (c == '\n') {
                // end of line: null-terminate and process
                line_buf[line_len] = '\0';
                
                if (DEBUG) printf(" - got line: '%s'\n", line_buf);

                int cmd_result = handle_command(line_buf, interactive);
                if (cmd_result == 1) {  // exit :)
                    if (interactive) printf("mysh: exiting\n");
                    if (fd != STDIN_FILENO) close(fd);
                    return EXIT_SUCCESS;
                }
                else if (cmd_result == 2) { // die :(
                    if (interactive) printf("mysh: exiting\n");
                    if (fd != STDIN_FILENO) close(fd);
                    return EXIT_FAILURE;
                }

                line_len = 0;  // reset for next line
            }
            else {
                // accumulate character into line buffer
                if (line_len < (int)sizeof(line_buf) - 1) {
                    line_buf[line_len++] = c;
                }
            }
        }
    }

    if (interactive) printf("mysh: exiting\n");
    if (fd != STDIN_FILENO) close(fd);
    return EXIT_SUCCESS;
}