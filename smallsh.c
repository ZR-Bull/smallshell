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
			printf("Comment detected, ignoring input.\n");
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

		// Exit the exit command if the first argument is "exit"
		if (strcmp(args[0], "exit") == 0) {
			break;
        }

		// Execute the cd command if the first argument is "cd"
		if (strcmp(args[0], "cd") == 0) {
			cd(args[1]);
        }

		// Exit the exit command if the first argument is "exit"
		if (strcmp(args[0], "status") == 0) {
			status();
        }
		
		
		
		free(input);
	}
}