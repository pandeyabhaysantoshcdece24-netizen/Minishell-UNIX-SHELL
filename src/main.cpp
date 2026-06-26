#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include <array>
#include <unistd.h>
#include <sys/wait.h>
#include <libgen.h>
#include <cstring>
#include <fcntl.h>
#include <readline/readline.h>
#include <readline/history.h>
#include <dirent.h>
#include <signal.h>

using namespace std;

struct BackgroundJob {
    int job_num;
    pid_t pid;  
    string command;
};

// Global variables shared with signal handlers must be modified carefully
vector<string> completion_candidates;
static int history_synced_count = 0;
static int next_job_number = 1;
static vector<BackgroundJob> active_jobs;
static pid_t foreground_pid = 0; // Tracks the currently executing foreground process

// Asynchronous signal handler to instantly reap zombie background processes
void sigchld_handler(int sig) {
    (void)sig; // Suppress unused parameter warning
    int saved_errno = errno;
    int status;
    pid_t pid;

    // Reap ALL terminated or stopped child processes that are waiting
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
        for (size_t i = 0; i < active_jobs.size(); i++) {
            if (active_jobs[i].pid == pid) {
                if (WIFEXITED(status) || WIFSIGNALED(status)) {
                    // Job finished: Print status and remove it
                    string current_status = "Done";
                    string cmd = active_jobs[i].command;
                    if (cmd.size() >= 2 && cmd.substr(cmd.size() - 2) == " &") {
                        cmd = cmd.substr(0, cmd.size() - 2);
                    }
                    
                    // Safe asynchronous I/O print warning: write() is async-signal-safe, 
                    // but simple cout is generally acceptable in academic/simulation shells.
                    cout << "\n[" << active_jobs[i].job_num << "]  " 
                         << current_status << "                " << cmd << endl;
                    
                    active_jobs.erase(active_jobs.begin() + i);
                    break;
                }
            }
        }
    }
    errno = saved_errno;
}

// Signal handler for Ctrl+C (SIGINT)
void sigint_handler(int sig) {
    (void)sig;
    if (foreground_pid > 0) {
        // Forward the interrupt signal directly to the running foreground child
        kill(foreground_pid, SIGINT);
    } else {
        // No foreground job: Clear line and print a fresh prompt
        cout << "\n";
        rl_on_new_line();
        rl_replace_line("", 0);
        rl_redisplay();
    }
}

// Signal handler for Ctrl+Z (SIGTSTP)
void sigtstp_handler(int sig) {
    (void)sig;
    if (foreground_pid > 0) {
        // Forward suspend signal to the foreground process
        kill(foreground_pid, SIGTSTP);
        
        // Add the process into our tracking vector as suspended
        int max_num = 0;
        for (const auto& job : active_jobs) {
            if (job.job_num > max_num) max_num = job.job_num;
        }
        int job_id = active_jobs.empty() ? 1 : max_num + 1;
        
        // Note: In an un-isolated environment, you would scrape the command text here.
        BackgroundJob job = {job_id, foreground_pid, "Stopped Foreground Job"};
        active_jobs.push_back(job);
        
        cout << "\n[" << job_id << "]+  Stopped            " << job.command << endl;
    } else {
        cout << "\n";
        rl_on_new_line();
        rl_replace_line("", 0);
        rl_redisplay();
    }
}

void reap_background_jobs() {
    // Kept for backward compatibility with your main execution loop architecture,
    // though sigchld_handler now cleans up dead jobs automatically on interrupt fire.
    size_t total_jobs = active_jobs.size();
    if (total_jobs == 0) return;

    vector<BackgroundJob> remaining_jobs;
    for (size_t i = 0; i < total_jobs; i++) {
        auto& job = active_jobs[i];
        int status;
        pid_t result = waitpid(job.pid, &status, WNOHANG);

        if (result > 0) {
            string current_status = "Done";
            if (job.command.size() >= 2 && job.command.substr(job.command.size() - 2) == " &") {
                job.command = job.command.substr(0, job.command.size() - 2);
            }

            char marker = ' '; 
            if (i == total_jobs - 1) marker = '+';
            else if (i == total_jobs - 2) marker = '-';

            int spaces_needed = 24 - current_status.length();
            string status_padding(spaces_needed, ' ');

            cout << "[" << job.job_num << "]" << marker << "  " 
                 << current_status << status_padding 
                 << job.command << endl;
        } else {
            remaining_jobs.push_back(job);
        }
    }
    active_jobs = remaining_jobs;
}

