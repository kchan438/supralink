#ifndef SUPRALINK_CDS_SUBSCRIPTIONS_H
#define SUPRALINK_CDS_SUBSCRIPTIONS_H
#include <stdint.h>

extern "C" int usleep(unsigned);

// BMW may retain a copy of a CDS delegate after removal. Its opaque cookie
// identifies one registration without keeping an address into the plugin.
template<class Entry> class CdsSubscriptions {
    static Entry*& head() { static Entry *first=0; return first; }
    static bool& busy() { static bool locked=false; return locked; }
public:
    class Guard {
        Guard(const Guard&);
        Guard& operator=(const Guard&);
    public:
        Guard() { while(__atomic_test_and_set(&busy(),__ATOMIC_ACQUIRE)) usleep(50); }
        ~Guard() { __atomic_clear(&busy(),__ATOMIC_RELEASE); }
    };
    // Callers hold a Guard for as long as they use the returned entry or
    // until they have acquired their own lifetime reference.
    static Entry* find(void *cookie) {
        uintptr_t id=reinterpret_cast<uintptr_t>(cookie);
        for(Entry *s=head();s;s=s->next) if(s->id==id) return s;
        return 0;
    }
    static void* add(Entry& s) {
        static unsigned nextId=0;
        Guard guard;
        if(++nextId==0) ++nextId;
        s.id=nextId; s.next=head(); head()=&s;
        return reinterpret_cast<void*>(static_cast<uintptr_t>(s.id));
    }
    static bool remove(Entry& s) {
        Guard guard;
        if(!s.id) return false;
        Entry **link=&head();
        while(*link!=&s) link=&(*link)->next;
        *link=s.next;
        s.next=0; s.id=0;
        return true;
    }
};
#endif
