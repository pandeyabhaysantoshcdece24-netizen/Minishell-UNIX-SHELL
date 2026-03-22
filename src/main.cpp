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
            string s1=s.substr(5);
            if(s1=="type"||s1=="exit"||s1=="echo"){
                cout<<s1<<" is a shell builtin"<<endl;
            }
            else{
                cout<<s1<<": not found"<<endl;
            }
        }
        else if(s.substr(0,4)=="echo"){
            cout<<s.substr(5)<<endl;
        }
        else{
            cout<<s<<": command not found"<<endl;
        }
    }

    return 0;
}