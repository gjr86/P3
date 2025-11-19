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

#ifndef TEST
#define TEST 0
#endif

// Execute a command with given argv, redirections, and optional pipe fds.
static int fork_exec(const char *cmd_path, char *const argv[], int interactive, int in_fd, int out_fd, const char *redir_in, const char *redir_out) {
    pid_t pid = fork();
    if (pid == 0) {
        // Child process
        if (!interactive && in_fd == -1 && redir_in == NULL) {
            int fd = open("/dev/null", O_RDONLY);
            if (fd < 0) { printf("open /dev/null"); exit(1); }
            dup2(fd, STDIN_FILENO);
            close(fd);
        }

        // Pipeline input
        if (in_fd != -1) {
            dup2(in_fd, STDIN_FILENO);
        }

        // Pipeline output
        if (out_fd != -1) {
            dup2(out_fd, STDOUT_FILENO);
        }

        // Input redirection
        if (redir_in) {
            int fd = open(redir_in, O_RDONLY);
            if (fd < 0) { printf("%s\n", redir_in); exit(1); }
            dup2(fd, STDIN_FILENO);
            close(fd);
        }

        // Output redirection
        if (redir_out) {
            int fd = open(redir_out, O_WRONLY | O_CREAT | O_TRUNC, 0640);
            if (fd < 0) { printf("%s\n", redir_out); exit(1); }
            dup2(fd, STDOUT_FILENO);
            close(fd);
        }

        // Close unused pipe FDs
        if (in_fd > 2) close(in_fd);
        if (out_fd > 2) close(out_fd);

        execv(cmd_path, argv);
        printf("execv");
        exit(1);

    } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        return 1;
    } else {
        printf("fork");
        return 1;
    }
}