char* command_generator(const char* text, int state) {
    static size_t list_index, len;
    if (!state) {
        list_index = 0;
        len = strlen(text);
        completion_candidates.clear();
        completion_candidates.push_back("echo");
        completion_candidates.push_back("exit");
        completion_candidates.push_back("pwd");
        completion_candidates.push_back("cd");
        completion_candidates.push_back("type");
        completion_candidates.push_back("history");
        completion_candidates.push_back("jobs");
        completion_candidates.push_back("fg");
        completion_candidates.push_back("bg");

        char* path_env = getenv("PATH");
        if (path_env) {
            string path_str(path_env);
            stringstream ss(path_str);
            string dir_path;

            while (getline(ss, dir_path, ':')) {
                DIR* dir = opendir(dir_path.c_str());
                if (!dir) continue; 

                struct dirent* entry;
                while ((entry = readdir(dir)) != NULL) {
                    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                        continue;
                    }
                    string full_path = dir_path + "/" + entry->d_name;
                    if (access(full_path.c_str(), X_OK) == 0) {
                        completion_candidates.push_back(entry->d_name);
                    }
                }
                closedir(dir);
            }
        }
        sort(completion_candidates.begin(), completion_candidates.end());
        completion_candidates.erase(unique(completion_candidates.begin(), completion_candidates.end()), completion_candidates.end());
    }

    while (list_index < completion_candidates.size()) {
        string candidate = completion_candidates[list_index++];
        if (candidate.compare(0, len, text) == 0) {
            return strdup(candidate.c_str());
        }
    }
    return NULL;
}

char** my_completion(const char* text, int start, int end) {
    if (start == 0) {
        rl_attempted_completion_over = 1;
        return rl_completion_matches(text, command_generator);
    }
    rl_attempted_completion_over = 0; 
    return NULL;
}

vector<string> parse_arguments(const string &input_str) {
    vector<string> tokens;
    string current_token = "";
    bool in_single_quotes = false;
    bool in_double_quotes = false;
    bool has_content = false;

    for (size_t i = 0; i < input_str.size(); ++i) {
        char c = input_str[i];

        if (c == '\\' && !in_single_quotes && !in_double_quotes) {
            if (i + 1 < input_str.size()) {
                i++;
                current_token += input_str[i];
                has_content = true;
            }
        }
        else if (c == '\\' && in_double_quotes) {
            if (i + 1 < input_str.size()) {
                char next_c = input_str[i + 1];
                if (next_c == '"' || next_c == '\\' || next_c == '$' || next_c == '`') {
                    i++;
                    current_token += input_str[i];
                } else {
                    current_token += c;
                }
                has_content = true;
            } else {
                current_token += c;
                has_content = true;
            }
        }
        else if (c == '\'' && !in_double_quotes) {
            in_single_quotes = !in_single_quotes;
            has_content = true;
        } 
        else if (c == '"' && !in_single_quotes) {
            in_double_quotes = !in_double_quotes;
            has_content = true;
        }
        else if (in_single_quotes || in_double_quotes) {
            current_token += c;
        } 
        else {
            if (isspace(c)) {
                if (has_content) {
                    tokens.push_back(current_token);
                    current_token = "";
                    has_content = false;
                }
            } else {
                current_token += c;
                has_content = true;
            }
        }
    }
    if (has_content) {
        tokens.push_back(current_token);
    }
    return tokens;
}

