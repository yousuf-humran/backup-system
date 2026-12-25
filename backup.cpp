#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
using namespace std;



struct bckp{
    string fr;
string to;
};

bckp files[10000];
int total=0;
atomic<int> pos(0);
atomic<int> cop(0);
atomic<int> skp(0);
atomic<int> fld(0);



void scan(string fr,string to){
    mkdir(to.c_str(),0755);
    struct stat folder;
    if(lstat(to.c_str(),&folder)!=0){
        perror(to.c_str());
        fld++;

        return;
    }
    if(!S_ISDIR(folder.st_mode)){
        cerr<<to<<": not a folder"<<endl;
        fld++;
        return;
    }

    DIR* drtry=opendir(fr.c_str());
    if(drtry==NULL){

        perror(fr.c_str());
        fld++;
        return;



    }

    dirent* item;

    while((item=readdir(drtry))!=NULL){
        string nm=item->d_name;
        if(nm=="."||nm==".."){

            continue;
        }

        string src=fr+"/"+nm;
        string dst=to+"/"+nm;
        struct stat info;
        if(lstat(src.c_str(),&info)!=0){
            perror(src.c_str());
            fld++;

            continue;
        }

        if(S_ISDIR(info.st_mode)){
            scan(src,dst);
        }
        else if(S_ISREG(info.st_mode)){
            if(total<10000){
                files[total].fr=src;
                files[total].to=dst;
                total++;
            }


            else{
                cerr<<src<<": file limit reached"<<endl;
                fld++;
            }
        }
        else{
            cerr<<src<<": not a regular file, ignored"<<endl;
        }


    }


    closedir(drtry);
}



bool cfiles(string fr,string to,struct stat info){
    FILE* in=fopen(fr.c_str(),"rb");
    if(in==NULL){
        return false;
    }

    string tmp=to.substr(0,to.rfind('/'))+"/.bcktmp-XXXXXX";
    int fd=mkstemp(&tmp[0]);
    if(fd<0){
        fclose(in);
        return false;
    }
    FILE* out=fdopen(fd,"wb");


    if(out==NULL){
        close(fd);
        unlink(tmp.c_str());
        fclose(in);
        return false;
    }




    char bfr[50000];
    bool ok=true;
    int n=fread(bfr,1,sizeof(bfr),in);
    while(n>0){
        int w=fwrite(bfr,1,n,out);
        if(w!=n){
            ok=false;
            break;
        }


        n=fread(bfr,1,sizeof(bfr),in);
    }

    if(ferror(in)){
        ok=false;
    }
    fclose(in);
    if(fclose(out)!=0){
        ok=false;
    }



    if(ok){


        chmod(tmp.c_str(),info.st_mode&0777);
        timespec times[2];
        times[0]=info.st_atimespec;
        times[1]=info.st_mtimespec;
        if(utimensat(AT_FDCWD,tmp.c_str(),times,0)!=0){
            ok=false;
        }


    }
    if(ok){
        if(rename(tmp.c_str(),to.c_str())!=0){
            ok=false;
        }


    }

    if(!ok){

        unlink(tmp.c_str());

    }
    
    
    
    
    return ok;
}

bool same(struct stat a,struct stat b){
    if(!S_ISREG(b.st_mode)){


        return false;
    }
    if(a.st_size!=b.st_size){
        return false;


    }
    // pendrives (FAT32/exFAT) store file times less precisely than the Mac
    long long diff=a.st_mtimespec.tv_sec-b.st_mtimespec.tv_sec;
    return llabs(diff)<=2;
}

void mac(){
    while(true){
        int i=pos++;
        if(i>=total){
            break;
        }

        struct stat src;
        struct stat dst;
        if(stat(files[i].fr.c_str(),&src)!=0){
            perror(files[i].fr.c_str());
            fld++;
            continue;

        }

        if(lstat(files[i].to.c_str(),&dst)==0){
            if(same(src,dst)){
                skp++;
                continue;
            }
        }

        if(cfiles(files[i].fr,files[i].to,src)){
            cop++;
        }
        else{
            cerr<<files[i].fr<<": copy failed"<<endl;
            fld++;
        }
    }
}

int main(int argc,char* argv[]){
    if(argc<3){
        cout<<"use ./app"<<endl;
        return 1;
    }

    string first=argv[1];
    string second=argv[2];
    while(!first.empty()&&first.back()=='/'){
        first.pop_back();
    }
    while(!second.empty()&&second.back()=='/'){
        second.pop_back();
    }
    if(first!="main"||second!="backup_files"){
        cout<<"main for main files which files will be backed up"<<endl;
        return 1;
    }

    bool watch=false;
    int count=4;
    if(argc>3){
        string option=argv[3];
        if(option=="watch"){
            watch=true;
        }
        else{
            count=atoi(argv[3]);
        }
    }
    if(count<1){
        count=4;
    }
    if(count>16){
        count=16;
    }

    char a[4096];
    char b[4096];
    if(realpath(first.c_str(),a)==NULL){
        perror(first.c_str());
        return 1;
    }
    mkdir(second.c_str(),0755);
    if(realpath(second.c_str(),b)==NULL){
        perror(second.c_str());
        return 1;
    }
    string src=a;
    string trgt=b;
    string check=trgt+"/";
    if(check.find(src+"/")==0){
        cout<<"backup folder cant be inside the source folder"<<endl;
        return 1;
    }

    if(watch){
        cout<<"watching..... press ctrl+c to stop it"<<endl;
    }

    while(true){
        total=0;
        pos=0;
        cop=0;
        skp=0;
        fld=0;

        
        
        chrono::steady_clock::time_point start=chrono::steady_clock::now();
        scan(src,trgt);

        thread th[16];
        for(int i=0;i<count;i++){
            th[i]=thread(mac);


        }


        for(int i=0;i<count;i++){
            th[i].join();


        }

        chrono::duration<double> taken=chrono::steady_clock::now()-start;
        if(!watch||cop>0||fld>0){
            cout<<"copied: "<<cop<<endl;
            cout<<"skipped: "<<skp<<endl;
            cout<<"failed: "<<fld<<endl;
            cout<<"time: "<<taken.count()<<" s"<<endl;
        }


        if(!watch){


            break;
        }
        sleep(2);
    }

    if(fld>0){
        return 1;
    }
    return 0;
}
