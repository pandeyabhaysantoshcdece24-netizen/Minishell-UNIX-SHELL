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
  else if(s.substr(0,4)=="echo"){
    int n=s.size();
   s=s.substr(5,n-5);
   cout<<s<<endl;
  }
  else{
    cout<<s<<": command not found"<<endl;
  }
  
  }
}
