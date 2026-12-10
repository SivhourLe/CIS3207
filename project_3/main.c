/* Create a main.c file to complete Deliverable 1
 
    main.c is a file that will continue building onto tush (TU SHell)

    Project 3 Deliverable 1
    - Component 1: shell skeleton, read/parse/print loop (parser.c and .h provided)
    - Component 2: fork/execv for absolute-path commands
    - Component 3: PATH to lookup programs W1
    - Component 4: <> redirection & background jobs W2

*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <fcntl.h>

#include "parser.h"

#define _POSIX_C_SOURCE 200809L // Needed for strdup and getline

// Function to find the executable path of a command using the PATH env variable
// given a command name; returns a malloc'd full path or NULL if not found
char *find_executable_path(const char *command, const char *path_env) {

    char *path_copy = strdup(path_env); // allocate memory for a copy of the PATH environment variable
    char *dir = strtok(path_copy, ":"); //splits upon delimiter ':'

    while (dir != NULL){
        char full_path[512];
        sprintf(full_path, "%s/%s", dir, command); 

        if(access(full_path, X_OK) == 0){
            free(path_copy);
            return strdup(full_path);
        }

        dir = strtok(NULL, ":");
    }
    free(path_copy);

    return NULL; // not found
}

char *resolve_command_path(const char *name){
    if(strchr(name, '/') != NULL){
        return strdup(name);
    }
    return find_executable_path(name, getenv("PATH"));

}

// Function to print the parsed command line structure
void print_parsed(CommandLine *cl){

    printf("has_pipe: %d\n", cl->has_pipe);
    printf("background: %d\n", cl->background);

    printf("left command: ");
    
    for(int i = 0; i < cl-> left.argc; i++){
        printf("%s ", cl->left.argv[i]);
    }
    printf("\n");

    if(cl->left.input_file) {
        printf("left input file: %s\n", cl->left.input_file);
    }
    if(cl->left.output_file) {
        printf("left output file: %s\n", cl->left.output_file);
    }

    // If there's a pipe, print the right command
    if(cl->has_pipe) {
        printf("right command: ");
        for (int i = 0; i < cl->right.argc; i++){
            printf("%s", cl->right.argv[i]);
        }
        printf("\n");

        if (cl->right.input_file) {
            printf("right input file: %s\n", cl->right.input_file);
        }
        if (cl->right.output_file) {
            printf("right output file: %s\n", cl->right.output_file);
        }
    }
}

// Run command (fork and execv, waiting for it to finish)
/// Sets up <> redirection if specified in the child before execv. Returns 0 on success, -1 on error.
// If the background flag is set, the parent does not wait for the child to finish.
void run_command(Command *cmd, int background){
    char *path;
 
    // if it has a '/' in it, treat it as an absolute path, otherwise search for it in the PATH
    if(strchr(cmd->argv[0], '/') != NULL){
        path = strdup(cmd->argv[0]);
    } else {
        path = find_executable_path(cmd->argv[0], getenv("PATH"));
    }
 
    if (path == NULL ) {
        printf("TUSH: %s: command not found\n", cmd->argv[0]);
 
        return;
    }
 
    pid_t pid = fork();
    if (pid<0){
        perror("fork failed");
        free(path);
        return;
    }
 
    if(pid == 0){
        //child process
 
        // input redirection: '<' filename means read stdin from that file
        if (cmd->input_file != NULL) {
            int fd_in = open(cmd->input_file, O_RDONLY);

            if (fd_in < 0) {
                printf("TUSH: %s: %s\n", cmd->input_file, strerror(errno));
                exit(1);
            }
            dup2(fd_in, STDIN_FILENO);
            close(fd_in);
        }
 
        // output redirection: '>' filename means write stdout to that file
        // (create it if missing, truncate it if it already exists)
        if (cmd->output_file != NULL) {
            int fd_out = open(cmd->output_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);

            if (fd_out < 0) {
                printf("TUSH: %s: %s\n", cmd->output_file, strerror(errno));
                exit(1);
            }
            dup2(fd_out, STDOUT_FILENO);
            close(fd_out);
        }
 
        execv(path, cmd->argv);
        // If execv returns, there was an error
        printf("TUSH: %s: %s\n", cmd->argv[0], strerror(errno));
        exit(1);
    }
 
    // parent process
    free(path);
 
    if (background) {
        printf("[background] pid %d\n", pid); //true? no wait, reap w WNOHANG
    } else {
        int status;
        waitpid(pid, &status, 0);
    }
}

// COmponent 5: run cl -> left | cl->right as a pipeline
// One pipe, two children:
//      left child: stdin <- left.input_fule (if set), stdout -> pipe write end (always, overrides any pipe-side output)
//      right child: stdin <- pipe read end (always), stdout -> right.output_file (if set)
// Both ends of the pipe needs to be closed everywhere they're not needed, so the parent will close both ends once both children are forked and each child closes
// which end it isn't using plus its own copy once dup2 otherwise the reader never sees EOF because a write end is still open somewhere. 
void run_pipeline(CommandLine *cl, int background){
    char *left_path = resolve_command_path(cl->left.argv[0]);
    char *right_path = resolve_command_path(cl->right.argv[0]);

    if (left_path == NULL){
        printf("TUSH: %s: command not found\n", cl->left.argv[0]);
        free(right_path);
        return;
    }
    if (right_path == NULL){
        printf("TUSH: %s: command not found\n", cl->right.argv[0]);
        free(left_path);
        return;
    }

    int pipefd[2];
    if(pipe(pipefd) < 0){
        perror("pipe failed");
        free(left_path);
        free(right_path);
        return;
    }

    // left side of the pipe is write
    pid_t left_pid = fork();

    if(left_pid < 0){ // fork failed error
        perror("fork failed");
        free(left_path);
        free(right_path);
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }
     if(left_pid == 0){
        close(pipefd[0]); // close read end in left child

        if (cl -> left.input_file != NULL){
            int fd_in = open(cl->left.input_file, O_RDONLY);
            if (fd_in <0){
                printf("TUSH: %s: %s\n", cl->left.input_file, strerror(errno));
                exit(1);
            }
            dup2(fd_in, STDIN_FILENO); // fd  stdin (0) points to in.txt
            close(fd_in);
        }

        dup2(pipefd[1], STDOUT_FILENO); // left stdout (1) goes to pipe
        close(pipefd[1]); // close write end after dup2

        execv(left_path, cl->left.argv);
        printf("TUSH: %s: %s\n", cl->left.argv[0], strerror(errno));
        exit(1);
     }

     // right side of the pipe is read
     pid_t right_pid = fork();

     if(right_pid < 0){
        perror("fork failed");
        close(pipefd[0]);
        close(pipefd[1]);
        waitpid(left_pid, NULL, 0);   // to clean up the orphaned left child
        free(left_path);
        free(right_path);

        return;
    }

     if (right_pid == 0){
        close(pipefd[1]); // close write end in right child

        dup2(pipefd[0], STDIN_FILENO); // right stdin comes from pipe
        close(pipefd[0]); // close read end after dup2

        if (cl->right.output_file != NULL){
            int fd_out = open(cl->right.output_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd_out < 0){
                printf("TUSH: %s: %s\n", cl->right.output_file, strerror(errno));
                exit(1);
            }
            dup2(fd_out, STDOUT_FILENO);
            close(fd_out);
        }

        execv(right_path, cl->right.argv);
        printf("TUSH: %s: %s\n", cl->right.argv[0], strerror(errno));
        exit(1);
     }

     // parent: neither reads or writes to the pipe, so close both ends
     close(pipefd[0]);
     close(pipefd[1]);
     free(left_path);
     free(right_path);

     if (background){
        printf("[background] left pid %d, right pid %d\n", left_pid, right_pid);
     } else {
        int status;
        waitpid(left_pid, &status, 0);
        waitpid(right_pid, &status, 0);
     }
}
// Function to check for any background ('&') jobs that have already finished, 
// without blocking. Called once per prompt loop so finished children don't turninto zombies.
void reap_background_jobs(void) {
    int status;
    pid_t pid;
 
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        printf("[background] pid %d finished\n", pid);
    }
}

// Function to handle cd and exit commands before forking
// returns 1 if the command was a built-in command(already handled), 0 otherwise 
int handle_builtin(Command *cmd){
    if(strcmp(cmd->argv[0], "exit") == 0){
        exit(0);
        }

    if(strcmp(cmd->argv[0], "cd") == 0){
        if (cmd->argc < 2){
            printf("TUSH: cd: missing argument\n");
        } else if(chdir(cmd->argv[1]) != 0) {
            perror("cd");
        }
        return 1; // built-in command handled
    }
    return 0; // not a built-in command
}


// d2 - redirection 29/9
// d3 - piping 6/10
int main(void){
    char line[1024];

    while(1){
        reap_background_jobs(); // call for background cleanup, reap '&' jpbs before shell prompt

        printf("tush> ");
        fflush(stdout);

        if(fgets(line, sizeof(line), stdin) == NULL){
            break; // EOF or error
        }

        CommandLine *cl = parse_command_line(line);
        if(cl == NULL){
            continue; // parsing error, skip to next iteration
        }
        
        // #ifdef DEBUG
        //     print_parsed(cl); // sanity check 
        // #endif 

        if (cl->has_pipe) {
            run_pipeline(cl, cl->background);
        } else if (!handle_builtin(&cl->left)) {
            run_command(&cl->left, cl->background);
        }

        free_command_line(cl);
    }

    return 0;
}