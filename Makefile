# SPDX-License-Identifier: GPL-3.0-or-later
CFLAGS ?= -O2
CXXFLAGS ?= -O2
DESTDIR ?=
name := intuition
so := build/$(name).so
includes := include/infiltratr
headers := $(wildcard $(includes)/*.h $(includes)/*.hpp $(includes)/$(name)/*.hpp)
sources := $(wildcard src/*.cpp)
flags := -fPIC -Wall -Wextra -Wpedantic -Werror -Iinclude -I$(includes)/$(name)
link := -Wl,--version-script=src/exports.map,-soname,$(name).so,-z,relro,-z,now,-z,defs

.PHONY: all install
all: $(so)

build/$(name).o: src/$(name).c $(headers)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(flags) -std=c11 $(CFLAGS) -c $< -o $@

$(so): build/$(name).o src/exports.map $(sources) $(headers) $(dependencies)
	$(CXX) $(CPPFLAGS) $(flags) $(CXXFLAGS) -std=c++17 -pthread -shared $< $(sources) $(LDFLAGS) $(link) $(libs) -o $@

install: $(so)
	install -Dm644 $(so) "$(DESTDIR)/System/Libraries/$(name).so"
	@for header in $(headers); do install -Dm644 "$$header" "$(DESTDIR)/usr/$$header" || exit 1; done
