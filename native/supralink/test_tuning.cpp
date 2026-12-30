#include <cassert>
#include <poll.h>
#include <stdint.h>
#include "tuning_process.h"
#include <cstdio>
#include <cstring>
#include "tuning_session.h"
#include "bm3_view.h"
#include "mhd_view.h"
#include "mg_view.h"

int main() {
    tuning::Process process;
    int fds[2];
    assert(!pipe(fds));
    process.attach(-1,fds[0],100,10);
    assert(process.busy() && !process.complete(11));
    assert(write(fds[1],"Current ",8)==8 && !process.complete(12));
    assert(write(fds[1],"map: 3\n",7)==7);
    close(fds[1]);
    assert(process.complete(13) && !strcmp(process.line,"Current map: 3"));
    assert(!process.busy() && !process.complete(14));
    assert(!pipe(fds));
    process.attach(-1,fds[0],100,10);
    assert(write(fds[1],"MO",2)==2 && !process.complete(11) && !process.most);
    assert(write(fds[1],"ST\nMap ",7)==7 && !process.complete(12) && process.most);
    assert(write(fds[1],"slot: 2\n",8)==8);
    close(fds[1]);
    assert(process.complete(13) && process.most && !strcmp(process.line,"Map slot: 2"));
    assert(!pipe(fds));
    process.attach(-1,fds[0],100,10);
    assert(write(fds[1],"MOST\n",5)==5);
    close(fds[1]);
    assert(process.complete(13) && process.most && strstr(process.line,"unknown"));
    assert(!pipe(fds));
    process.attach(-1,fds[0],5300,10);
    assert(!process.most);
    process.cancel(100);
    assert(!process.complete(11));
    process.cancel(5300);
    assert(process.complete(12) && strstr(process.line,"unknown"));
    close(fds[1]);
    assert(!pipe(fds));
    process.attach(-1,fds[0],100,10);
    assert(process.complete(100000) && strstr(process.line,"Timed out"));
    close(fds[1]);
    // The worker can finish between leaving the screen and draining its pipe.
    assert(!pipe(fds));
    process.attach(-1,fds[0],100,10);
    assert(write(fds[1],"Current map: 2",14)==14);
    close(fds[1]);
    process.cancel(100);
    assert(process.complete(12) && strstr(process.line,"unknown"));
    const char path[]="test-tuning-suite", temp[]="test-tuning.tmp";
    remove(path);
    assert(tuning::load(path)==0);
    for(unsigned i=0;i<=4;++i) {
        FILE* file=fopen(path,"wb");
        assert(file && fwrite(&i,4,1,file)==1 && !fclose(file));
        assert(tuning::load(path)==(i<4?i:0));
    }
    assert(tuning::writeText(path,temp,"12345"));
    assert(!tuning::load(path));
    assert(tuning::writeText(path,temp,"MGF73 GEN2\n"));
    char profile[32];
    int n=tuning::readText(path,profile,sizeof profile);
    assert(mgui::parseProfile(profile,n)==1);
    assert(mgui::parseProfile(profile,n-2)==mgui::None);
    tuning::Session s;
    assert(!s.foreground(5300,0,true));    // delayed after Back
    assert(!s.foreground(4510,5300,false));
    assert(s.foreground(4510,4510,false));
    assert(!s.foreground(100,0,false));   // dashboard hidden or changing
    assert(!s.foreground(100,5300,true)); // Options over dashboard
    assert(s.foreground(100,0,true));
    assert(!s.allowed(tuning::Mhd,false));
    assert(s.choose(1,false,path,temp));
    assert(s.allowed(1,false) && !s.allowed(2,false) && !s.allowed(1,true));
    assert(s.toggleLock(1,false,path,temp));
    assert(s.locked(1) && !s.locked(2) && tuning::loadLocks(path)==s.locks);
    assert(!s.toggleLock(2,false,path,temp));
    assert(!s.choose(0,true,path,temp) && !s.choose(2,true,path,temp));
    assert(!s.choose(4,false,path,temp));
    assert(!s.choose(2,false,path,"/dev/null/unwritable"));
    assert(tuning::setting()==1);
    s.mhd.map=3;
    mgui::setProfile(s.mg,1);
    assert(s.choose(2,false,path,temp) && tuning::load(path)==2);
    assert(s.mhd.map==mhdui::None && s.mg.profile==1);
    assert(!strcmp(s.menuStatus(4512,s.bm3.text),"Current map unknown"));
    assert(!*s.menuStatus(4522,"")); // unrelated submenu
    bm3ui::sending(s.bm3,bm3ui::CURRENT_MAP,0);
    assert(!strcmp(s.menuStatus(4512,s.bm3.text),"Reading current map..."));
    bm3ui::finish(s.bm3,"Current map: 2");
    assert(s.bm3.map==2 && s.bm3.text[0]);
    assert(!strcmp(s.menuStatus(4512,s.bm3.text),"Current map: 2"));
    assert(s.leavePage() && s.bm3.map==bm3ui::None && !s.bm3.text[0]);
    assert(!strcmp(s.menuStatus(4512,s.bm3.text),"Current map unknown"));
    s.bm3.map=2;
    assert(s.choose(3,false,path,temp) && s.bm3.map==bm3ui::None);
    assert(s.mg.profile==1 && !s.locked(3));
    assert(!strcmp(s.menuStatus(4712,""),"Gen 2 selected."));
    assert(!strcmp(s.menuStatus(4712,"HSFZ unavailable."),"HSFZ unavailable."));
    assert(!strcmp(tuning::Session().menuStatus(4712,""),"Choose a DME profile"));
    mgui::sending(s.mg,mgui::STATUS,0);
    mgui::finish(s.mg,"Map slot: 2");
    assert(s.mg.setting[mgui::MAP]==2 && s.mg.text[0]);
    assert(s.leavePage() && s.mg.setting[mgui::MAP]==mgui::None && !s.mg.text[0]);
    assert(s.mg.profile==1);
    s.mg.setting[mgui::MAP]=2;
    assert(s.choose(0,false,path,temp) && !s.allowed(3,false));
    assert(!tuning::load(path) && s.mg.setting[mgui::MAP]==mgui::None);
    assert(s.choose(1,false,path,temp) && s.locked(1) && s.mhd.map==mhdui::None);
    remove(path);
}
