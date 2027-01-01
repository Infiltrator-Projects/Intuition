# SPDX-License-Identifier: GPL-3.0-or-later
CXXFLAGS ?= -O2
DESTDIR ?=
name := intuition
so := build/$(name).so
headers := $(wildcard src/*.hpp include/infiltratr/*.h include/infiltratr/*.hpp include/infiltratr/*/*.hpp)
sources := $(wildcard src/*.cpp)
flags := -std=c++17 -pthread -fPIC -Wall -Wextra -Wpedantic -Werror -Iinclude -Iinclude/infiltratr/$(name)
link := -Wl,--version-script=src/exports.map,-soname,Intuition.so,-z,relro,-z,now,-z,defs

.PHONY: all install clean
all: $(so)

$(so): $(sources) src/exports.map $(headers) Makefile
	@mkdir -p build
	$(CXX) $(CPPFLAGS) $(flags) $(CXXFLAGS) -shared $(sources) $(LDFLAGS) $(link) -ldl -o $@

install: $(so)
	install -Dm644 $(so) "$(DESTDIR)/System/Libraries/Interface/Intuition.so"

clean:
	rm -rf build dist
