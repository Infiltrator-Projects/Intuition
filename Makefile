CFLAGS ?= -O2
DESTDIR ?=
name := intuition
so := build/$(name).so
includes := include/infiltratr
headers := $(includes)/$(name)_v1.h $(includes)/menu_v1.h
flags := -std=c11 -fPIC -Wall -Wextra -Wpedantic -Werror
link := -Wl,--version-script=src/exports.map,-soname,$(name).so,-z,relro,-z,now,-z,defs

.PHONY: all install
all: $(so)

$(so): src/$(name).c src/exports.map $(headers)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -Iinclude $(flags) $(CFLAGS) -shared $< $(LDFLAGS) $(link) -o $@

install: $(so)
	install -Dm644 $(so) "$(DESTDIR)/System/Libraries/$(name).so"
	install -Dm644 $(includes)/$(name)_v1.h "$(DESTDIR)/usr/$(includes)/$(name)_v1.h"
	install -Dm644 $(includes)/menu_v1.h "$(DESTDIR)/usr/$(includes)/menu_v1.h"
