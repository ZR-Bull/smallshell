#include <sys/wait.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <fcntl.h>

volatile sig_atomic_t foreground_only_mode = 0; // "Only kind of variable a sig handler can mess with"
int exit_status = 0; // Tracks the exit status of the last foreground process

void sigtstp_handler(int signo) {
	if (foreground_only_mode){
		write(1, " Exiting foreground-only mode\n", 29);
		foreground_only_mode = 0;
	}
	else if (!foreground_only_mode) {
		write(1, " Entering foreground-only mode (& is now ignored)\n", 49);
		foreground_only_mode = 1;

	}
	write(1, "\n: ", 3);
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
	// Exit status if the last foreground process terminated normally
	if (WIFSIGNALED(exit_status)) {
		int term_signal = WTERMSIG(exit_status);
		printf("terminated by signal %d\n", term_signal);
		fflush(stdout);
	} 
	
	// Exit status if the last foreground process terminated by a signal that was not caught, like ctrl+c
	else if (WIFSIGNALED(exit_status) && WTERMSIG(exit_status) == SIGINT) {
		printf("terminated by signal %d\n", SIGINT);
		fflush(stdout);
	}
	else if (WIFEXITED(exit_status)) {
		printf("Exit status %d\n", WEXITSTATUS(exit_status));

		fflush(stdout);
	}
}


