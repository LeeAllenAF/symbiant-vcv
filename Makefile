# Where the Rack SDK was unpacked. Another place: make RACK_DIR=<folder>
RACK_DIR ?= tools/Rack-SDK

SOURCES += $(wildcard src/*.cpp) $(wildcard src/dsp/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += presets
DISTRIBUTABLES += LICENSE README.md CHANGELOG.md

include $(RACK_DIR)/plugin.mk
