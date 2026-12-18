LLVM_CONFIG ?= $(shell command -v llvm-config || echo /opt/homebrew/opt/llvm@22/bin/llvm-config)
LLVM_BIN := $(shell $(LLVM_CONFIG) --bindir)
export LLVM_BIN
sillc: src/*.hpp src/main.cpp
	$(CXX) $$($(LLVM_CONFIG) --cxxflags) -std=c++20 -fexceptions -O1 src/main.cpp -o $@ $$($(LLVM_CONFIG) --ldflags --libs core asmparser --system-libs) -Wl,-rpath,$$($(LLVM_CONFIG) --libdir)
.PHONY: test bench
test: sillc
	bash tests/test.sh
bench: sillc
	bash tests/bench.sh
