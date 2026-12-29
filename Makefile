# 50 MHz is too slow for the softAP.
FQBN ?= rp2040:rp2040:rpipico2w:flash=4194304_1048576,os=freertos,freq=100
USB_NAME = --build-property 'build.usb_product="T4rryOS"'
# arduino-cli's shared core cache ignores USB_NAME.
export ARDUINO_BUILD_CACHE_PATH := $(CURDIR)/build/cache
PORT ?= $(wildcard /dev/cu.usbmodem*)
PORT_ARG = $(if $(PORT),--port $(strip $(PORT)))
IMAGE = flash/T4rryOS.uf2
CODENAME = $(shell sed -n 's/^\#define T4_FW_CODENAME "\(.*\)"/\1/p' t4rryos/src/api/Status.cpp)

export CONF ?= $(CURDIR)/t4rryos.conf
EXAMPLE_CONF = $(CURDIR)/t4rryos.example.conf

SCENARIO ?= normal
HOURS ?= 10
DIAG = ./diagnostics/t4rry-diag
CONSOLE_PY = $(if $(wildcard diagnostics/.venv/bin/python),diagnostics/.venv/bin/python,python3)

BOARD ?= 1
PCB_DIR = hardware/hardware$(BOARD)/pcb
PCB = $(PCB_DIR)/hardware$(BOARD)
PRINT = build/hardware$(BOARD)/hardware$(BOARD).kicad_pcb
FAB = $(PCB_DIR)/fab
KICAD_CLI ?= $(firstword $(wildcard /Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli) kicad-cli)
comma := ,
GERBER_LAYERS = F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,Edge.Cuts$(if $(filter 2,$(BOARD)),$(comma)F.Paste$(comma)In1.Cu$(comma)In2.Cu)

.PHONY: help all doctor setup config test page page-dev build faults port upload release \
	diag diag-demo diag-virtual bench guide-board guide-van night manual console-shots \
	pcb bom joints gerbers jlc clean

help:
	@echo "Firmware"
	@echo "  setup          write t4rryos.conf: name, WiFi, battery"
	@echo "  doctor         check the installed tools"
	@echo "  test           unit tests and consistency checks"
	@echo "  build          flash/T4rryOS.uf2"
	@echo "  upload         build and flash (PORT=)"
	@echo "  page           portal page as firmware asset"
	@echo "  page-dev       portal page with fake data (SCENARIO=, HOST=)"
	@echo "  release        tag, build and publish (VERSION=)"
	@echo "Console"
	@echo "  diag           diagnostics console"
	@echo "  diag-demo      console with a simulated device (SCENARIO=)"
	@echo "  diag-virtual   the same over a virtual serial port"
	@echo "  bench          flash, then test the Pico alone (SOAK=, FAULTS=1, WIPE=1)"
	@echo "  guide-board    guided checks, board on the bench (BOARD=)"
	@echo "  guide-van      guided checks, installed"
	@echo "  night          poll portal and console for hours (HOURS=)"
	@echo "Docs"
	@echo "  manual         manuals as PDF"
	@echo "  console-shots  console screenshots"
	@echo "Board (BOARD=1 or 2)"
	@echo "  pcb            ERC and DRC"
	@echo "  bom            BOM.csv"
	@echo "  gerbers        fabrication files, zipped"
	@echo "  joints         solder joint checklist, hardware1"
	@echo "  jlc            JLCPCB order files, hardware2"
	@echo "clean            remove everything generated"

all: test build

doctor:
	@command -v python3 >/dev/null || { echo "python3 missing: https://www.python.org/downloads/" >&2; exit 1; }
	@KICAD_CLI="$(KICAD_CLI)" python3 -B tools/doctor.py

setup:
	@python3 -B tools/setup.py

config:
	@python3 -B tools/config.py