int main() {
	// Get the smallsh PID to replace $$ with in any command entered by the user
	pid_t smallsh_pid = getpid();

	// Create sigaction structures whose fields are all zero initially
	struct sigaction sigint_sa = {0};
	struct sigaction sigtstp_sa = {0};

	// Populate sigint_sa with stuff we care about
	sigint_sa.sa_handler = SIG_IGN; // Ignore the signal
	sigfillset(&(sigint_sa.sa_mask)); // Block all signals during the execution of the handler
	sigint_sa.sa_flags = SA_RESTART; // The SA_RESTART flag tells the OS that if a system call is interupted by SIGINT, the system call should be automatically restarted instead of failing with an error like EINTR
	
	// Populate sigtstp_sa with stuff we care about
	sigtstp_sa.sa_handler = sigtstp_handler;
	sigfillset(&(sigtstp_sa.sa_mask)); 
	sigtstp_sa.sa_flags = SA_RESTART; 

	sigaction(SIGINT, &sigint_sa, NULL); // When SIGINT is called, the sigaction that is performed is defined by sigint_sa.sa_handler . The handler for it is SIG_IGN (ignore it)
	sigaction(SIGTSTP, &sigtstp_sa, NULL); // Same as above but for SIGTSTP, and instead of the handler being SIG_IGN, it's the handler function I defined

	// Create an array to store the PIDs of all the background processes
	int background_pids[1000] = {-1}; // In discord the instructor said we can assume that at most 1000 processes will be made
	// Initialize all values in background_pids to -1 so that when appending to the array I can just find the first instance of -1 and replace it with the pid
	for (int i = 0; i < 1000; i++) {
		background_pids[i] = -1;
	}

	// Prompt the user in a loop
	while(1)
	{
		// Flag to track whether or not a command should be run in the foreground or background. If 1, run in the foreground. If 0, run in the background.
		// Foreground mode should be ON for every command by default, and turned OFF if the last character of the input string is '&'. In foreground mode, the child process will
		// terminate BEFORE the parent process continues. If foreground mode is OFF, BOTH process will run at the same time, and the entered command (not a built-in, is ran 
		// in the child process) will run at the same time as the parent process. 
		int foreground_mode = 1;

		size_t n = 2049;
		char* input = malloc(sizeof(char) * n); // Allocate memory for the buffer

		// Check for background processes that have terminated
		for (int i = 0; i < 1000; i++) {
			if (background_pids[i] != -1) {
				int child_status;
				// Check if this background process has terminated
				pid_t result = waitpid(background_pids[i], &child_status, WNOHANG);
				if (result > 0) {
					// Print termination message
					if (WIFEXITED(child_status)) {
						printf("background pid %d is done: exit value %d\n", background_pids[i], WEXITSTATUS(child_status));
					} else if (WIFSIGNALED(child_status)) {
						printf("background pid %d is done: terminated by signal %d\n", background_pids[i], WTERMSIG(child_status));
					}
					fflush(stdout);
					// Remove from array
					background_pids[i] = -1;
				}
			}
		}
		
		printf(": "); // Print the prompt
		fflush(stdout);

		// Read the input
		if (getline(&input, &n, stdin) == -1) {
            free(input);
            break; // Exit the loop on EOF
        }

		// Replace all instances of $$ with the PID of the shell
		char* pid_str = malloc(12); // Allocate memory for the PID string
		sprintf(pid_str, "%d", smallsh_pid); // Convert the PID to a string

		char* new_input = malloc(strlen(input) + 1); // Allocate memory for the new string
		new_input[0] = '\0'; // Initialize the new string as empty

		char* current_ptr = input; // Pointer to traverse the input string
		char* pid_ptr;

		while ((pid_ptr = strstr(current_ptr, "$$")) != NULL) {
			// Copy the part before $$
			strncat(new_input, current_ptr, pid_ptr - current_ptr);
			// Append the PID string
			strcat(new_input, pid_str);
			// Move the pointer past $$
			current_ptr = pid_ptr + 2;
			// Reallocate memory for the new string to accommodate further replacements
			new_input = realloc(new_input, strlen(new_input) + strlen(current_ptr) + strlen(pid_str) + 1);
		}

		// Append the remaining part of the input
		strcat(new_input, current_ptr);

		free(input); // Free the old input
		input = new_input; // Point to the new input
		free(pid_str); // Free the PID string memory
		

		// Handle comments
		if (input[0] == '#') {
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

		// If the last character of the string is & turn OFF foreground mode by changing the flag to 0
		if (input[strlen(input) - 1] == '&') {
			foreground_mode = 0;
			input[strlen(input)- 1] = '\0'; // Remove the & from the string
		}
		

        // Tokenize input by spaces
        char* tokens[1024]; // Should never be more than 1024 tokens if the max string length is 2048
        int tokenCount = 0;
        char* token = strtok(input, " ");
        while (token != NULL && tokenCount < 511) {
            tokens[tokenCount++] = token;
            token = strtok(NULL, " ");
        }
        tokens[tokenCount] = NULL; // Null-terminate the array

		// Exit if the first token (which is the command) is "exit"
		if (strcmp(tokens[0], "exit") == 0) {
			if (strcmp(tokens[0], "exit") == 0) {
				// Kill all background processes
				for (int i = 0; i < 1000; i++) {
					if (background_pids[i] != -1) {
						kill(background_pids[i], SIGTERM);
						waitpid(background_pids[i], NULL, 0); // Wait for process to terminate
					}
				}
				exit(1); // Exit the main loop and end the shell
			}
        }

		// Execute the cd command if the first token (which is the command) is "cd"
		else if (strcmp(tokens[0], "cd") == 0) {
			cd(tokens[1]);
        }

		// Exit the exit command if the first token (which is the command) is "exit"
		else if (strcmp(tokens[0], "status") == 0) {
			status();
        } else {
			// Fork and create a child process
			pid_t fork_result = fork();
			
			 
			
			if (fork_result == 0) {
				// The child process runs this portion of code because fork_result is 0 in the child process, and the childs PID in the parent process
				
				// Allow SIGINT and disable SIGTSTP while in the foreground
				if (foreground_mode || foreground_only_mode) {
					struct sigaction child_sigint_sa = {0};
					child_sigint_sa.sa_handler = SIG_DFL;
					sigaction(SIGINT, &child_sigint_sa, NULL);

					struct sigaction child_sigtstp_sa = {0};
					child_sigtstp_sa.sa_handler = SIG_IGN;
					sigaction(SIGTSTP, &child_sigtstp_sa, NULL);
				}
				

				// Keep track of whether or not input/output is being redirected. 
				// This is to help in the logic that redirects background processes input and output to /dev/null
				int input_redirected = 0;
				int output_redirected = 0;

				fflush(stdout); // Flush the buffer, otherwise the buffer will be lost when execvp is called				

				// Handle redirection
				for (int i = 0; i < tokenCount; i++) {
					// Redirect Output
					if (strcmp(tokens[i], ">") == 0) {
						// Open the file for writing, using the token AFTER ">" as the filename (tokens[i + 1])
						int the_file = open(tokens[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
						if (the_file == -1) {
							perror("open");
							exit(1);
						}

						// Redirect stdout to the file
						if (dup2(the_file, STDOUT_FILENO) == -1) {
							perror("dup2");
							exit(1);
						}

						close(the_file); // Close the file descriptor because we don't need it anymore

						output_redirected = 1;				
					}

					// Redirect Input
					if (strcmp(tokens[i], "<") == 0) {
						// Open the file for reading, using the token AFTER "<" as the filename (tokens[i + 1])
						int the_file = open(tokens[i + 1], O_RDONLY, 0644);
						if (the_file == -1) {
							perror("open");
							exit(1);
						}

						// Redirect stdin to the file
						if (dup2(the_file, STDIN_FILENO) == -1) {
							perror("dup2");
							exit(1);
						}

						close(the_file); // Close the file descriptor because we don't need it anymore
						
						input_redirected = 1;
					}
				}

				// Remove the redirection operator and file from args. Otherwise it will treat < and the filename 
				// as arugments to the command when execvp() is called. We don't want that, we only want "<" or ">" to be used
				// to redirect input/output to the filename, and then run the command 						
				for (int i = 0; i < tokenCount; i++) {
					if (tokens[i] && (strcmp(tokens[i], "<") == 0 || strcmp(tokens[i], ">") == 0)) {
						// Remove operator and filename by shifting left
						for (int j = i; j + 2 <= tokenCount; j++) {
							tokens[j] = tokens[j + 2];
						}
						tokenCount -= 2;
						i--; // Stay at the same index to check for multiple redirections
					}
				}

				// If background process, redirect input and output to /dev/null, UNLESS the user wants to redirect 
				// input/output elsewhere, this is why I made int input_redirected/output_redirected
				if (!foreground_mode && !foreground_only_mode){
					if (!output_redirected) {
						// Redirect output to /dev/null
						int devnull_out = open("/dev/null", O_WRONLY);
						dup2(devnull_out, STDOUT_FILENO);
						close(devnull_out);

					}
					if (!input_redirected) {
						// Redirect input to /dev/null
						int devnull_in = open("/dev/null", O_WRONLY);
						dup2(devnull_in, STDIN_FILENO);
						close(devnull_in);
					}
				}

				// execvp() takes two args. The first is the name of the UNIX command to run, the second is a list of the arguments to be used with the command. This list starts with the name of the command, and MUST be null terminated
				execvp(tokens[0], tokens); // SIG_IGN is preserved, handlers are reset (If I understood the lecture correctly)
				
				// execvp replaces the current process image with the new program, if it's successful the rest of the code in the child process doesn't run
				perror(tokens[0]);
				exit(1);
			} else {
				// Only the parent runs code in this else statement
				
				// Run the command in the foreground mode if requested
				if (foreground_mode || foreground_only_mode) {
					waitpid(fork_result, &exit_status, 0);

					// Check if the child was terminated by a signal
					if (WIFSIGNALED(exit_status)) {
						int term_signal = WTERMSIG(exit_status);
						printf("terminated by signal %d\n", term_signal);
						fflush(stdout);
					}
				} 
				
				// Run the command in the background if requested
				else {
					// print a message stating that the background process has begun, along with its PID
					printf("The background process has begun, it's PID is: %d\n", fork_result);
					// Store the childs PID in the array of background PIDS
					for (int i = 0; i < 999; i++) {
						if (background_pids[i] == -1) {
							background_pids[i] = fork_result;
							break;
						}
					}
				}
			} 				
		}				
		free(input);
	}
}