static int handle_command(const char *line, int interactive) {
    static int last_status = 0;

    if (!line) return 0;

    char *buf = strdup(line);
    if (!buf) return 0;

    // Strip comments
    for (int i = 0; buf[i]; i++) {
        if (buf[i] == '#') { buf[i] = '\0'; break; }
    }

    // Tokenize
    char *tokv[256];
    int tokc = 0;
    char *t = strtok(buf, " \t\r\n");
    while (t && tokc < 255) {
        tokv[tokc++] = t;
        t = strtok(NULL, " \t\r\n");
    }
    tokv[tokc] = NULL;

    if (tokc == 0) { free(buf); return 0; }

    // Handle leading conditionals
    int start = 0;
    int should_run = 1;

    if (strcmp(tokv[0], "and") == 0) {
        should_run = (last_status == 0);
        start = 1;
    } else if (strcmp(tokv[0], "or") == 0) {
        should_run = (last_status != 0);
        start = 1;
    }

    if (!should_run) {
        free(buf);
        return 0;
    }

    // Parse pipeline segments
    char *argvs[32][64];
    int argc[32];
    char *r_in[32];
    char *r_out[32];

    memset(argc, 0, sizeof(argc));
    memset(r_in, 0, sizeof(r_in));
    memset(r_out, 0, sizeof(r_out));

    int seg = 0;
    int last_was_pipe = 0;

    for (int i = start; i < tokc; i++) {
        if (strcmp(tokv[i], "|") == 0) {
            if (argc[seg] == 0) {
                fprintf(stderr, "syntax error: empty pipeline segment\n");
                free(buf);
                last_status = 1;
                return 0;
            }
            argvs[seg][argc[seg]] = NULL;
            seg++;
            last_was_pipe = 1;
            continue;
        }

        // Check invalid 'and'/'or' after pipe
        if (strcmp(tokv[i], "and") == 0 || strcmp(tokv[i], "or") == 0) {
            if (i == start) { // first token
                fprintf(stderr, "syntax error: conditional cannot be first\n");
                free(buf);
                last_status = 1;
                return 0;
            }
            if (last_was_pipe) {
                fprintf(stderr, "syntax error: conditional after pipe\n");
                free(buf);
                last_status = 1;
                return 0;
            }
        }

        if (strcmp(tokv[i], "<") == 0 || strcmp(tokv[i], ">") == 0) {
            // just store file name for now; check validity after loop
            char **redir_array = (tokv[i][0] == '<') ? r_in : r_out;
            if (i+1 >= tokc) {
                fprintf(stderr, "syntax error: missing file after '%s'\n", tokv[i]);
                free(buf);
                last_status = 1;
                return 0;
            }
            redir_array[seg] = tokv[++i];
            last_was_pipe = 0;
            continue;
        }

        argvs[seg][argc[seg]++] = tokv[i];
        last_was_pipe = 0;
    }

    // finalize last segment
    argvs[seg][argc[seg]] = NULL;
    int total_segs = seg + 1;

    // check that redirections are only on last segment
    for (int i = 0; i < total_segs; i++) {
        if (r_in[i] && i != total_segs-1) {
            fprintf(stderr,"syntax error: input redirection only allowed on last segment\n");
            free(buf); last_status=1; return 0;
        }
        if (r_out[i] && i != total_segs-1) {
            fprintf(stderr,"syntax error: output redirection only allowed on last segment\n");
            free(buf); last_status=1; return 0;
        }
    }

    // Built-ins for single segment
    if (total_segs == 1) {
        char *cmd = argvs[0][0];

        if (strcmp(cmd, "echo") == 0) {
            int saved_stdout = -1;
            if (r_out[0]) {
                saved_stdout = dup(STDOUT_FILENO);
                int fd = open(r_out[0], O_WRONLY|O_CREAT|O_TRUNC, 0640);
                if (fd < 0) { printf("%s\n", r_out[0]); free(buf); last_status=1; return 0; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }

            for (int i = 1; i < argc[0]; i++) {
                printf("%s", argvs[0][i]);
                if (i + 1 < argc[0]) printf(" ");
            }
            printf("\n");

            if (saved_stdout != -1) {
                dup2(saved_stdout, STDOUT_FILENO);
                close(saved_stdout);
            }

            last_status = 0;
            free(buf);
            return 0;
        }

        if (strcmp(cmd, "cd") == 0) {
            if (argc[0] != 2 || chdir(argvs[0][1]) != 0) {
                fprintf(stderr, "cd: No such directory\n");
                last_status = 1;
            } else last_status = 0;

            free(buf);
            return 0;
        }

        if (strcmp(cmd, "pwd") == 0) {
            int saved_stdout = -1;
            if (r_out[0]) {
                saved_stdout = dup(STDOUT_FILENO);
                int fd = open(r_out[0], O_WRONLY|O_CREAT|O_TRUNC, 0640);
                if (fd < 0) { printf("%s\n", r_out[0]); free(buf); last_status=1; return 0; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }

            char cwd[512];
            if (getcwd(cwd,sizeof(cwd))) printf("%s\n",cwd);

            if (saved_stdout != -1) {
                dup2(saved_stdout, STDOUT_FILENO);
                close(saved_stdout);
            }

            last_status = 0;
            free(buf);
            return 0;
        }

        if (strcmp(cmd, "which") == 0) {
            if (argc[0] != 2) {
                last_status = 1;
                free(buf);
                return 0;
            }

            char *prog = argvs[0][1];
            const char *builtins[] = { "cd","pwd","which","exit","die" };
            for (int i = 0; i < 5;i++) {
                if (strcmp(prog,builtins[i]) == 0) {
                    last_status = 1;
                    free(buf);
                    return 0;
                }
            }

            int saved_stdout = -1;
            if (r_out[0]) {
                saved_stdout = dup(STDOUT_FILENO);
                int fd = open(r_out[0], O_WRONLY|O_CREAT|O_TRUNC, 0640);
                if (fd < 0) { printf("%s\n", r_out[0]); free(buf); last_status=1; return 0; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }

            if (strchr(prog,'/')) {
                if (access(prog,X_OK)==0) { printf("%s\n",prog); last_status=0; }
                else last_status=1;
            } else {
                const char *dirs[] = {"/usr/local/bin","/usr/bin","/bin"};
                int found = 0;
                char p[512];
                for (int i=0;i<3;i++) {
                    snprintf(p,sizeof(p),"%s/%s",dirs[i],prog);
                    if (access(p,X_OK)==0) { printf("%s\n",p); found=1; break; }
                }
                last_status = found ? 0 : 1;
            }

            if (saved_stdout != -1) {
                dup2(saved_stdout, STDOUT_FILENO);
                close(saved_stdout);
            }

            free(buf);
            return 0;
        }

        if (strcmp(cmd, "exit") == 0) {
            free(buf);
            return 1;
        }

        if (strcmp(cmd, "die") == 0) {
            int saved_stdout = -1;
            if (r_out[0]) {
                saved_stdout = dup(STDOUT_FILENO);
                int fd = open(r_out[0], O_WRONLY|O_CREAT|O_TRUNC, 0640);
                if (fd < 0) { printf("%s\n", r_out[0]); free(buf); last_status=1; return 0; }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }

            for (int i=1;i<argc[0];i++)
                printf("%s%s", argvs[0][i], (i+1<argc[0]?" ":""));
            if (argc[0] > 1) printf("\n");

            if (saved_stdout != -1) {
                dup2(saved_stdout, STDOUT_FILENO);
                close(saved_stdout);
            }

            free(buf);
            return 2;
        }
    }

    // Execute pipeline
    int pipefd[32][2];
    for (int i = 0; i < total_segs - 1; i++) {
        if (pipe(pipefd[i]) < 0) {
            printf("pipe");
            free(buf);
            last_status = 1;
            return 0;
        }
    }

    last_status = 0;

    for (int i = 0; i < total_segs; i++) {
        int in_fd  = (i == 0 ? -1 : pipefd[i-1][0]);
        int out_fd = (i == total_segs-1 ? -1 : pipefd[i][1]);

        char *cmd = argvs[i][0];

        int builtin =
            strcmp(cmd,"cd")==0 ||
            strcmp(cmd,"pwd")==0 ||
            strcmp(cmd,"which")==0 ||
            strcmp(cmd,"exit")==0 ||
            strcmp(cmd,"die")==0;

        if (builtin && total_segs > 1) {
            pid_t pid = fork();
            if (pid == 0) {
                // redirect stdin for first segment or pipeline
                if (!interactive && in_fd == -1) {
                    int fd = open("/dev/null", O_RDONLY);
                    if (fd < 0) { perror("/dev/null"); exit(1); }
                    dup2(fd, STDIN_FILENO);
                    close(fd);
                }
                if (in_fd  != -1) dup2(in_fd, STDIN_FILENO);
                if (out_fd != -1) dup2(out_fd, STDOUT_FILENO);

                if (i == total_segs - 1 && r_out[i]) {
                    int fd = open(r_out[i], O_WRONLY|O_CREAT|O_TRUNC, 0640);
                    if (fd < 0) { printf("%s\n", r_out[i]); exit(1); }
                    dup2(fd, STDOUT_FILENO);
                    close(fd);
                }

                // built-in commands
                if (strcmp(cmd,"pwd")==0) {
                    char cwd[512];
                    if (getcwd(cwd,sizeof(cwd))) printf("%s\n",cwd);
                    exit(0);
                }

                if (strcmp(cmd,"which")==0) {
                    if (argc[i] != 2) exit(1);
                    char *prog = argvs[i][1];

                    if (!strcmp(prog,"cd") || !strcmp(prog,"pwd") || !strcmp(prog,"which") ||
                        !strcmp(prog,"exit") || !strcmp(prog,"die"))
                        exit(1);

                    char pbuf[512];
                    if (strchr(prog,'/')) {
                        if (access(prog,X_OK)==0) { printf("%s\n",prog); exit(0); }
                        exit(1);
                    }
                    const char *dirs[]={"/usr/local/bin","/usr/bin","/bin"};
                    for (int d=0; d<3; d++) {
                        snprintf(pbuf,sizeof(pbuf),"%s/%s",dirs[d],prog);
                        if (access(pbuf,X_OK)==0) { printf("%s\n",pbuf); exit(0); }
                    }
                    exit(1);
                }

                if (strcmp(cmd,"exit")==0) exit(0);

                if (strcmp(cmd,"die")==0) {
                    for (int a=1;a<argc[i];a++)
                        printf("%s%s",argvs[i][a],(a+1<argc[i]?" ":""));
                    if (argc[i] > 1) printf("\n");
                    exit(2);
                }

                exit(1);
            }
            else {
                int st;
                waitpid(pid,&st,0);
                if (WIFEXITED(st)) {
                    int code = WEXITSTATUS(st);
                    if (!strcmp(cmd,"die") && code == 2)
                        return 2;
                    last_status = (code == 0 ? 0  : 1);
                }
                continue;
            }
        }

        char path[512];
        char *execp = NULL;

        if (strchr(cmd,'/')) {
            if (access(cmd,X_OK)==0) execp = cmd;
        } else {
            const char *dirs[]={"/usr/local/bin","/usr/bin","/bin"};
            for (int d=0;d<3;d++) {
                snprintf(path,sizeof(path),"%s/%s",dirs[d],cmd);
                if (access(path,X_OK)==0) {
                    execp = path;
                    break;
                }
            }
        }

        if (!execp) {
            fprintf(stderr,"%s: file not found\n",cmd);
            last_status = 1;
            continue;
        }

        last_status = fork_exec(execp, argvs[i], interactive, in_fd, out_fd, r_in[i], r_out[i]);
    }

    // close all pipe fds
    for (int i=0;i<total_segs-1;i++) {
        close(pipefd[i][0]);
        close(pipefd[i][1]);
    }

    free(buf);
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

    // test cases
    if (TEST) {
        printf("\n=== RUNNING INTERNAL TEST CASES ===\n");

        printf("Test 1: echo hello\n");
        handle_command("echo hello", 0);

        printf("Test 2: pwd\n");
        handle_command("pwd", 0);

        printf("Test 3: cd no_such_dir\n");
        handle_command("cd no_such_dir", 0);

        printf("Test 4: echo redirected > test_output.txt\n");
        handle_command("echo redirected > test_output.txt", 0);

        printf("Test 5: echo hi | exit\n");
        handle_command("echo hi | exit", 0);

        printf("Test 6: false\n\t\tor echo conditional_passed\n");
        handle_command("false", 0);
        handle_command("or echo conditional_passed", 0);


        printf("=== INTERNAL TEST CASES COMPLETE ===\n\n");
    }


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