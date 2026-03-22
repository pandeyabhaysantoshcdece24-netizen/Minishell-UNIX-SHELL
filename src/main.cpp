#include <bits/stdc++.h>
using namespace std;
int main() {
    while(1){
        cout<<"$ ";
        string s;
        getline(cin,s);
        if(s=="exit"){
            break;
        }
        else if(s.substr(0,4)=="type"){
            string val;
            for(int i=5;i<s.size();i++){
                val+=s[i];
            }
            if(val=="type"||val=="exit"||val=="echo"){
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
            cout<<s<<": command not found"<<endl;
        }
    }

    return 0;
}