test:
	./test/run.sh
	node --test test/js/*.test.mjs
	python3 -B test/consistency/run.py
	$(CONSOLE_PY) -B -m unittest discover -s test/console

page: config
	python3 -B portal/build.py --asset

page-dev:
	./tools/serve_page.py $(SCENARIO) $(if $(HOST),--host $(HOST))

build: page
	./tools/build_version.sh
	rm -f $(IMAGE)
	arduino-cli compile --fqbn $(FQBN) $(USB_NAME) --output-dir build t4rryos
	@mkdir -p flash && cp build/t4rryos.ino.uf2 $(IMAGE) && echo "$(IMAGE)"

faults: page
	./tools/build_version.sh
	arduino-cli compile --fqbn $(FQBN) $(USB_NAME) --build-property "compiler.cpp.extra_flags=-DT4_FAULTS" \
		--build-path build/faults-obj --output-dir build/faults t4rryos

port:
	@python3 -B tools/upload.py check $(PORT)

upload: port build
	python3 -B tools/upload.py flash $(FQBN) $(PORT)

# Rebuilt after tagging, for the revision.
release: export CONF := $(EXAMPLE_CONF)
release:
	@test -n "$(VERSION)" || { echo "usage: make release VERSION=v1.0"; exit 1; }
	@test "$$(git rev-parse --abbrev-ref HEAD)" = main || { echo "release from main"; exit 1; }
	@test -z "$$(git status --porcelain)" || { echo "uncommitted changes"; exit 1; }
	$(MAKE) build manual
	git tag -a $(VERSION) -m $(VERSION)
	$(MAKE) build
	cp $(IMAGE) build/T4rryOS-$(VERSION)-hardware1.uf2
	printf '[board]\nversion = 2\n' > build/hardware2.conf
	$(MAKE) build CONF=$(CURDIR)/build/hardware2.conf
	cp $(IMAGE) build/T4rryOS-$(VERSION)-hardware2.uf2
	git push origin $(VERSION)
	gh release create $(VERSION) build/T4rryOS-$(VERSION)-hardware[12].uf2 documentation/Handbuch.pdf \
		--title "T4rryOS $(VERSION) $(CODENAME)" --generate-notes

diag:
	$(DIAG)

diag-demo:
	$(DIAG) --demo $(SCENARIO)

diag-virtual:
	$(DIAG) --virtual $(SCENARIO)

bench: upload $(if $(FAULTS),faults)
	$(DIAG) --bench $(PORT_ARG) $(if $(WIPE),--wipe) $(if $(SOAK),--soak $(SOAK)) \
		$(if $(FAULTS),--faults $(CURDIR)/build/faults/t4rryos.ino.uf2)

guide-board:
	$(DIAG) --guide board$(filter 2,$(BOARD)) $(PORT_ARG)

guide-van:
	$(DIAG) --guide van $(PORT_ARG)

night:
	$(DIAG) --night $(HOURS) $(PORT_ARG)

manual:
	python3 -B tools/manual.py

console-shots:
	$(DIAG) --version >/dev/null
	diagnostics/.venv/bin/python tools/console_shots.py

pcb:
	mkdir -p $(FAB)
	python3 -B tools/private_print.py merge $(BOARD)
	$(KICAD_CLI) sch erc --exit-code-violations -o $(FAB)/erc.rpt $(PCB).kicad_sch
	$(KICAD_CLI) pcb drc --exit-code-violations -o $(FAB)/drc.rpt $(PRINT)

bom:
	$(KICAD_CLI) sch export bom --exclude-dnp \
	    --fields 'Reference,Value,Footprint,$${QUANTITY}' --labels 'Reference,Value,Footprint,Qty' \
	    --group-by 'Value,Footprint' -o $(PCB_DIR)/BOM.csv $(PCB).kicad_sch

joints:
	python3 -B tools/joints.py

gerbers: pcb
	rm -rf $(FAB)/gerber && mkdir -p $(FAB)/gerber
	$(KICAD_CLI) pcb export gerbers --layers $(GERBER_LAYERS) --subtract-soldermask \
	  --check-zones -o $(FAB)/gerber/ $(PRINT)
	$(KICAD_CLI) pcb export drill --format excellon --drill-origin absolute \
	  --excellon-units mm --excellon-zeros-format decimal --excellon-oval-format route \
	  -o $(FAB)/gerber/ $(PRINT)
	rm -f $(FAB)/hardware$(BOARD)-gerbers.zip
	cd $(FAB)/gerber && zip -q -X ../hardware$(BOARD)-gerbers.zip *
	@echo "$(FAB)/hardware$(BOARD)-gerbers.zip"

jlc:
	$(MAKE) gerbers BOARD=2
	python3 -B tools/jlc.py $(KICAD_CLI)
	cp hardware/hardware2/pcb/fab/hardware2-gerbers.zip hardware/hardware2/pcb/fab/jlcpcb/

# Keeps diagnostics/.venv, diagnostics/exports and files put into fab/ by hand.
clean:
	rm -rf build flash t4rryos/build t4rryos/src/BuildVersion.h t4rryos/src/UserConfig.h t4rryos/src/portal/PageAssetLocal.h
	rm -rf $(foreach d,1 2,$(addprefix hardware/hardware$(d)/pcb/fab/,gerber jlcpcb erc.rpt drc.rpt joints.md *-gerbers.zip))
	find . \( -name .git -o -name .claude -o -name .venv \) -prune -o \
		\( -name __pycache__ -o -name .DS_Store \) -prune -exec rm -rf {} +
