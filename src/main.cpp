#include <bits/stdc++.h>
using namespace std;
typedef long long ll;
int main() {
    int t;
    cin>>t;
    while(t--){
        int n,k,f=0;
        cin>>n>>k;
        int arr[n],brr[n];
        for(int i=0;i<n;i++){
            cin>>arr[i];
            if(i<k){
                vis1[arr[i]]++;
            }
        }
        for(int i=0;i<n;i++){
            cin>>brr[i];
            if(i<k&&brr[i]!=-1){
                vis2[brr[i]]++;
                if(vis2[brr[i]]>vis1[brr[i]]){
                    f=1;
                }
            }
        }
        if(f){
            cout<<-1<<endl;
            continue;
        }
        vis2=vis1;
        for(int i=k;i<n;i++){
            vis1[arr[i]]++;
            vis2[arr[i-k]]--;
            if(arr[i]!=arr[i-k]){
                if(brr[i]==-1){
                    brr[i]=arr[i];
                    vis2[brr[i]]++;
                }
                else{
                    vis2[brr[i]]++;
                }
                if(brr[i-k]==-1){
                    brr[i-k]=arr[i-k];
                    vis2[brr[i-k]]--;
                }
                else{
                    vis2[brr[i-k]]--;
                }
            }
            else{
                
            }
        }
        
        set<int>s,s1;
        for(int i=0;i<k;i++){
            s.insert(arr[i]);
            s1.insert(brr[i]);
            vis1[arr[i]]=1;
            vis2[brr[i]]=1;
        }
        if(s==s1){
            int f1=0;
            for(int j=k;j<n;j++){
                s.insert(arr[j]);
                s.erase(arr[j-k]);
                s1.insert(brr[j]);
                s1.erase(brr[j-k]);
                vis1[arr[j]]=1;
                vis1[arr[j-k]]=0;
                vis2[brr[j]]=1;
                vis2[brr[j-k]]=0;
                if(vis1[arr[j]]!=vis2[arr[j]]){
                    f1=1;
                }
                else if(vis1[brr[j]]!=vis2[brr[j]]){
                    f1=1;
                }
                else if(vis1[arr[j-k]]!=vis2[arr[j-k]]){
                    f1=1;
                }
                else if(vis1[brr[j-k]]!=vis2[brr[j-k]]){
                    f1=1;
                }
            }
            if(f1){
                cout<<"NO"<<endl;
            }
            else{
                cout<<"YES"<<endl;
            }
        }
        else{
            cout<<"NO"<<endl;
        }
        
        
        
    }

    return 0;
}