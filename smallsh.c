#include <sys/wait.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h> // Includes all constants for signal handling so you don't have to use numbers

volatile sig_atomic_t foreground_only_mode = 0; // "Only kinda of variable a sig handler can mess with"

// sigint_handler, I don't think this is needed because I just ignored SIGINT with SIG_IGN
void sigtstp_handler(int signo) {
	if (foreground_only_mode){
		write(1, "Exiting foreground-only mode\n", 29);
		foreground_only_mode = 0;
	}
	if (!foreground_only_mode) {
		write(1, "Entering foreground-only mode (& is now ignored)\n", 49);
		foreground_only_mode = 1;
	}
}



// Built in function to run the command "cd"
void cd(char* path) {
	char* dir;

	char cwd[2048];

    if (path == NULL) {
        dir = getenv("HOME");
    } else {
        dir = path;
    }
    chdir(dir);
}

// Built in function to run the command "status"
void status() {

}

int main() {
	// Create sigaction structures whose fields are all zero initially
	struct sigaction sigint_sa = {0};
	struct sigaction sigtstp_sa = {0};

	// Populate sigint_sa with stuff we care about
	sigint_sa.sa_handler = SIG_IGN; // Ignore the signal
	sigfillset(&(sigint_sa.sa_mask)); // Block all signals during the execution of the handler
	sigint_sa.sa_flags = SA_RESTART; // The SA_RESTART flag tells the OS that if a system call is interupted by SIGINT, the system call should be automatically restarted instead of failing with an error like EINTR
	
	// Populate sigtstp_sa with stuff we care about
	sigtstp_sa.sa_handler = sigtstp_handler; // Set the handler to sigtstp_handler
	sigfillset(&(sigtstp_sa.sa_mask)); // Block all signals during the execution of the handler
	sigtstp_sa.sa_flags = SA_RESTART; // The SA_RESTART flag tells the OS that if a system call is interupted by SIGTSTP, the system call should be automatically restarted instead of failing with an error like EINTR

	sigaction(SIGINT, &sigint_sa, NULL); // When SIGINT is called, the sigaction that is performed is defined by sigint_sa. The handler for it is SIG_IGN
	sigaction(SIGTSTP, &sigtstp_sa, NULL); // Same as above but for SIGTSTP, and instead of the handler being SIG_IGN, it's the handler function I defined

	while(1)
	{
		size_t n = 2049;
		char* input = malloc(sizeof(char) * n); // Allocate memory for the buffer
		
		printf(": "); // Print the prompt
		fflush(stdout); // Flush the output buffer to ensure the prompt appears immediately

		// Read the input
		if (getline(&input, &n, stdin) == -1) {
            free(input);
            break; // Exit the loop on EOF
        }

		// Handle comments
		if (input[0] == '#') {
			//printf("Comment detected, ignoring input.\n"); // debugging line
			free(input);
			continue; // Skip the rest of the loop
		}

		// Handle 'nothing', when the user just presses enter
		if (input[0] == '\n') {
			free(input);
			continue;
		}

		// Remove trailing newline
        input[strcspn(input, "\n")] = '\0';

        // Tokenize input by spaces
        char* args[1024]; // Should never be more args than 1024 if the max string length is 2048
        int argCount = 0;
        char* token = strtok(input, " ");
        while (token != NULL && argCount < 511) {
            args[argCount++] = token;
            token = strtok(NULL, " ");
        }
        args[argCount] = NULL; // Null-terminate the array

		// Execute the exit command if the first argument is "exit"
		if (strcmp(args[0], "exit") == 0) {
			break;
        }

		// Execute the cd command if the first argument is "cd"
		else if (strcmp(args[0], "cd") == 0) {
			cd(args[1]);
        }

		// Exit the exit command if the first argument is "exit"
		else if (strcmp(args[0], "status") == 0) {
			status();
        } else {
			pid_t fork_result = fork();

			if (fork_result == 0) {
				// I am the child process. ALL CHILD PROCESSES SHOULD IGNORE SIGINT
				//printf("This is the child process\n");
				fflush(stdout); // Flush the buffer, otherwise the buffer will be lost when execvp is called
				struct sigaction child_sigint_sa = {0};
				child_sigint_sa.sa_handler = SIG_IGN;
				sigaction(SIGINT, &child_sigint_sa, NULL);
				// execvp() takes two args. The first is the name of the UNIX command to run, the second is a list of the arguments to be used with the command. This list starts with the name of the command, and MUST be null terminated
				execvp(args[0], args); // SIG_IGN is preserved, handlers are reset (If I understood the lecture correctly)
				// If execvp returns, there was an error
				perror(args[0]);
				exit(1);
			} else {
				// I am the parent process
				int exit_status;
				waitpid(fork_result, &exit_status, 0);
				//printf("This is the parent process\n");
			}
		}
		
		free(input);
	}
}