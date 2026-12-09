#ifndef SUPRALINK_INSTALLER_GATEWAY_H
#define SUPRALINK_INSTALLER_GATEWAY_H

/* The address the Windows installer offers when the user enters none. */
#define SUPRALINK_DEFAULT_GATEWAY "169.254.21.3"

/* v0.7.5 writes the selected dotted-decimal address and a line ending. */
static int parse_installer_gateway(const char *text,unsigned size,unsigned char ip[4]) {
    if(size && text[size-1]=='\n') --size;
    if(size && text[size-1]=='\r') --size;
    unsigned pos=0;
    for(unsigned octet=0;octet<4;++octet) {
        unsigned start=pos,value=0;
        while(pos<size && text[pos]>='0' && text[pos]<='9') {
            value=value*10+(unsigned)(text[pos++]-'0');
            if(value>255 || pos-start>3) return 0;
        }
        if(pos==start || (pos-start>1 && text[start]=='0')) return 0;
        ip[octet]=(unsigned char)value;
        if(octet<3 && (pos==size || text[pos++]!='.')) return 0;
    }
    return pos==size && ip[0]>0 && ip[0]!=127 && ip[0]<224;
}
#endif
