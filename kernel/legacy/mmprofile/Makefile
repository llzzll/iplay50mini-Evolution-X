# ../include/: MediaTek platform headers mirrored at their kernel-tree paths (shared by all modules)
obj-m += mmprofile.o
ccflags-y += -DCONFIG_MMPROFILE=1 -Wno-error -Wno-error=strict-prototypes -Werror=incompatible-pointer-types -Werror=int-conversion -I$(src) -I$(src)/../include/drivers/misc/mediatek/mmp
