TOPDIR ?= $(CURDIR)

SUBDIRS := daybreak reboot_to_payload

.PHONY: all clean $(SUBDIRS)

all: $(SUBDIRS)

$(SUBDIRS):
	@$(MAKE) -C $@ all

clean:
	@for dir in $(SUBDIRS); do $(MAKE) -C $$dir clean; done
