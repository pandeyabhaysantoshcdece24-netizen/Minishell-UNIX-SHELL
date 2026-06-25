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

using namespace std;

struct BackgroundJob{
    int job_num;
    pid_t pid;  
    string command;
};

vector<string> completion_candidates;
static int history_synced_count = 0;
static int next_job_number = 1;
static vector<BackgroundJob> active_jobs;
void reap_background_jobs() {
    size_t total_jobs = active_jobs.size();
    if (total_jobs == 0) return;

    vector<BackgroundJob> remaining_jobs;

    for (size_t i = 0; i < total_jobs; i++) {
        auto& job = active_jobs[i];
        
        int status;
        pid_t result = waitpid(job.pid, &status, WNOHANG);

        if (result > 0) {
            // It just exited! Format and print it immediately to preserve sequence order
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
                 
            // Since it is "Done", we DO NOT push it to remaining_jobs (it gets deleted)
        } else {
            // Still running, keep tracking it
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

bool split_pipeline(const vector<string>& tokens, vector<string>& cmd1, vector<string>& cmd2) {
    for (size_t i = 0; i < tokens.size(); i++) {
        if (tokens[i] == "|") {
            cmd1.assign(tokens.begin(), tokens.begin() + i);
            cmd2.assign(tokens.begin() + i + 1, tokens.end());
            return true;
        }
    }
    return false;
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
                // Only running jobs survive for the NEXT prompt/command
                remaining_jobs.push_back(job);
            }

            // Markers are calculated based on the snapshot index order
            char marker = ' '; 
            if (i == total_jobs - 1) marker = '+';
            else if (i == total_jobs - 2) marker = '-';

            int spaces_needed = 24 - current_status.length();
            string status_padding(spaces_needed, ' ');

            cout << "[" << job.job_num << "]" << marker << "  " 
                 << current_status << status_padding 
                 << job.command << endl;
        }

        // Overwrite global tracker with the survivors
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

        // 1. Parse target job number (e.g., "fg 2" or "fg %2" if it has a percent sign)
        string job_str = cmd_tokens[1];
        if (job_str[0] == '%') job_str = job_str.substr(1);
        int target_job = stoi(job_str);

        // 2. Linear search to find the job in our global vector
        for (auto it = active_jobs.begin(); it != active_jobs.end(); ++it) {
            if (it->job_num == target_job) {
                // Wake up the process using a standard Unix signal
                kill(it->pid, SIGCONT);

                if (command == "fg") {
                    // Print the command name without the trailing '&' as bash does
                    string clear_cmd = it->command;
                    if (clear_cmd.size() >= 2 && clear_cmd.substr(clear_cmd.size() - 2) == " &") {
                        clear_cmd = clear_cmd.substr(0, clear_cmd.size() - 2);
                    }
                    cout << clear_cmd << endl;

                    // Synchronously block the shell loop until this process completes
                    int status;
                    waitpid(it->pid, &status, 0);

                    // Since it finished in the foreground, erase it from our tracking vector
                    active_jobs.erase(it);
                } else {
                    // For bg: Just print the job info and let it run asynchronously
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
        if (val == "type" || val == "exit" || val == "echo" || val == "pwd" || val == "cd"||val=="history"||val=="jobs") {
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
        // 1. Calculate total entries in history
        int total_entries = 0;
        while (list[total_entries] != nullptr) {
            total_entries++;
        }

        // 2. Determine where to start printing
        int start_index = 0; 
        if (cmd_tokens.size() > 1) {
            try {
                // Parse <n> from the argument (e.g., history 2)
                int n = stoi(cmd_tokens[1]);
                if (n > 0 && n < total_entries) {
                    start_index = total_entries - n;
                }
            } catch (...) {
                // If parsing fails (e.g., non-numeric argument), default to showing everything
                start_index = 0;
            }
        }

        // 3. Print from the calculated start_index to the end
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
    rl_attempted_completion_function = my_completion;
    char* histfile_env = getenv("HISTFILE");
    if (histfile_env) {
        read_history(histfile_env);
        
        // Synchronize our tracker bookmark so we know what's already saved
        HIST_ENTRY **list = history_list();
        if (list) {
            int total = 0;
            while (list[total] != nullptr) total++;
            history_synced_count = total;
        }
    }
    while (1) {
        reap_background_jobs();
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

        
        // 1. CHANGER: Identify if a pipeline exists and parse all pipeline segments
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

        // 2. CHANGER: Handle Multi-stage Pipeline Execution (N >= 2 commands)
        if (has_pipe && !commands.empty()) {
            size_t num_commands = commands.size();
            size_t num_pipes = num_commands - 1;
            
            // Vector to hold all the pipe file descriptors: pipes[i][0] and pipes[i][1]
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
                if (pid == 0) { // -------- CHILD PROCESS --------
                    // If not the first command, read input from the previous pipe's read end
                    if (i > 0) {
                        dup2(pipes[i - 1][0], STDIN_FILENO);
                    }
                    // If not the last command, output to the current pipe's write end
                    if (i < num_commands - 1) {
                        dup2(pipes[i][1], STDOUT_FILENO);
                    }

                    // CRITICAL: Close all duplicated pipe ends in the child
                    for (size_t j = 0; j < num_pipes; j++) {
                        close(pipes[j][0]);
                        close(pipes[j][1]);
                    }

                    // Execute using your existing runner function
                    run_command_node(commands[i], true);
                } else if (pid < 0) {
                    perror("fork failed");
                } else {
                    pids.push_back(pid);
                }
            }

            // -------- PARENT PROCESS --------
            // CRITICAL: Parent must close all pipe descriptors so children receive EOF properly
            for (size_t j = 0; j < num_pipes; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            // Wait for all spawned child processes to clean up execution
            for (pid_t pid : pids) {
                int status;
                waitpid(pid, &status, 0);
            }
            continue;
        }

        // --- EVERYTHING BELOW REMAINS THE SAME (REDIRECTIONS & SINGLE COMMAND RUNNERS) ---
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
        bool is_background=false;
        if(tokens.back()=="&"){
            is_background=true;
            tokens.pop_back();
        }
        if(tokens.empty()){
            continue;
        }

        int saved_stdout = -1;
        if (do_redirect_out) {
            saved_stdout = dup(STDOUT_FILENO);
            int flags = O_WRONLY | O_CREAT;
            if (append_out) {
                flags |= O_APPEND;
            } else {
                flags |= O_TRUNC;
            }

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
            if (append_err) {
                err_flags |= O_APPEND;
            } else {
                err_flags |= O_TRUNC;
            }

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
        if (cmd_name == "exit" || cmd_name == "cd" || cmd_name == "pwd" || cmd_name == "type" || cmd_name == "echo"|| cmd_name=="history"||cmd_name=="jobs") {
            run_command_node(tokens, false);
        } else {
            pid_t pid = fork();
            if (pid == 0) {
                run_command_node(tokens, true);
            } 
            else if (pid < 0) {
                perror("fork failed");}
            else {
                if (is_background) {
                    if (active_jobs.empty()) {
                        next_job_number = 1;
                    } else {
                        int max_num = 0;
                        for (const auto& job : active_jobs) {
                            if (job.job_num > max_num) {
                                max_num = job.job_num;
                            }
                        }
                        next_job_number = max_num + 1;
                    }
                    // --------------------------------------------------

                    cout << "[" << next_job_number << "] " << pid << endl;

                    string full_cmd = "";
                    for (size_t i = 0; i < tokens.size(); ++i) {
                        full_cmd += tokens[i] + (i + 1 < tokens.size() ? " " : "");
                    }
                    full_cmd += " &";

                    BackgroundJob job = {next_job_number, pid, full_cmd};
                    active_jobs.push_back(job);
                }
                else{
                    int status;
                    waitpid(pid, &status, 0);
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