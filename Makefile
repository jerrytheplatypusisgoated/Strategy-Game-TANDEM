# =============================================================================
#  MILITARY STRATEGY — build
#   make        build the game            (build/military_strategy)
#   make run    build + play
#   make app    build + package dist/MilitaryStrategy.app
#   make clean  remove build/ and dist/
# =============================================================================
CXX      := clang++
CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra -Wno-unused-parameter \
            -Wno-missing-field-initializers -Ivendor/raylib -Isrc -MMD -MP
LDFLAGS  := vendor/raylib/libraylib.a \
            -framework Cocoa -framework IOKit -framework CoreVideo -framework OpenGL

SRC := $(wildcard src/*.cpp)
OBJ := $(patsubst src/%.cpp,build/obj/%.o,$(SRC))
DEP := $(OBJ:.o=.d)
BIN := build/military_strategy

.PHONY: all run app clean rebuild

all: $(BIN)

$(BIN): $(OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS)
	@echo "built $@"

build/obj/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(DEP)

run: $(BIN)
	./$(BIN)

app: $(BIN)
	sh tools/make_app.sh

clean:
	rm -rf build dist

rebuild: clean all
