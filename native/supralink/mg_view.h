#ifndef SUPRALINK_MG_VIEW_H
#define SUPRALINK_MG_VIEW_H

// What the MG Flasher page and Options > MG Flasher controls show. The
// requests are those of iDriveDeck's MG Flasher menu (mg_flasher.cpp): one run
// of its worker (mg_flasher_worker.c, the collector's one-shot --mg mode) per
// request, with the DME profile chosen under Options. The worker prints one
// line per setting it reads, or one line for a command. As in the original,
// Options and the page show the same first status line. Settings the worker read or verified light
// their radio indicators and page tiles. Every field is 32-bit or text so the
// screen can hash the view.
namespace mgui {
enum { None=0xffu, TEXT=128 };
// The groups of the original menu, numbered as its status models 50+group.
enum Group { STATUS=0, MAP, BURBLES, COOLING, ANTILAG, EXHAUST, VALET, ETHANOL, ETHANOL_VALUE, RADIATOR, GROUPS };
inline const char* mode(unsigned group) {
    static const char* const modes[GROUPS]={"--status","--map","--burbles","--cooling","--antilag","--exhaust",
                                            "--valet","--ethanol-enable","--ethanol-value","--radiator"};
    return group<GROUPS?modes[group]:"";
}
// The choices of each group in the original menu (mg_menu_routes.inc): the
// first worker value, how many and the step. Refresh sends --status 0; antilag
// sends 15-60 (1,500-6,000 RPM) and the ethanol value 0-100 % in steps of 5.
struct Choices { unsigned char first, count, step; };
static const Choices choices[GROUPS]={
    {0,1,1},{0,5,1},{0,6,1},{0,2,1},{15,46,1},{0,3,1},{0,2,1},{0,2,1},{0,21,5},{0,3,1}};
// Requests in menu order: Refresh, then each group's choices, then the three
// DME profiles (Gen 1, Gen 2, disable live controls).
enum { COMMANDS=91, PROFILES=3, REQUESTS=COMMANDS+PROFILES };
inline unsigned firstRequest(unsigned group) {
    unsigned n=0;
    for(unsigned g=0;g<group && g<GROUPS;++g) n+=choices[g].count;
    return n;
}
inline unsigned groupOf(unsigned request) {
    for(unsigned g=0;g<GROUPS;++g) {
        if(request<choices[g].count) return g;
        request-=choices[g].count;
    }
    return None;
}
inline unsigned valueOf(unsigned request) {
    const unsigned g=groupOf(request);
    return g==None?unsigned(None):choices[g].first+(request-firstRequest(g))*choices[g].step;
}
// The request for a group's value, None when the menu has no such choice.
inline unsigned request(unsigned group,unsigned value) {
    if(group>=GROUPS || value<choices[group].first) return None;
    const unsigned offset=value-choices[group].first;
    if(offset%choices[group].step || offset/choices[group].step>=choices[group].count) return None;
    return firstRequest(group)+offset/choices[group].step;
}

struct View {
    unsigned setting[GROUPS];   // per group: the value read or verified, None if unknown
    unsigned profile;           // 0 Gen 1, 1 Gen 2, 2 live controls disabled, None for none
    unsigned group, value;      // the request on the wire, group None when idle
    unsigned band;              // the topic screen's ink band for the page's status line
    char text[TEXT];
};

// The page's text: the topic glyphs are ASCII, so the en dash of the
// worker's "7.3–7.3.4" becomes a hyphen there; Options shows it as it is.
inline void setText(View& v,const char* text) {
    unsigned i=0;
    for(;*text && *text!='\n' && i+1<TEXT;++i) {
        if((unsigned char)text[0]==0xe2 && (unsigned char)text[1]==0x80 && (unsigned char)text[2]==0x93) {
            v.text[i]='-'; text+=3;
        } else v.text[i]=*text++;
    }
    for(;i<TEXT;++i) v.text[i]=0;
}
inline void forget(View& v) { for(unsigned g=0;g<GROUPS;++g) v.setting[g]=None; }
inline View idle() {
    View v;
    forget(v);
    v.profile=v.group=v.value=None;
    v.band=0;
    setText(v,"");
    return v;
}
inline bool busy(const View& v) { return v.group!=None; }

// The original plugin's texts while a request runs and when it cannot start.
inline const char* progress(unsigned group) {
    return group==STATUS?"Reading Custom Code settings...":"Sending live command...";
}
inline void sending(View& v,unsigned group,unsigned value) {
    v.group=group; v.value=value; v.band=5;
    setText(v,progress(group));
}
static const char notStartedText[]="Could not start diagnostics";
static const char emptyText[]="No result received from diagnostics";
inline void notStarted(View& v) {
    v.group=None; v.band=3;
    setText(v,notStartedText);
}

// The DME profile file the worker reads (load_generation in mg_flasher_worker.c),
// and the original texts for the profile status line.
inline const char* profileText(unsigned profile) {
    static const char* const texts[PROFILES]={"MGF73 GEN1\n","MGF73 GEN2\n","disabled\n"};
    return profile<PROFILES?texts[profile]:"";
}
inline unsigned parseProfile(const char* text,unsigned size) {
    for(unsigned p=0;p<PROFILES;++p) {
        const char* t=profileText(p);
        unsigned i=0;
        while(i<size && t[i] && t[i]==text[i]) ++i;
        if(i==size && !t[i]) return p;
    }
    return None;
}
inline const char* profileSaved(unsigned profile) {
    static const char* const labels[PROFILES]={"Gen 1 selected.","Gen 2 selected.","Live controls disabled."};
    return profile<PROFILES?labels[profile]:"Could not save the DME profile.";
}
// Another generation reads other addresses: what the page knew no longer holds.
inline void setProfile(View& v,unsigned profile) {
    if(profile!=v.profile) forget(v);
    v.profile=profile;
}

namespace detail {
inline bool starts(const char* s,const char* prefix) {
    while(*prefix) if(*s++!=*prefix++) return false;
    return true;
}
// The line at s (up to its end of line) is text.
inline bool line(const char* s,const char* text) {
    while(*text) if(*s++!=*text++) return false;
    return !*s || *s=='\n' || *s=='\r';
}
inline bool contains(const char* s,const char* part) {
    for(;*s && *s!='\n';++s) if(starts(s,part)) return true;
    return false;
}
// One of names at s, as a line: its index, None otherwise.
inline unsigned named(const char* s,const char* const* names,unsigned count) {
    for(unsigned i=0;i<count;++i) if(line(s,names[i])) return i;
    return None;
}
// A decimal number at s, which then points past it; None without digits.
inline unsigned number(const char*& s) {
    if(*s<'0' || *s>'9') return None;
    unsigned n=0;
    while(*s>='0' && *s<='9' && n<100000) n=n*10+unsigned(*s++-'0');
    return n;
}
// The value a describe() line of the worker gives a group, None when it
// reads "unavailable" or falls between the menu's choices.
inline unsigned parse(unsigned group,const char* s) {
    static const char* const onOff[]={"Off","On"};
    static const char* const burbles[]={"OEM","App Slider","Level 1","Level 2","Level 3","Off"};
    static const char* const flap[]={"OEM","Closed","Open"};
    unsigned n;
    switch(group) {
    case MAP: n=number(s); return line(s,"")?n:unsigned(None);
    case BURBLES: return named(s,burbles,6);
    case COOLING: case VALET: case ETHANOL: return named(s,onOff,2);
    case EXHAUST: case RADIATOR: return named(s,flap,3);
    case ANTILAG:
        n=number(s);
        return n!=None && line(s," RPM") && n%100==0?n/100:unsigned(None);
    case ETHANOL_VALUE:
        n=number(s);
        return n!=None && line(s,".00%")?n:unsigned(None);
    default: return None;
    }
}
}

// The labels the worker writes before each setting, by group.
inline const char* settingLabel(unsigned group) {
    static const char* const labels[GROUPS]={"","Map slot","Burbles","Max Cooling","Antilag RPM","Exhaust flap",
                                             "Valet mode","Ethanol override","Ethanol override value","Radiator flap"};
    return group<GROUPS?labels[group]:"";
}
// "<label>: <value>": the group it reports and the value, false for other lines.
inline bool reading(const char* line,unsigned& group,unsigned& value) {
    for(unsigned g=MAP;g<GROUPS;++g) {
        const char* label=settingLabel(g);
        if(!detail::starts(line,label)) continue;
        const char* rest=line;
        while(*label++) ++rest;
        if(!detail::starts(rest,": ")) continue;
        group=g; value=detail::parse(g,rest+2);
        return true;
    }
    return false;
}

// The worker's whole output, without its last line ending. Each message is one
// of mg_flasher_worker.c; test_mg_view.cpp checks that every one is known.
inline void finish(View& v,const char* output) {
    using namespace detail;
    const unsigned group=v.group;
    v.group=None;
    setText(v,*output?output:emptyText);
    unsigned g, value;
    if(group==STATUS) forget(v);
    if(!*output) {
        if(group<GROUPS) v.setting[group]=None;
        v.band=3; return;
    }
    if(starts(output,"Verified: ") && reading(output+10,g,value)) {
        v.setting[g]=value; v.band=2;
    } else if(reading(output,g,value)) {
        // The settings Refresh reads, one per line; the first gives the band.
        v.band=value!=None?2:3;
        for(const char* s=output;*s;) {
            if(reading(s,g,value)) v.setting[g]=value;
            while(*s && *s!='\n') ++s;
            if(*s) ++s;
        }
    } else if(line(output,"HSFZ unavailable. Check gateway IP.") || line(output,"ENET and MOST unavailable.") || starts(output,"Multiple gateways.")) {
        forget(v); v.band=4;
    } else {
        // A command the DME may have applied without a readback is unknown again.
        if(group<GROUPS && group!=STATUS && (contains(output,"unconfirmed") || contains(output,"did not verify") || contains(output,"unknown")))
            v.setting[group]=None;
        v.band=3;   // refused, rejected, busy, no profile, or Gen 2 only
    }
}

inline bool active(const View& v,unsigned request) {
    if(request>=COMMANDS) return request<REQUESTS && v.profile==request-COMMANDS;
    const unsigned g=groupOf(request);
    return g!=STATUS && g!=None && v.setting[g]==valueOf(request);
}

// Touch tiles on the page, on the MHD+ tile boxes: map slot 1-4, Max Cooling
// on, exhaust flap open and closed. Pressing a lit tile releases it: the
// active slot goes to slot 0, Max Cooling off, the flap back to OEM.
enum { TILES=7 };
inline unsigned press(const View& v,unsigned tile) {
    switch(tile) {
    case 4: return request(COOLING,v.setting[COOLING]==1?0:1);
    case 5: return request(EXHAUST,v.setting[EXHAUST]==2?0:2);
    case 6: return request(EXHAUST,v.setting[EXHAUST]==1?0:1);
    default: return tile<4?request(MAP,v.setting[MAP]==tile+1?0:tile+1):unsigned(None);
    }
}
inline bool lit(const View& v,unsigned tile) {
    switch(tile) {
    case 4: return v.setting[COOLING]==1;
    case 5: return v.setting[EXHAUST]==2;
    case 6: return v.setting[EXHAUST]==1;
    default: return tile<4 && v.setting[MAP]==tile+1;
    }
}
// The tile of the request on the wire; a release marks the lit tile.
inline unsigned pendingTile(const View& v) {
    if(v.group==MAP) {
        const unsigned slot=v.value?v.value:v.setting[MAP];
        return slot>=1 && slot<=4?slot-1:unsigned(None);
    }
    if(v.group==COOLING) return 4;
    if(v.group==EXHAUST) {
        const unsigned flap=v.value?v.value:v.setting[EXHAUST];
        return flap==2?5u:flap==1?6u:unsigned(None);
    }
    return None;
}
// What the cards show beside their captions; empty while unknown.
inline const char* slotState(const View& v) { return v.setting[MAP]==0?"SLOT 0":""; }
inline const char* coolingState(const View& v) {
    return v.setting[COOLING]==0?"OFF":v.setting[COOLING]==1?"ON":"";
}
inline const char* flapState(const View& v) {
    return v.setting[EXHAUST]==0?"OEM":v.setting[EXHAUST]==1?"CLOSED":v.setting[EXHAUST]==2?"OPEN":"";
}
// The status line; an empty text before the first request.
inline const char* status(const View& v,int& band) {
    if(!v.text[0]) { band=0; return "Choose a slot or setting"; }
    band=int(v.band);
    return v.text;
}
}
#endif
