#include <bits/stdc++.h>
#include <unistd.h>
#include <sys/wait.h>
#include <libgen.h>
#include <cstring>
#include <fcntl.h>
#include <readline/readline.h>
#include <readline/history.h>
#include <dirent.h>

using namespace std;

vector<string> completion_candidates;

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

int main() {
    rl_attempted_completion_function = my_completion;
    while (1) {
        char* input = readline("$ ");
        if (!input) {
            break;
        }
        string s(input);
        free(input);

        vector<string> tokens = parse_arguments(s);
        if (tokens.empty()) {
            continue;
        }

        vector<string> cmd1, cmd2;
        if (split_pipeline(tokens, cmd1, cmd2)) {
            int pipe_fds[2];
            if (pipe(pipe_fds) == -1) {
                perror("pipe failed");
                continue;
            }

            pid_t pid1 = fork();
            if (pid1 == 0) {
                dup2(pipe_fds[1], STDOUT_FILENO);
                close(pipe_fds[0]); 
                close(pipe_fds[1]); 

                string command = cmd1[0];
                if (command == "echo") {
                    for (size_t i = 1; i < cmd1.size(); ++i) {
                        cout << cmd1[i] << (i + 1 < cmd1.size() ? " " : "");
                    }
                    cout << endl;
                    exit(0);
                } else if (command == "pwd") {
                    char ans[5000];
                    getcwd(ans, sizeof(ans));
                    cout << ans << endl;
                    exit(0);
                }

                vector<char*> args1;
                for (auto& str : cmd1) args1.push_back(&str[0]);
                args1.push_back(nullptr);

                execvp(args1[0], args1.data());
                cerr << args1[0] << ": command not found" << endl;
                exit(1);
            }

            pid_t pid2 = fork();
            if (pid2 == 0) {
                dup2(pipe_fds[0], STDIN_FILENO);
                close(pipe_fds[1]);
                close(pipe_fds[0]); 

                vector<char*> args2;
                for (auto& str : cmd2) args2.push_back(&str[0]);
                args2.push_back(nullptr);

                execvp(args2[0], args2.data());
                cerr << args2[0] << ": command not found" << endl;
                exit(1);
            }

            close(pipe_fds[0]);
            close(pipe_fds[1]);

            int status;
            waitpid(pid1, &status, 0);
            waitpid(pid2, &status, 0);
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
            }
            else {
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

        string command = tokens[0];

        if (command == "exit") {
            if (do_redirect_out) {
                dup2(saved_stdout, STDOUT_FILENO);
                close(saved_stdout);
            }
            if (do_redirect_err) {
                dup2(saved_stderr, STDERR_FILENO);
                close(saved_stderr);
            }
            break;
        }
        else if (command == "pwd") {
            char ans[5000];
            getcwd(ans, sizeof(ans));
            cout << ans << endl;
        }
        else if (command == "cd") {
            string ans = (tokens.size() > 1) ? tokens[1] : "";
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
        }
        else if (command == "type") {
            string val = (tokens.size() > 1) ? tokens[1] : "";
            if (val == "type" || val == "exit" || val == "echo" || val == "pwd" || val == "cd") {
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
        }
        else if (command == "echo") {
            for (size_t i = 1; i < tokens.size(); ++i) {
                cout << tokens[i] << (i + 1 < tokens.size() ? " " : "");
            }
            cout << endl;
        }
        else {
            pid_t pid = fork();
            if (pid == 0) {
                vector<char*> args;
                for (auto& str : tokens) args.push_back(&str[0]);
                args.push_back(nullptr);
                execvp(args[0], args.data());
                cerr << args[0] << ": command not found" << endl;
                exit(1);
            }
            int status;
            waitpid(pid, &status, 0);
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