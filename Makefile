# Build LogGuard on Linux (or MSYS2 shell):  make -j
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -march=x86-64-v2 -Wall -Wextra -Isrc
LIBS :=
ifeq ($(OS),Windows_NT)
  LIBS += -lws2_32
  COORDLIBS := -lwinmm
  EXE := .exe
endif
BIN := bin
all: $(BIN)/lg_gen$(EXE) $(BIN)/lg_seq$(EXE) $(BIN)/lg_par$(EXE) $(BIN)/lg_fsbench$(EXE) $(BIN)/lg_coord$(EXE) $(BIN)/lg_worker$(EXE) $(BIN)/lg_prof$(EXE) $(BIN)/lg_gensiem$(EXE) $(BIN)/lg_mr$(EXE) $(BIN)/lg_stream$(EXE)
$(BIN):
	mkdir -p $(BIN)
$(BIN)/lg_gen$(EXE): src/gen.cpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@
$(BIN)/lg_seq$(EXE): src/seq.cpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) $< -o $@
$(BIN)/lg_par$(EXE): src/par.cpp src/engine.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp -DLG_PARALLEL_SORT $< -o $@
$(BIN)/lg_fsbench$(EXE): src/fs_bench.cpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@
$(BIN)/lg_coord$(EXE): src/coordinator.cpp src/net.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp -DLG_PARALLEL_SORT -pthread $< -o $@ $(LIBS) $(COORDLIBS)
$(BIN)/lg_worker$(EXE): src/worker.cpp src/net.hpp src/engine.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp -pthread $< -o $@ $(LIBS)
$(BIN)/lg_prof$(EXE): src/prof.cpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@
$(BIN)/lg_gensiem$(EXE): src/gen_siem.cpp src/siem.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp $< -o $@
$(BIN)/lg_mr$(EXE): src/mr.cpp src/siem.hpp src/net.hpp src/http.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp -pthread $< -o $@ $(LIBS)
$(BIN)/lg_stream$(EXE): src/stream.cpp src/siem.hpp src/net.hpp src/http.hpp src/common.hpp | $(BIN)
	$(CXX) $(CXXFLAGS) -fopenmp -pthread $< -o $@ $(LIBS) $(COORDLIBS)
clean:
	rm -rf $(BIN)
.PHONY: all clean
