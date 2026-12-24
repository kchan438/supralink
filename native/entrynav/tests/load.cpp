// Adapted from the EntryNav2 test_plugin_load.cpp. Run only in an isolated
// ARM bench environment, with the matching HMI libraries on the library path.
#include "../platform/plugin_factory.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc!=2 || sizeof(void*)!=4) return 2;
    if (!dlopen("libAppFramework.A.so",RTLD_NOW|RTLD_GLOBAL)) {
        fprintf(stderr,"%s\n",dlerror());
        return 1;
    }
    void *plugin=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if (!plugin) {
        fprintf(stderr,"%s\n",dlerror());
        return 1;
    }
    const PluginAppInfo *info=static_cast<const PluginAppInfo*>(dlsym(plugin,"pluginAppInfo"));
    if (!info || info->abiVersion!=1 || info->interfaceVersion!=1 || !info->name ||
        strcmp(info->name,"SupraLink") || !info->create || !info->destroy || dlsym(plugin,"bd_parse")) {
        fprintf(stderr,"Unexpected SupraLink plugin descriptor or symbol visibility\n");
        return 1;
    }
    puts("PASS: SupraLink runtime dependencies and plugin descriptor");
    return 0;
}
