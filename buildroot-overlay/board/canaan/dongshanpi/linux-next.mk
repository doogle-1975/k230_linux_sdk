# Buildroot rsyncs this development checkout into its own kernel build tree.
LINUX_OVERRIDE_SRCDIR = $(abspath $(TOPDIR)/../../../linux-next)
LINUX_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude=/.build/

# Keep the board bring-up suites independently selectable at build time.
DSHANPI_SELFTESTS ?= riscv dt gpio rtc timers futex signal size cpufreq cpu-hotplug

# Buildroot 2025.02 sets O to the selftests directory. Recent kselftest
# makefiles derive their UAPI include path from O, but headers_install writes
# into the kernel build tree. Point both interfaces at that tree explicitly.
override SELFTESTS_MAKE_FLAGS = $(LINUX_MAKE_FLAGS) ARCH=$(SELFTESTS_ARCH) \
	KHDR_DIR=$(LINUX_DIR)/usr/include KHDR_INCLUDES="-isystem $(LINUX_DIR)/usr/include" \
	TARGETS="$(DSHANPI_SELFTESTS)" FORCE_TARGETS=1
