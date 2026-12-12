#ifndef SUPRALINK_CDS_PERCENT_H
#define SUPRALINK_CDS_PERCENT_H
#include <stddef.h>
#include <stdint.h>
#include <float.h>

// Bounded JSON reader from supra-can/native/head_unit/telemetry_core.c.
namespace cds_percent {
#define NODE_LIMIT 48
#define DEPTH_LIMIT 8
#define NO_NODE (-1)

enum json_kind { J_OBJECT, J_ARRAY, J_NUMBER, J_STRING, J_TRUE, J_FALSE, J_NULL };
struct node {
    enum json_kind kind;
    size_t start, end, key_start, key_end;
    int child, next;
};
struct parser {
    const unsigned char *text;
    size_t length, position;
    int count;

    struct node nodes[NODE_LIMIT];
};

static int digit(unsigned c) { return c >= '0' && c <= '9'; }
static int hex(unsigned c)
{
    if (digit(c)) return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
    return -1;
}
static void whitespace(struct parser *p)
{
    while (p->position < p->length) {
        unsigned c = p->text[p->position];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
        ++p->position;
    }
}

/* Decode one JSON string character. Called only inside a bounded string. */
static int character(const unsigned char *s, size_t end, size_t *pos, uint32_t *cp)
{
    uint32_t c, value;
    unsigned need, i;
    if (*pos >= end) return 0;
    c = s[(*pos)++];
    if (c == '\\') {
        if (*pos >= end) return 0;
        c = s[(*pos)++];
        switch (c) {
        case '"': case '\\': case '/': *cp = c; return 1;
        case 'b': *cp = 8; return 1;
        case 'f': *cp = 12; return 1;
        case 'n': *cp = 10; return 1;
        case 'r': *cp = 13; return 1;
        case 't': *cp = 9; return 1;
        case 'u': break;
        default: return 0;
        }
        if (end - *pos < 4) return 0;
        value = 0;
        for (i = 0; i < 4; ++i) {
            int h = hex(s[(*pos)++]);
            if (h < 0) return 0;
            value = value * 16u + (unsigned)h;
        }
        if (value >= 0xdc00u && value <= 0xdfffu) return 0;
        if (value >= 0xd800u && value <= 0xdbffu) {
            uint32_t low = 0;
            if (end - *pos < 6 || s[*pos] != '\\' || s[*pos + 1] != 'u') return 0;
            *pos += 2;
            for (i = 0; i < 4; ++i) {
                int h = hex(s[(*pos)++]);
                if (h < 0) return 0;
                low = low * 16u + (unsigned)h;
            }
            if (low < 0xdc00u || low > 0xdfffu) return 0;
            value = 0x10000u + (value - 0xd800u) * 1024u + low - 0xdc00u;
        }
        *cp = value;
        return 1;
    }
    if (c < 0x20u || c == '"') return 0;
    if (c < 0x80u) { *cp = c; return 1; }
    if (c >= 0xc2u && c <= 0xdfu) { need = 1; value = c & 31u; }
    else if (c >= 0xe0u && c <= 0xefu) { need = 2; value = c & 15u; }
    else if (c >= 0xf0u && c <= 0xf4u) { need = 3; value = c & 7u; }
    else return 0;
    if (end - *pos < need) return 0;
    for (i = 0; i < need; ++i) {
        c = s[(*pos)++];
        if ((c & 0xc0u) != 0x80u) return 0;
        value = value * 64u + (c & 63u);
    }
    if ((need == 1 && value < 0x80u) || (need == 2 && value < 0x800u) ||
        (need == 3 && value < 0x10000u) || value > 0x10ffffu ||
        (value >= 0xd800u && value <= 0xdfffu)) return 0;
    *cp = value;
    return 1;
}

static int string(struct parser *p, size_t *start, size_t *end)
{
    uint32_t cp;
    if (p->position >= p->length || p->text[p->position++] != '"') return 0;
    *start = p->position;
    while (p->position < p->length && p->text[p->position] != '"') {
        if (!character(p->text, p->length, &p->position, &cp)) return 0;
    }
    if (p->position == p->length) return 0;
    *end = p->position++;
    return 1;
}

static int equal_keys(const struct parser *p, size_t a, size_t ae, size_t b, size_t be)
{
    uint32_t ac, bc;
    while (a < ae && b < be) {
        if (!character(p->text, ae, &a, &ac) || !character(p->text, be, &b, &bc) || ac != bc)
            return 0;
    }
    return a == ae && b == be;
}
static int key_is(const struct parser *p, const struct node *n, const char *key)
{
    size_t position = n->key_start;
    uint32_t cp;
    while (*key && position < n->key_end) {
        if (!character(p->text, n->key_end, &position, &cp) || cp != (unsigned char)*key++)
            return 0;
    }
    return !*key && position == n->key_end;
}

static int number_token(struct parser *p)
{
    size_t q = p->position;
    if (q < p->length && p->text[q] == '-') ++q;
    if (q == p->length) return 0;
    if (p->text[q] == '0') ++q;
    else {
        if (p->text[q] < '1' || p->text[q] > '9') return 0;
        while (q < p->length && digit(p->text[q])) ++q;
    }
    if (q < p->length && p->text[q] == '.') {
        ++q;
        if (q == p->length || !digit(p->text[q])) return 0;
        while (q < p->length && digit(p->text[q])) ++q;
    }
    if (q < p->length && (p->text[q] == 'e' || p->text[q] == 'E')) {
        ++q;
        if (q < p->length && (p->text[q] == '+' || p->text[q] == '-')) ++q;
        if (q == p->length || !digit(p->text[q])) return 0;
        while (q < p->length && digit(p->text[q])) ++q;
    }
    p->position = q;
    return 1;
}

static int value(struct parser *p, unsigned depth)
{
    int id, last = NO_NODE;
    struct node *n;
    unsigned c;
    whitespace(p);
    if (p->position == p->length) return NO_NODE;
    if (p->count == NODE_LIMIT || depth > DEPTH_LIMIT) {

        return NO_NODE;
    }
    id = p->count++;
    n = &p->nodes[id];
    n->start = p->position;
    n->child = n->next = NO_NODE;
    n->key_start = n->key_end = 0;
    c = p->text[p->position];
    if (c == '{' || c == '[') {
        unsigned close = c == '{' ? '}' : ']';
        n->kind = c == '{' ? J_OBJECT : J_ARRAY;
        ++p->position;
        whitespace(p);
        if (p->position < p->length && p->text[p->position] == close) ++p->position;
        else {
            for (;;) {
                size_t ks = 0, ke = 0;
                int child, prior;
                if (n->kind == J_OBJECT) {
                    if (!string(p, &ks, &ke)) return NO_NODE;
                    whitespace(p);
                    if (p->position == p->length || p->text[p->position++] != ':') return NO_NODE;
                }
                child = value(p, depth + 1);
                if (child == NO_NODE) return NO_NODE;
                p->nodes[child].key_start = ks;
                p->nodes[child].key_end = ke;
                if (n->kind == J_OBJECT) {
                    for (prior = n->child; prior != NO_NODE; prior = p->nodes[prior].next) {
                        if (equal_keys(p, ks, ke, p->nodes[prior].key_start, p->nodes[prior].key_end)) {

                            return NO_NODE;
                        }
                    }
                }
                if (last == NO_NODE) n->child = child;
                else p->nodes[last].next = child;
                last = child;
                whitespace(p);
                if (p->position == p->length) return NO_NODE;
                c = p->text[p->position++];
                if (c == close) break;
                if (c != ',') return NO_NODE;
                whitespace(p);
            }
        }
    }
    else if (c == '"') {
        size_t a, b;
        n->kind = J_STRING;
        if (!string(p, &a, &b)) return NO_NODE;
    }
    else if (c == '-' || digit(c)) {
        n->kind = J_NUMBER;
        if (!number_token(p)) return NO_NODE;
    }
    else {
        const char *word;
        size_t k = 0;
        if (c == 't') { n->kind = J_TRUE; word = "true"; }
        else if (c == 'f') { n->kind = J_FALSE; word = "false"; }
        else if (c == 'n') { n->kind = J_NULL; word = "null"; }
        else return NO_NODE;
        while (word[k]) {
            if (p->position == p->length || p->text[p->position++] != (unsigned char)word[k++])
                return NO_NODE;
        }
    }
    n->end = p->position;
    return id;
}

static int real_number(const struct parser *p, const struct node *n, double *out)
{
    size_t q = n->start;
    double v = 0;
    int negative = 0, fraction = 0, decimals = 0, exponent = 0, exponent_negative = 0;
    int scale, nonzero = 0;
    if (n->kind != J_NUMBER || n->end - n->start > 64) return 0;
    if (p->text[q] == '-') { negative = 1; ++q; }
    for (; q < n->end && p->text[q] != 'e' && p->text[q] != 'E'; ++q) {
        unsigned c = p->text[q];
        if (c == '.') { fraction = 1; continue; }
        v = v * 10.0 + (double)(c - '0');
        if (c != '0') nonzero = 1;
        if (fraction) ++decimals;
    }
    if (q < n->end) {
        ++q;
        if (p->text[q] == '-' || p->text[q] == '+') {
            exponent_negative = p->text[q] == '-';
            ++q;
        }
        for (; q < n->end; ++q) {
            if (exponent < 10000) exponent = exponent * 10 + (int)(p->text[q] - '0');
        }
    }
    if (!nonzero) { *out = 0; return 1; }
    scale = (exponent_negative ? -exponent : exponent) - decimals;
    if (scale < -400 || scale > 400) return 0;
    while (scale > 0) {
        if (v > DBL_MAX / 10.0) return 0;
        v *= 10.0;
        --scale;
    }
    while (scale < 0) { v /= 10.0; ++scale; }
    if (v == 0 || v > DBL_MAX) return 0;
    *out = negative ? -v : v;
    return 1;
}

static int member(const parser& p,int object,const char *name) {
    if(object==NO_NODE || p.nodes[object].kind!=J_OBJECT) return NO_NODE;
    for(int i=p.nodes[object].child;i!=NO_NODE;i=p.nodes[i].next)
        if(key_is(&p,&p.nodes[i],name)) return i;
    return NO_NODE;
}

// The factory Parcel wraps big-endian UTF-16 in a two-byte code-unit count.
// Numeric fields and JSON syntax are ASCII. Escape other units losslessly for
// the UTF-8 reader, including surrogate pairs in unrelated keys/strings.
static int parcel_root(const unsigned char *wire,unsigned length,unsigned char (&json)[3072],parser& p) {
    if(!wire || length<2 || length>1026 || length!=2+2u*(256u*wire[0]+wire[1])) return NO_NODE;
    unsigned used=0;
    static const char hexchars[]="0123456789abcdef";
    for(unsigned i=2;i<length;i+=2) {
        unsigned unit=256u*wire[i]+wire[i+1];
        if(unit<128) json[used++]=(unsigned char)unit;
        else {
            json[used++]='\\'; json[used++]='u';
            for(int shift=12;shift>=0;shift-=4) json[used++]=hexchars[(unit>>shift)&15];
        }
    }
    p.text=json;
    p.length=used;
    int root=value(&p,0);
    whitespace(&p);
    if(root==NO_NODE || p.position!=p.length || member(p,root,"error")!=NO_NODE) return NO_NODE;
    return root;
}
static inline bool decode(const unsigned char *wire,unsigned length,bool brake,double& percent) {
    unsigned char json[3072];
    parser p={};
    int root=parcel_root(wire,length,json,p);
    int field=brake ? member(p,root,"brakeContact") :
        member(p,member(p,root,"acceleratorPedal"),"position");
    return field!=NO_NODE && real_number(&p,&p.nodes[field],&percent)
        && percent>=0 && percent<=100;
}

static inline bool tank_litres(const unsigned char *wire,unsigned length,double& litres) {
    unsigned char json[3072];
    parser p={};
    int root=parcel_root(wire,length,json,p);
    int field=member(p,member(p,root,"fuel"),"tanklevel");
    // A generous test bound excludes common missing-value sentinels.
    return field!=NO_NODE && real_number(&p,&p.nodes[field],&litres)
        && litres>=0 && litres<=65;
}

struct Axes { bool latValid,lonValid; double lat,lon; };
static bool axis_g(const parser& p,int object,const char *key,double& g) {
    int field=member(p,object,key);
    double ms2;
    // T24081I publishes raw*0.002-65 to two decimals, or 65535.00 if unavailable.
    if(field==NO_NODE || !real_number(&p,&p.nodes[field],&ms2) || ms2 < -65 || ms2 > 66.07) return false;
    g=ms2/9.80665;
    return true;
}
static inline Axes acceleration(const unsigned char *wire,unsigned length) {
    unsigned char json[3072];
    parser p={};
    int object=member(p,parcel_root(wire,length,json,p),"acceleration");
    Axes axes={};
    axes.latValid=axis_g(p,object,"lateral",axes.lat);
    axes.lonValid=axis_g(p,object,"longitudinal",axes.lon);
    return axes;
}
#undef NODE_LIMIT
#undef DEPTH_LIMIT
#undef NO_NODE
}
#endif
