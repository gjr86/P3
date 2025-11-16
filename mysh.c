#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <ctype.h>

#ifndef DEBUG
#define DEBUG 0
#endif

// takes a line of input, parses it into words, and executes the commands
static int handle_command(const char *line) {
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

        if (strcmp(words[0], "echo") == 0) { // echo
            for (int j = 1; j < word_count; j++) {
                printf("%s", words[j]);
                if (j < word_count - 1) printf(" ");
            }
            printf("\n");
        }
        else if (strcmp(words[0], "cd") == 0) { // cd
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
        else if (strcmp(words[0], "pwd") == 0) { // pwd
            char cwd[512];
            if (getcwd(cwd, sizeof(cwd)) != NULL) {
                printf("%s\n", cwd);
            }
            else {
                printf("pwd: error retrieving current directory\n");
            }
        }
        else if (strcmp(words[0], "exit") == 0) { // exit
            free(line_copy);
            return 1;
        }
        else if (strcmp(words[0], "die") == 0) { // die
            free(line_copy);
            return 2;
        }
        else { // run a command file
            
            if (strchr(words[0], '/') != NULL) {
                if (DEBUG) printf(" - detected pathname: %s\n", words[0]);
                
                int result = access(words[0], R_OK);
                if(result == -1){
                    printf("%s: file not found\n", words[0]);
                }
                else{
                    // execute the command file
                    if (DEBUG) printf(" - executing command: %s\n", words[0]);


                }
            }
            else{
                char bin[256+15] = "bin/";
                char usr_bin[256+15] = "usr/bin/";
                char usr_local_bin[256+15] = "usr/local/bin/";

                // /bin
                int result1 = access(strcat(bin, words[0]), R_OK);
                if(result1 == -1) if (DEBUG) printf(" - file '%s' not found in /bin\n", words[0]);
                
                // /usr/bin
                int result2 = access(strcat(usr_bin, words[0]), R_OK);
                if(result2 == -1) if (DEBUG) printf(" - file '%s' not found in /usr/bin\n", words[0]);

                // /usr/local/bin
                int result3 = access(strcat(usr_local_bin, words[0]), R_OK);
                if(result3 == -1) if (DEBUG) printf(" - file '%s' not found in /usr/local/bin\n", words[0]);

                if(result1 == -1 && result2 == -1 && result3 == -1){
                    printf("%s: file not found\n", words[0]);
                }
                else{
                    // execute the command file
                    if (DEBUG) printf(" - executing command: %s\n", words[0]);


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
    int tty = isatty(fd);

    char read_buf[256];
    char line_buf[512];
    int line_len = 0;
    int bytes;

    if (tty) printf("Welcome to my shell!!!!!!!\n");
    for (;;) {
        // print prompt before blocking read so it appears immediately
        if (fd == STDIN_FILENO) {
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

                int cmd_result = handle_command(line_buf);
                if (cmd_result == 1) {  // exit :)
                    printf("mysh: exiting\n");
                    if (fd != STDIN_FILENO) close(fd);
                    return EXIT_SUCCESS;
                }
                else if (cmd_result == 2) { // die :(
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

    if (tty) printf("mysh: exiting\n");
    if (fd != STDIN_FILENO) close(fd);
    return EXIT_SUCCESS;
}