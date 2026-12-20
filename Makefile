# Where the Rack SDK was unpacked. Another place: make RACK_DIR=<folder>
RACK_DIR ?= tools/Rack-SDK

SOURCES += $(wildcard src/*.cpp) $(wildcard src/dsp/*.cpp) $(wildcard src/el13/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += presets guide
DISTRIBUTABLES += LICENSE README.md CHANGELOG.md

include $(RACK_DIR)/plugin.mk

# EL13 answers agents on this computer
ifdef ARCH_WIN
LDFLAGS += -lws2_32
endif
