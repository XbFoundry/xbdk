XBOXRT_SRCS := \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/stat.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/direct.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/strings.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/wchar.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/wchar_ext_.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/wctype_ext_.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/stdlib_ext_.c \
	$(NXDK_DIR)/lib/xboxrt/libc_extensions/string_ext_.c \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_alldiv.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_allmul.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_allrem.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_allshl.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_allshr.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_aulldiv.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_aullrem.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_aullshl.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_aullshr.s \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/_fltused.c \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/check_stack.c \
	$(NXDK_DIR)/lib/xboxrt/c_runtime/chkstk.s \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/purecall.c \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/stack_protection.c \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/threadsafe_statics.c \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/vcruntime_exception.cpp \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/vcruntime_typeinfo.cpp \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/cxx_exception.cpp \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/cxx_frame.s \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/eh.cpp \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/exception_ptr.cpp \
	$(NXDK_DIR)/lib/xboxrt/vcruntime/excpt.cpp

XBOXRT_OBJS = $(addsuffix .obj, $(basename $(XBOXRT_SRCS)))

# Keep runtime code independent of the application's C++ exception mode.
# Use a plain target-specific assignment for GNU Make 3.81 on macOS.
XBOXRT_NO_EXCEPTIONS_OBJS = $(patsubst %.cpp,%.obj,$(filter-out %/exception_ptr.cpp,$(filter %.cpp,$(XBOXRT_SRCS))))
$(XBOXRT_NO_EXCEPTIONS_OBJS): NXDK_CXXFLAGS += -fno-exceptions -fno-cxx-exceptions

# This file needs to be always built with -fno-rtti because it contains the
# type_info class. If the parameter is missing, clang will generate an invalid
# reference from type_info to its own vftable.
$(NXDK_DIR)/lib/xboxrt/vcruntime/vcruntime_typeinfo.obj: NXDK_CXXFLAGS += -fno-rtti

# Capturing a thrown object can itself throw if its copy constructor fails.
$(NXDK_DIR)/lib/xboxrt/vcruntime/exception_ptr.obj: NXDK_CXXFLAGS += -fexceptions -fcxx-exceptions

$(NXDK_DIR)/lib/xboxrt.lib: $(XBOXRT_OBJS)

main.exe: $(NXDK_DIR)/lib/xboxrt.lib

CLEANRULES += clean-xboxrt

.PHONY: clean-xboxrt
clean-xboxrt:
	$(VE)rm -f $(XBOXRT_OBJS) $(NXDK_DIR)/lib/xboxrt.lib
