#include <bits/stdc++.h>
#include <unistd.h>
#include <sys/wait.h>
using namespace std;
int main() {
    while(1){
        cout<<"$ ";
        string s;
        getline(cin,s);
        if(s=="exit"){
            break;
        }
        else if(s=="pwd"){
            char ans[5000];
            if(getcwd(ans,sizeof(ans))!=NULL){
                cout<<ans<<endl;
            }
        }
        else if(s.substr(0,4)=="type"){
            string val;
            for(int i=5;i<s.size();i++){
                val+=s[i];
            }
            if(val=="type"||val=="exit"||val=="echo"||val=="pwd"){
                cout<<val<<" is a shell builtin"<<endl;
            }
            else{
                string path=getenv("PATH");
                stringstream ss(path);
                string dir;
                int found=0;
                while(getline(ss,dir,':')){
                    string ans=dir+'/'+val;
                    if(access(ans.c_str(),X_OK)==0){
                        cout<<val<<" is "<<ans<<endl;
                        found=1;
                        break;
                    }
                }
                if(!found){
                    cout<<val<<": not found"<<endl;
                }
            }
        }
        else if(s.substr(0,4)=="echo"){
            string val;
            for(int i=5;i<s.size();i++){
                val+=s[i];
            }
            cout<<val<<endl;
        }
        else{
            stringstream ss(s);
            vector<string>tokens;
            string token;
            while(ss>>token){
                tokens.push_back(token);
            }
            if(tokens.empty()){
                continue;
            }
            vector<char*>args;
            for(string &p:tokens){
                args.push_back((char*)p.c_str());
            }
            args.push_back(NULL);
            pid_t pi=fork();
            if(pi==0){
                execvp(args[0],args.data());
                cout<<tokens[0]<<": command not found"<<endl;
                exit(1);
            }
            else if(pi>0){
                waitpid(pi,NULL,0);
            }
        }
    }

    return 0;
}