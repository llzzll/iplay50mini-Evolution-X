# ../include/: MediaTek platform headers mirrored at their kernel-tree paths (shared by all modules)
obj-m += gz_log_mod.o
gz_log_mod-objs := gz-log.o
ccflags-y += -Wno-error -Wno-error=strict-prototypes -Werror=incompatible-pointer-types -Werror=int-conversion -I$(src)
# revive (temporary reference-tree include paths)
ccflags-y +=  -I$(src)/../include/drivers/misc/mediatek/include  -I$(src)/../include/drivers/misc/mediatek/geniezone/public 
