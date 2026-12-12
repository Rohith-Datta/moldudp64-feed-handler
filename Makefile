CXX ?= g++
CLANGXX ?= clang++
BUILD ?= build
CPPFLAGS += -Isrc -DENABLE_DUAL_FEED=1
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
FLAGS = -std=c++20 -pthread $(CPPFLAGS) $(CXXFLAGS)
CORE = $(addprefix $(BUILD)/src/,moldudp64.o udp_socket.o sequencer.o replay.o journal.o ingress.o)
APPS = phase1_demo sequence_demo recovery_demo journal_demo multicast_demo
BENCHMARKS = replay_benchmark transport_benchmark
TESTS = ingress_test protocol_test sequencer_test parser_mutation
.PHONY: all demo test bench sanitize tsan fuzz-smoke
all: $(addprefix $(BUILD)/,$(APPS) $(BENCHMARKS))
$(BUILD)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(FLAGS) -MMD -MP -c $< -o $@
$(addprefix $(BUILD)/,$(APPS)): $(BUILD)/%: $(BUILD)/apps/%.o $(CORE)
	$(CXX) $(FLAGS) $^ $(LDFLAGS) -o $@
$(addprefix $(BUILD)/,$(BENCHMARKS)): $(BUILD)/%: $(BUILD)/benchmarks/%.o $(CORE)
	$(CXX) $(FLAGS) $^ $(LDFLAGS) -o $@
$(addprefix $(BUILD)/,$(TESTS)): $(BUILD)/%: $(BUILD)/tests/%.o $(CORE)
	$(CXX) $(FLAGS) $^ $(LDFLAGS) -o $@
$(BUILD)/parser_mutation: $(BUILD)/tests/fuzz_parser.o
demo: $(addprefix $(BUILD)/,$(APPS))
	$(BUILD)/phase1_demo
	$(BUILD)/sequence_demo
	$(BUILD)/recovery_demo lost
	$(BUILD)/recovery_demo timeout
	$(BUILD)/recovery_demo backup
	$(BUILD)/recovery_demo both-lost
	sh tests/multicast.sh $(BUILD)/multicast_demo
	sh tests/journal_test.sh $(BUILD)/journal_demo
test: demo $(addprefix $(BUILD)/,$(TESTS)) $(BUILD)/replay_benchmark
	$(BUILD)/protocol_test
	sh tests/demo_test.sh $(BUILD)/phase1_demo
	$(BUILD)/sequencer_test
	$(BUILD)/ingress_test
	$(BUILD)/parser_mutation
	$(BUILD)/replay_benchmark
bench: $(addprefix $(BUILD)/,$(BENCHMARKS))
	$(BUILD)/replay_benchmark
	$(BUILD)/transport_benchmark
sanitize:
	UBSAN_OPTIONS=halt_on_error=1 $(MAKE) test BUILD=build/asan CXXFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie"
tsan:
	$(MAKE) build/tsan/multicast_demo BUILD=build/tsan CXXFLAGS="-O1 -g -fsanitize=thread -fno-pie -no-pie"
	sh tests/multicast.sh build/tsan/multicast_demo
fuzz-smoke:
	@mkdir -p build/corpus
	$(CLANGXX) -std=c++20 -Isrc -O1 -g -fsanitize=fuzzer,address,undefined tests/fuzz_parser.cpp src/moldudp64.cpp -o build/fuzz_parser
	printf 'DEMO      \000\000\000\000\000\000\000\144\000\001\000\003ABC' > build/corpus/packet
	UBSAN_OPTIONS=halt_on_error=1 build/fuzz_parser -runs=10000 build/corpus
-include $(wildcard $(BUILD)/*/*.d)
