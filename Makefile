MyProductName = "SSHFS-Win"
MyCompanyName = "shibamon"
MyDescription = "SSHFS for Windows"
MyProductVersion = "2027.1 shibamon"
MyProductStage = "Beta"
GITHUB_RUN_NUMBER ?= $(shell date '+%y%j')
MyVersion = 4.1.$(GITHUB_RUN_NUMBER)
ifeq ($(OS),Windows_NT)
ifneq (,$(filter AMD64 ARM64,$(PROCESSOR_ARCHITECTURE)))
	MyArch = x64
else
	MyArch = x86
endif
else
ifeq ($(shell uname -m),x86_64)
	MyArch = x64
else
	MyArch = x86
endif
endif

CertIssuer = "DigiCert"
CrossCert = "DigiCert High Assurance EV Root CA.crt"

PrjDir	= $(shell pwd)
BldDir	= .build/$(MyArch)
DistDir = $(BldDir)/dist
SrcDir	= $(BldDir)/src
RootDir	= $(BldDir)/root
WixDir	= $(BldDir)/wix
Status	= $(BldDir)/status
PixiBldDir = .build/pixi
PixiBin = $(PixiBldDir)/sshfs-win
CC ?= gcc

ifneq ($(strip $(WIX)),)
ifneq ($(shell command -v cygpath 2>/dev/null),)
export PATH := $(shell cygpath -au "$$WIX")/bin:$(PATH)
endif
endif

goal: $(Status) $(Status)/done

$(Status):
	mkdir -p $(Status)

$(Status)/done: $(Status)/dist
	touch $(Status)/done

$(Status)/dist: $(Status)/wix
	mkdir -p $(DistDir)
	cp $(shell cygpath -aw $(WixDir)/sshfs-win-$(MyVersion)-$(MyArch).msi) $(DistDir)
	tools/signtool sign \
		/ac tools/$(CrossCert) \
		/i $(CertIssuer) \
		/n $(MyCompanyName) \
		/d $(MyDescription) \
		/fd sha1 \
		/t http://timestamp.digicert.com \
		'$(shell cygpath -aw $(DistDir)/sshfs-win-$(MyVersion)-$(MyArch).msi)' || \
		echo "SIGNING FAILED! The product has been successfully built, but not signed." 1>&2
	touch $(Status)/dist

$(Status)/wix: $(Status)/sshfs-win sshfs-win.wxs
	mkdir -p $(WixDir)
	cp sshfs-win.wxs $(WixDir)/
	candle -nologo -arch $(MyArch) -pedantic\
		-ext WixUtilExtension\
		-dMyProductName=$(MyProductName)\
		-dMyCompanyName=$(MyCompanyName)\
		-dMyDescription=$(MyDescription)\
		-dMyProductVersion=$(MyProductVersion)\
		-dMyProductStage=$(MyProductStage)\
		-dMyVersion=$(MyVersion)\
		-dMyArch=$(MyArch)\
		-o "$(shell cygpath -aw $(WixDir)/sshfs-win.wixobj)"\
		"$(shell cygpath -aw $(WixDir)/sshfs-win.wxs)"
	heat dir $(shell cygpath -aw $(RootDir))\
		-nologo -dr INSTALLDIR -cg C.Main -srd -ke -sreg -gg -sfrag\
		-o $(shell cygpath -aw $(WixDir)/root.wxs)
	candle -nologo -arch $(MyArch) -pedantic\
		-ext WixUtilExtension\
		-dMyProductName=$(MyProductName)\
		-dMyCompanyName=$(MyCompanyName)\
		-dMyDescription=$(MyDescription)\
		-dMyProductVersion=$(MyProductVersion)\
		-dMyProductStage=$(MyProductStage)\
		-dMyVersion=$(MyVersion)\
		-dMyArch=$(MyArch)\
		-o "$(shell cygpath -aw $(WixDir)/root.wixobj)"\
		"$(shell cygpath -aw $(WixDir)/root.wxs)"
	light -nologo\
		-o $(shell cygpath -aw $(WixDir)/sshfs-win-$(MyVersion)-$(MyArch).msi)\
		-ext WixUIExtension\
		-ext WixUtilExtension\
		-b $(RootDir)\
		$(shell cygpath -aw $(WixDir)/root.wixobj)\
		$(shell cygpath -aw $(WixDir)/sshfs-win.wixobj)
	touch $(Status)/wix

$(Status)/sshfs-win: $(Status)/root sshfs-win.c
	gcc -o $(RootDir)/bin/sshfs-win sshfs-win.c
	strip $(RootDir)/bin/sshfs-win
	touch $(Status)/sshfs-win

$(Status)/root: $(Status)/make
	mkdir -p $(RootDir)/bin
	(cygcheck $(SrcDir)/sshfs/build/sshfs) |\
		tr -d '\r' | tr '\\' / | xargs cygpath -au | grep '^/usr/bin/' | sort | uniq |\
		while read f; do cp $$f $(RootDir)/bin; done
	cp $(SrcDir)/sshfs/build/sshfs $(RootDir)/bin
	strip $(RootDir)/bin/sshfs
	touch $(Status)/root

$(Status)/make: $(Status)/config
	cd $(SrcDir)/sshfs/build && ninja
	touch $(Status)/make

$(Status)/config: $(Status)/patch
	mkdir -p $(SrcDir)/sshfs/build
	cd $(SrcDir)/sshfs/build && meson ..
	touch $(Status)/config

$(Status)/patch: $(Status)/clone
	@echo "Using patched sshfs submodule commit; no local patch apply step."
	touch $(Status)/patch

$(Status)/clone:
	mkdir -p $(SrcDir)
	git -C $(PrjDir) submodule update --init sshfs
	git clone $(PrjDir)/sshfs $(SrcDir)/sshfs
	touch $(Status)/clone

clean:
	git clean -dffx

pixi-build:
	mkdir -p $(PixiBldDir)
	$(CC) -o $(PixiBin) sshfs-win.c
