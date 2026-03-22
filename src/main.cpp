#include <bits/stdc++.h>
using namespace std;
int main() {
    while(1){
        cout<<"$ ";
        string s;
        cin>>s;
        if(s=="exit"){
            break;
        }
        else if(s=="type"){
            string val;
            getline(cin,val);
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
        else if(s=="echo"){
            string val;
            getline(cin,val);
            cout<<val<<endl;
        }
        else{
            cout<<s<<": command not found"<<endl;
        }
    }

    return 0;
}