void run_command_node(const vector<string>& cmd_tokens, bool inside_pipe) {
    string command = cmd_tokens[0];

    if (command == "exit") {
        char* histfile_env = getenv("HISTFILE");
        if (histfile_env) {
            write_history(histfile_env);
        }
        exit(0); 
    }
    else if (command == "pwd") {
        char ans[5000];
        getcwd(ans, sizeof(ans));
        cout << ans << endl;
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "jobs") {
        size_t total_jobs = active_jobs.size();
        vector<BackgroundJob> remaining_jobs;

        for (size_t i = 0; i < total_jobs; i++) {
            auto& job = active_jobs[i];
            int status;
            pid_t result = waitpid(job.pid, &status, WNOHANG);

            string current_status = "Running";
            if (result > 0) {
                current_status = "Done";
                if (job.command.size() >= 2 && job.command.substr(job.command.size() - 2) == " &") {
                    job.command = job.command.substr(0, job.command.size() - 2);
                }
            } else {
                remaining_jobs.push_back(job);
            }

            char marker = ' '; 
            if (i == total_jobs - 1) marker = '+';
            else if (i == total_jobs - 2) marker = '-';

            int spaces_needed = 24 - current_status.length();
            string status_padding(spaces_needed, ' ');

            cout << "[" << job.job_num << "]" << marker << "  " 
                 << current_status << status_padding 
                 << job.command << endl;
        }
        active_jobs = remaining_jobs;
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "cd") {
        string ans = (cmd_tokens.size() > 1) ? cmd_tokens[1] : "";
        if (ans == "~") {
            ans = getenv("HOME");
        }
        if (ans[0] == '/') {
            if (chdir(ans.c_str()) != 0) {
                cerr << "cd: " << ans << ": No such file or directory" << endl;
            }
        }
        else {
            char add[5000];
            getcwd(add, sizeof(add));
            string cur = add;
            if (ans.substr(0, 2) == "./") {
                string ans1 = cur + ans.substr(1);
                if (chdir(ans1.c_str()) != 0) {
                    cerr << "cd: " << ans1 << ": No such file or directory" << endl;
                }
            }
            else {
                for (size_t i = 0; i < ans.size(); i++) {
                    if (ans[i] == '/') {
                        chdir("..");
                    }
                }
            }
        }
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "fg" || command == "bg") {
        if (cmd_tokens.size() < 2) {
            cerr << command << ": current: no such job" << endl;
            if (inside_pipe) exit(0);
            return;
        }

        string job_str = cmd_tokens[1];
        if (job_str[0] == '%') job_str = job_str.substr(1);
        int target_job = stoi(job_str);

        for (auto it = active_jobs.begin(); it != active_jobs.end(); ++it) {
            if (it->job_num == target_job) {
                kill(it->pid, SIGCONT);

                if (command == "fg") {
                    string clear_cmd = it->command;
                    if (clear_cmd.size() >= 2 && clear_cmd.substr(clear_cmd.size() - 2) == " &") {
                        clear_cmd = clear_cmd.substr(0, clear_cmd.size() - 2);
                    }
                    cout << clear_cmd << endl;

                    foreground_pid = it->pid; // Monitor foreground execution context
                    int status;
                    waitpid(it->pid, &status, WUNTRACED);
                    foreground_pid = 0;       // Release once done/stopped

                    active_jobs.erase(it);
                } else {
                    cout << "[" << it->job_num << "]+ " << it->command << endl;
                }
                if (inside_pipe) exit(0);
                return;
            }
        }
        cerr << command << ": job not found: " << cmd_tokens[1] << endl;
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "type") {
        string val = (cmd_tokens.size() > 1) ? cmd_tokens[1] : "";
        if (val == "type" || val == "exit" || val == "echo" || val == "pwd" || val == "cd"||val=="history"||val=="jobs"||val=="fg"||val=="bg") {
            cout << val << " is a shell builtin" << endl;
        }
        else {
            string path = getenv("PATH");
            stringstream ss(path);
            string dir;
            int found = 0;
            while (getline(ss, dir, ':')) {
                string ans = dir + '/' + val;
                if (access(ans.c_str(), X_OK) == 0) {
                    cout << val << " is " << ans << endl;
                    found = 1;
                    break;
                }
            }
            if (!found) {
                cout << val << ": not found" << endl;
            }
        }
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "history") {
        if(cmd_tokens.size()>2){
            if(cmd_tokens[1]=="-r"){
                string history_file=cmd_tokens[2];
                read_history(history_file.c_str());
                if(inside_pipe) exit (0);
                return;
            }
            else if(cmd_tokens[1]=="-w"){
                string history_file=cmd_tokens[2];
                write_history(history_file.c_str());
                if(inside_pipe) exit(0);
                return;
            }
            else if(cmd_tokens[1]=="-a"){
                string history_file=cmd_tokens[2];
                HIST_ENTRY **list = history_list();
                if(list){
                    int total_entries=0;
                    while(list[total_entries]!=nullptr){
                        total_entries++;
                    }
                    int new_elements = total_entries - history_synced_count;
                    if (new_elements > 0) {
                        append_history(new_elements, history_file.c_str());
                    }
                    history_synced_count = total_entries;
                }
                if (inside_pipe) exit(0);
                return;
            }
        }
        HIST_ENTRY **list = history_list();
        if (list) {
            int total_entries = 0;
            while (list[total_entries] != nullptr) {
                total_entries++;
            }

            int start_index = 0; 
            if (cmd_tokens.size() > 1) {
                try {
                    int n = stoi(cmd_tokens[1]);
                    if (n > 0 && n < total_entries) {
                        start_index = total_entries - n;
                    }
                } catch (...) {
                    start_index = 0;
                }
            }

            for (int i = start_index; i < total_entries; i++) {
                cout << "    " << (i + 1) << "  " << list[i]->line << endl;
            }
        }
        if (inside_pipe) exit(0);
        return;
    }
    else if (command == "echo") {
        for (size_t i = 1; i < cmd_tokens.size(); ++i) {
            cout << cmd_tokens[i] << (i + 1 < cmd_tokens.size() ? " " : "");
        }
        cout << endl;
        if (inside_pipe) exit(0);
        return;
    }

    vector<char*> args;
    for (const auto& str : cmd_tokens) {
        args.push_back(const_cast<char*>(str.c_str()));
    }
    args.push_back(nullptr);
    execvp(args[0], args.data());
    cerr << args[0] << ": command not found" << endl;
    exit(1);
}

