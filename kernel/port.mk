obj-m += mt6358_battery.o t811m_supply.o
mt6358_battery-y := mtk_battery_coulomb_service.o mtk_battery.o mtk_battery_algo.o mt6358-gauge.o mtk_battery_daemon.o
ccflags-y += -I$(MINDONE)/include -I$(MINDONE)/include/drivers/misc/mediatek/power_throttling -DCONFIG_PMIC_LBAT_SERVICE=1
ccflags-y += -Wno-missing-prototypes
