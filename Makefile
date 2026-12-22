# Where the Rack SDK was unpacked. Another place: make RACK_DIR=<folder>
RACK_DIR ?= tools/Rack-SDK

SOURCES += $(filter-out src/El13Module.cpp, $(wildcard src/*.cpp)) $(wildcard src/dsp/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += presets
DISTRIBUTABLES += LICENSE README.md CHANGELOG.md

# EL13 is not published yet. It is built only with EL13=1, and scripts/build_el13.sh then adds it to the manifest: see docs/el13.md.
ifdef EL13
SOURCES += src/El13Module.cpp $(wildcard src/el13/*.cpp)
DISTRIBUTABLES += guide
FLAGS += -DEL13
endif

include $(RACK_DIR)/plugin.mk

ifdef EL13
# EL13 answers agents on this computer
ifdef ARCH_WIN
LDFLAGS += -lws2_32
endif
endif

# plugin.cpp names the modules, so it is compiled again when a build with EL13 follows one without, or the other way round.
build/src/plugin.cpp.o: build/kind-$(if $(EL13),el13,plain)
build/kind-%:
	@mkdir -p build && rm -f build/kind-* && touch $@
