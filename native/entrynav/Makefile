OUT ?= ../../build/entrynav
ARM_CC ?= arm-linux-gnueabihf-gcc
ARM_CXX ?= arm-linux-gnueabihf-g++
SYSROOT ?= /sysroot
FLAGS = -O2 -Wall -Wextra -Werror -I../src
ARM = -march=armv7-a -mfpu=neon -mfloat-abi=hard --sysroot=$(SYSROOT)
LIBS = -L$(SYSROOT)/usr/lib -L$(SYSROOT)/lib -Wl,-rpath-link,$(SYSROOT)/usr/lib:$(SYSROOT)/lib
HMI = $(SYSROOT)/opt/hmi/lib
WORKER = worker.c platform/diag_link.c ../src/gauge_core.c
PAYLOAD = $(OUT)/armhf/SupraLink

.PHONY: check arm
check:
	$(CXX) -m32 -ffreestanding -std=gnu++98 -fno-exceptions -nostdinc++ -I../supralink/bench-include -DENTRY_CHECK_32BIT -fsyntax-only -x c++ platform/plugin_factory.h
	mkdir -p $(OUT)
	$(CXX) $(FLAGS) -std=gnu++98 -fsyntax-only tests/load.cpp
	$(CXX) $(FLAGS) -std=gnu++98 -fno-exceptions -fPIC -c plugin.cpp -o $(OUT)/plugin.o
	$(CXX) $(FLAGS) -std=gnu++98 tests/display.cpp -o $(OUT)/display
	$(OUT)/display
	$(CC) $(FLAGS) -std=c99 $(WORKER) -lm -lrt -o $(OUT)/worker
	$(CC) $(FLAGS) -std=c99 -DENTRY_LOOPBACK_TEST $(WORKER) -lm -lrt -o $(OUT)/loopback
	python3 -B resources.py $(OUT)/host
	python3 -B tests/check.py $(OUT)
	python3 -B tests/stage_test.py

arm:
	test -f $(HMI)/libAppFramework.A.so && test -f $(HMI)/libCoreFramework.A.so
	mkdir -p $(PAYLOAD)
	$(ARM_CXX) $(ARM) $(FLAGS) -std=gnu++98 tests/load.cpp $(LIBS) -ldl -o $(OUT)/test-load
	$(ARM_CC) $(ARM) $(FLAGS) -std=c99 $(WORKER) $(LIBS) -lm -lrt -o $(PAYLOAD)/supralink-collector
	$(ARM_CC) $(ARM) $(FLAGS) -std=c99 -fPIC -fvisibility=hidden -c ../src/gauge_core.c -o $(OUT)/core.o
	$(ARM_CXX) $(ARM) $(FLAGS) -std=gnu++98 -fPIC -fno-exceptions -fno-strict-aliasing \
	    -fvisibility=hidden -fvisibility-inlines-hidden -D_GLIBCXX_USE_CXX11_ABI=0 \
	    -shared plugin.cpp $(OUT)/core.o -Wl,-soname,libSupraLink.so -Wl,-z,defs -Wl,--allow-shlib-undefined \
	    $(LIBS) -L$(HMI) -Wl,-rpath-link,$(HMI) -l:libAppFramework.A.so -l:libCoreFramework.A.so \
	    -lm -lrt -o $(PAYLOAD)/libSupraLink.so
	python3 -B resources.py $(PAYLOAD)
	python3 -B stage.py $(PAYLOAD) $(HMI) $(OUT)/SupraLink-EntryNav2-bench.tar
