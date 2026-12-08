# ----------------------------
# Makefile Options
# ----------------------------

NAME = BOUNCE
ICON = icon.png
DESCRIPTION = "Nokia Bounce"
COMPRESSED = YES
ARCHIVED = YES

CFLAGS = -Wall -Wextra -Oz
CXXFLAGS = -Wall -Wextra -Oz

DEPS = $(BINDIR)/BNCELVL.8xv

# ----------------------------

include $(shell cedev-config --makefile)

# ----------------------------

$(BINDIR)/BNCELVL.8xv: src/levels.bin
	$(Q)$(call MKDIR,$(@D))
	$(Q)$(CONVBIN) --iformat bin --input src/levels.bin --oformat 8xv --output $(BINDIR)/BNCELVL.8xv --archive --name BNCELVL
ifeq ($(OS),Windows_NT)
	$(Q)if exist src\gfx\BNCEGFX.8xv copy /y src\gfx\BNCEGFX.8xv bin\BNCEGFX.8xv >nul
else
	$(Q)test -f src/gfx/BNCEGFX.8xv && cp src/gfx/BNCEGFX.8xv $(BINDIR)/BNCEGFX.8xv || true
endif