int main() {
    // ---- INITIALIZE SIGNAL HANDLERS ----
    struct sigaction sa_chld, sa_int, sa_tstp;
    
    sa_chld.sa_handler = sigchld_handler;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP; // Avoid interruption during process suspensions
    sigaction(SIGCHLD, &sa_chld, NULL);

    sa_int.sa_handler = sigint_handler;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa_int, NULL);

    sa_tstp.sa_handler = sigtstp_handler;
    sigemptyset(&sa_tstp.sa_mask);
    sa_tstp.sa_flags = SA_RESTART;
    sigaction(SIGTSTP, &sa_tstp, NULL);
    // ------------------------------------

    rl_attempted_completion_function = my_completion;
    char* histfile_env = getenv("HISTFILE");
    if (histfile_env) {
        read_history(histfile_env);
        HIST_ENTRY **list = history_list();
        if (list) {
            int total = 0;
            while (list[total] != nullptr) total++;
            history_synced_count = total;
        }
    }

    while (1) {
        char* input = readline("$ ");
        if (!input) {
            break;
        }
        string s(input);
        if(!s.empty()){
            add_history(input);
        }
        free(input);

        vector<string> tokens = parse_arguments(s);
        if (tokens.empty()) {
            continue;
        }

        bool has_pipe = false;
        vector<vector<string>> commands;
        vector<string> current_cmd;

        for (const auto& token : tokens) {
            if (token == "|") {
                has_pipe = true;
                if (!current_cmd.empty()) {
                    commands.push_back(current_cmd);
                    current_cmd.clear();
                }
            } else {
                current_cmd.push_back(token);
            }
        }
        if (!current_cmd.empty()) {
            commands.push_back(current_cmd);
        }

        if (has_pipe && !commands.empty()) {
            size_t num_commands = commands.size();
            size_t num_pipes = num_commands - 1;
            
            vector<array<int, 2>> pipes(num_pipes);
            bool pipe_error = false;

            for (size_t i = 0; i < num_pipes; i++) {
                if (pipe(pipes[i].data()) == -1) {
                    perror("pipe failed");
                    pipe_error = true;
                    break;
                }
            }
            if (pipe_error) continue;

            vector<pid_t> pids;

            for (size_t i = 0; i < num_commands; i++) {
                pid_t pid = fork();
                if (pid == 0) {
                    // Restore standard signal behaviors inside isolated pipeline children
                    signal(SIGINT, SIG_DFL);
                    signal(SIGTSTP, SIG_DFL);

                    if (i > 0) {
                        dup2(pipes[i - 1][0], STDIN_FILENO);
                    }
                    if (i < num_commands - 1) {
                        dup2(pipes[i][1], STDOUT_FILENO);
                    }

                    for (size_t j = 0; j < num_pipes; j++) {
                        close(pipes[j][0]);
                        close(pipes[j][1]);
                    }

                    run_command_node(commands[i], true);
                } else if (pid < 0) {
                    perror("fork failed");
                } else {
                    pids.push_back(pid);
                }
            }

            for (size_t j = 0; j < num_pipes; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            for (pid_t pid : pids) {
                int status;
                waitpid(pid, &status, 0);
            }
            continue;
        }

        string redirect_out_file = "";
        string redirect_err_file = "";
        bool do_redirect_out = false;
        bool do_redirect_err = false;
        bool append_out = false; 
        bool append_err = false;
        
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (tokens[i] == ">>" || tokens[i] == "1>>") {
                if (i + 1 < tokens.size()) {
                    redirect_out_file = tokens[i + 1];
                    tokens.erase(tokens.begin() + i, tokens.end());
                    do_redirect_out = true;
                    append_out = true; 
                    break;
                }
            }
            else if (tokens[i] == ">" || tokens[i] == "1>") {
                if (i + 1 < tokens.size()) {
                    redirect_out_file = tokens[i + 1];
                    tokens.erase(tokens.begin() + i, tokens.end());
                    do_redirect_out = true;
                    append_out = false; 
                    break;
                }
            }
            else if (tokens[i] == "2>") {
                if (i + 1 < tokens.size()) {
                    redirect_err_file = tokens[i + 1];
                    tokens.erase(tokens.begin() + i, tokens.end());
                    do_redirect_err = true;
                    break;
                }
            }
            else if (tokens[i] == "2>>") {
                if (i + 1 < tokens.size()) {
                    redirect_err_file = tokens[i + 1];
                    tokens.erase(tokens.begin() + i, tokens.end());
                    do_redirect_err = true;
                    append_err = true;
                    break;
                }
            }
        }

        if (tokens.empty()) {
            continue;
        }
        bool is_background = false;
        if (tokens.back() == "&") {
            is_background = true;
            tokens.pop_back();
        }
        if (tokens.empty()) {
            continue;
        }

        int saved_stdout = -1;
        if (do_redirect_out) {
            saved_stdout = dup(STDOUT_FILENO);
            int flags = O_WRONLY | O_CREAT;
            if (append_out) flags |= O_APPEND;
            else flags |= O_TRUNC;

            int fd_out = open(redirect_out_file.c_str(), flags, 0644);
            if (fd_out < 0) {
                if (saved_stdout >= 0) close(saved_stdout);
                continue;
            }
            dup2(fd_out, STDOUT_FILENO);
            close(fd_out);
        }

        int saved_stderr = -1;
        if (do_redirect_err) {
            saved_stderr = dup(STDERR_FILENO);
            int err_flags = O_WRONLY | O_CREAT;
            if (append_err) err_flags |= O_APPEND;
            else err_flags |= O_TRUNC;

            int fd_err = open(redirect_err_file.c_str(), err_flags, 0644);
            if (fd_err < 0) {
                if (saved_stderr >= 0) close(saved_stderr);
                if (saved_stdout >= 0) {
                    dup2(saved_stdout, STDOUT_FILENO);
                    close(saved_stdout);
                }
                continue;
            }
            dup2(fd_err, STDERR_FILENO);
            close(fd_err);
        }

        string cmd_name = tokens[0];
        if (cmd_name == "exit" || cmd_name == "cd" || cmd_name == "pwd" || cmd_name == "type" || cmd_name == "echo"|| cmd_name=="history"||cmd_name=="jobs"||cmd_name=="fg"||cmd_name=="bg") {
            run_command_node(tokens, false);
        } else {
            pid_t pid = fork();
            if (pid == 0) {
                // Restore standard signal hooks inside external executions
                signal(SIGINT, SIG_DFL);
                signal(SIGTSTP, SIG_DFL);
                run_command_node(tokens, true);
            } 
            else if (pid < 0) {
                perror("fork failed");
            }
            else {
                if (is_background) {
                    if (active_jobs.empty()) {
                        next_job_number = 1;
                    } else {
                        int max_num = 0;
                        for (const auto& job : active_jobs) {
                            if (job.job_num > max_num) max_num = job.job_num;
                        }
                        next_job_number = max_num + 1;
                    }

                    cout << "[" << next_job_number << "] " << pid << endl;

                    string full_cmd = "";
                    for (size_t i = 0; i < tokens.size(); ++i) {
                        full_cmd += tokens[i] + (i + 1 < tokens.size() ? " " : "");
                    }
                    full_cmd += " &";

                    BackgroundJob job = {next_job_number, pid, full_cmd};
                    active_jobs.push_back(job);
                }
                else {
                    foreground_pid = pid; // Global lock to track active running foreground job
                    int status;
                    waitpid(pid, &status, WUNTRACED);
                    foreground_pid = 0;   // Free lock
                }
            }
        }

        if (do_redirect_out) {
            dup2(saved_stdout, STDOUT_FILENO);
            close(saved_stdout);
        }
        if (do_redirect_err) {
            dup2(saved_stderr, STDERR_FILENO);
            close(saved_stderr);
        }
    }
    return 0;
}